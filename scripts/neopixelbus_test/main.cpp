// Host-only driver boundary. The engine and the selected backend are real.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "NeoPixelBus.h"
#include "StatusLed/StatusLed.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"

using Led = StatusLed::StatusLed;
using StatusLed::Err;
using StatusLed::Config;
using Bytes = std::vector<uint8_t>;

// Keep checks and the expressions under test active with -DNDEBUG.
#define CHECK(expr)                                                               \
  do {                                                                            \
    if (!(expr)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, __func__, #expr); \
      std::exit(1);                                                               \
    }                                                                             \
  } while (false)

constexpr int kPin = 7;
enum class Fault {
  None, Status, Blocks, Clock, Config, Conflict, NoMemory, Partial, PartialNoMemory, Translator,
  Poll, Write
};
enum class Owner { Free, Foreign, ForeignBusy, Local };

struct FakeDriver {
  Fault fault = Fault::None;
  rmt_channel_t channel = RMT_CHANNEL_2;
  rmt_source_clk_t clock = RMT_BASECLK_APB;
  Owner owners[RMT_CHANNEL_MAX]{};
  uint8_t foreignBlocks = 1;
  bool routed = false;
  bool output = false;
  bool low = false;
  bool translator = false;
  bool ready = false;
  bool stuck = false;
  bool stopped = false;
  int clockCalls = 0;
  int configCalls = 0;
  int installCalls = 0;
  int translatorCalls = 0;
  int uninstallCalls = 0;
  int writeCalls = 0;
  int completions = 0;
  int releases = 0;
  std::vector<TickType_t> waits;
  const uint8_t* pending = nullptr;
  Bytes submitted;

  // Keep the caller's bytes live until completion or interrupt teardown.
  void checkBuffer() const {
    CHECK(pending != nullptr);
    CHECK(std::equal(submitted.begin(), submitted.end(), pending));
  }

  void complete() {
    checkBuffer();
    pending = nullptr;
    ++completions;
  }
};

static FakeDriver driver;

bool GPIO_IS_VALID_OUTPUT_GPIO(int pin) {
  CHECK(pin >= 0 && pin < GPIO_NUM_MAX);  // Guard the real SDK's bit mask.
  return pin < 22 || pin > 25;  // GPIO22..25 are absent on S2 and S3.
}

esp_err_t rmt_get_channel_status(rmt_channel_status_result_t* channels) {
  if (driver.fault == Fault::Status) return ESP_FAIL;
  for (int i = 0; i < RMT_CHANNEL_MAX; ++i) {
    const Owner owner = driver.owners[i];
    if (owner == Owner::Free) {
      channels->status[i] = RMT_CHANNEL_UNINIT;
    } else if (owner == Owner::ForeignBusy || (owner == Owner::Local && driver.pending)) {
      channels->status[i] = RMT_CHANNEL_BUSY;
    } else {
      channels->status[i] = RMT_CHANNEL_IDLE;
    }
  }
  return ESP_OK;
}

esp_err_t rmt_get_mem_block_num(rmt_channel_t channel, uint8_t* blocks) {
  CHECK(driver.owners[channel] != Owner::Free);
  *blocks = driver.foreignBlocks;
  return driver.fault == Fault::Blocks ? ESP_FAIL : ESP_OK;
}

esp_err_t rmt_get_source_clk(rmt_channel_t channel, rmt_source_clk_t* source) {
  CHECK(driver.owners[channel] != Owner::Free);
  ++driver.clockCalls;
  *source = driver.clock;
  return driver.fault == Fault::Clock ? ESP_FAIL : ESP_OK;
}

esp_err_t rmt_config(const rmt_config_t* cfg) {
  CHECK(cfg->channel == driver.channel && cfg->gpio_num == kPin);
  CHECK(cfg->mem_block_num == 1 && cfg->clk_div == 2 && cfg->flags == 0);
  CHECK(cfg->rmt_mode == RMT_MODE_TX && !cfg->tx_config.loop_en && !cfg->tx_config.carrier_en);
  CHECK(cfg->tx_config.idle_output_en && cfg->tx_config.idle_level == RMT_IDLE_LEVEL_LOW);
  ++driver.configCalls;
  driver.routed = true;  // IDF routes the pin before internal configuration.
  driver.output = driver.low = false;
  return driver.fault == Fault::Config ? ESP_FAIL : ESP_OK;
}

esp_err_t rmt_driver_install(rmt_channel_t channel, size_t rxBytes, int flags) {
  CHECK(channel == driver.channel && driver.routed && driver.owners[channel] == Owner::Free);
  CHECK(rxBytes == 0 && flags == NEOPIXELBUS_RMT_INT_FLAGS);
  ++driver.installCalls;
  if (driver.fault == Fault::Conflict) {
    driver.owners[channel] = Owner::Foreign;
    return ESP_ERR_INVALID_STATE;
  }
  if (driver.fault == Fault::NoMemory) return ESP_ERR_NO_MEM;
  driver.owners[channel] = Owner::Local;
  driver.stopped = false;
  // Interrupt allocation can fail after IDF has created the channel object.
  if (driver.fault == Fault::PartialNoMemory) return ESP_ERR_NO_MEM;
  return driver.fault == Fault::Partial ? ESP_ERR_NOT_FOUND : ESP_OK;
}

esp_err_t rmt_translator_init(rmt_channel_t channel, sample_to_rmt_t translator) {
  CHECK(channel == driver.channel && driver.owners[channel] == Owner::Local);
  CHECK(translator == NeoEsp32RmtSpeedWs2812x::Translate);
  ++driver.translatorCalls;
  if (driver.fault == Fault::Translator) return ESP_FAIL;
  driver.translator = true;
  return ESP_OK;
}

esp_err_t rmt_wait_tx_done(rmt_channel_t channel, TickType_t timeout) {
  CHECK(channel == driver.channel && driver.translator && !driver.stopped);
  CHECK(timeout <= pdMS_TO_TICKS(50));
  driver.waits.push_back(timeout);
  driver.ready = false;
  if (driver.fault == Fault::Poll) {
    driver.fault = Fault::None;  // A second poll must not hide this first error.
    return ESP_FAIL;
  }
  if (driver.pending) {
    driver.checkBuffer();
    if (timeout == 0 || driver.stuck) return ESP_ERR_TIMEOUT;
    driver.complete();
  }
  driver.ready = true;
  return ESP_OK;
}

esp_err_t rmt_write_sample(rmt_channel_t channel, const uint8_t* bytes, size_t length, bool wait) {
  CHECK(channel == driver.channel && driver.translator && !driver.stopped);
  CHECK(!wait && !driver.pending);
  CHECK(driver.ready);  // An async write still takes the driver's TX semaphore.
  driver.ready = false;
  CHECK(length > 0 && length <= 3 * Led::kMaxLedCount);
  ++driver.writeCalls;
  driver.submitted.assign(bytes, bytes + length);
  if (driver.fault == Fault::Write) {
    driver.fault = Fault::None;
    return ESP_FAIL;
  }
  driver.pending = bytes;
  return ESP_OK;
}

esp_err_t rmt_tx_stop(rmt_channel_t channel) {
  CHECK(channel == driver.channel && driver.owners[channel] == Owner::Local && !driver.stopped);
  driver.stopped = true;
  if (driver.pending) driver.checkBuffer();
  return ESP_OK;
}

esp_err_t rmt_driver_uninstall(rmt_channel_t channel) {
  CHECK(channel == driver.channel && driver.owners[channel] == Owner::Local);
  CHECK(!driver.translator || driver.stopped);
  if (driver.pending) {
    driver.checkBuffer();
    driver.pending = nullptr;
  }
  ++driver.uninstallCalls;
  driver.owners[channel] = Owner::Free;
  driver.translator = false;
  return ESP_OK;
}

void esp_rom_gpio_connect_out_signal(uint32_t pin, uint32_t signal, bool invert, bool invertEnable) {
  CHECK(pin == kPin && signal == SIG_GPIO_OUT_IDX && !invert && !invertEnable);
  CHECK(driver.routed && driver.owners[driver.channel] != Owner::Local);
  driver.routed = false;
  ++driver.releases;
}

esp_err_t gpio_set_direction(gpio_num_t pin, gpio_mode_t mode) {
  CHECK(pin == kPin && mode == GPIO_MODE_OUTPUT);
  CHECK(driver.releases > 0 && !driver.routed && !driver.output);
  driver.output = true;
  return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level) {
  CHECK(pin == kPin && level == 0);
  CHECK(driver.releases > 0 && !driver.routed && !driver.low);
  driver.low = true;
  return ESP_OK;
}

static Config config() {
  Config cfg;
  cfg.dataPin = kPin;
  cfg.rmtChannel = driver.channel;
  cfg.ledCount = 1;
  return cfg;
}

static void testValidation() {
  driver = FakeDriver{};
  Led led;
  Config cfg = config();
  for (int pin : {-1, 22, 255}) {
    cfg.dataPin = pin;
    CHECK(led.begin(cfg).code == Err::INVALID_CONFIG);
  }
  cfg = config();
  cfg.rmtChannel = 4;
  CHECK(led.begin(cfg).code == Err::INVALID_CONFIG);
  CHECK(driver.configCalls == 0 && driver.installCalls == 0);
  CHECK(led.begin(config()).ok());
  cfg = config();
  cfg.ledCount = 0;
  CHECK(led.begin(cfg).code == Err::INVALID_CONFIG);
  CHECK(led.isInitialized() && led.config().ledCount == 1);
  CHECK(driver.installCalls == 1 && driver.releases == 0);
}

static void testOverlap() {
  driver = FakeDriver{};
  Led led;
  driver.owners[driver.channel] = Owner::Foreign;
  CHECK(led.begin(config()).code == Err::RESOURCE_BUSY);
  driver.owners[driver.channel] = Owner::ForeignBusy;
  CHECK(led.begin(config()).code == Err::RESOURCE_BUSY);
  driver.owners[driver.channel] = Owner::Free;
  driver.owners[1] = Owner::Foreign;
  driver.foreignBlocks = 2;
  CHECK(led.begin(config()).code == Err::RESOURCE_BUSY);
  CHECK(driver.configCalls == 0 && driver.installCalls == 0);
  driver.foreignBlocks = 1;
  CHECK(led.begin(config()).ok());
  led.end();
  CHECK(driver.owners[1] == Owner::Foreign);
}

static void testSharedClock() {
  driver = FakeDriver{};
  driver.channel = RMT_CHANNEL_0;
  Led led;
  // On S3 even a disjoint RX channel uses the same source clock.
  driver.owners[RMT_CHANNEL_4] = Owner::Foreign;
  driver.clock = RMT_BASECLK_XTAL;
  CHECK(led.begin(config()).code == Err::RESOURCE_BUSY);
  driver.clock = RMT_BASECLK_APB;
  driver.owners[1] = Owner::ForeignBusy;
  CHECK(led.begin(config()).code == Err::RESOURCE_BUSY);
  CHECK(driver.configCalls == 0 && driver.installCalls == 0);
  driver.owners[1] = Owner::Foreign;
  driver.clockCalls = 0;
  CHECK(led.begin(config()).ok());
  CHECK(driver.clockCalls == 1);  // One group clock for both installed channels.
  led.tick(0);
  led.end();
  CHECK(driver.owners[1] == Owner::Foreign && driver.owners[RMT_CHANNEL_4] == Owner::Foreign);
}

static void testRollback(Fault fault, Err expected, int detail, int configs, int installs,
                         int translators, int uninstalls) {
  driver = FakeDriver{};
  driver.fault = fault;
  if (fault == Fault::Blocks) driver.owners[1] = Owner::Foreign;
  if (fault == Fault::Clock) driver.owners[RMT_CHANNEL_4] = Owner::Foreign;
  Led led;
  const auto status = led.begin(config());
  CHECK(status.code == expected && status.detail == detail);
  CHECK(!led.isInitialized() && led.lastStatus().code == expected && led.lastStatus().detail == detail);
  led.end();
  led.end();
  CHECK(driver.configCalls == configs && driver.installCalls == installs);
  CHECK(driver.translatorCalls == translators && driver.uninstallCalls == uninstalls);
  CHECK(driver.writeCalls == 0 && !driver.routed && driver.releases == configs);
  if (configs) CHECK(driver.output && driver.low);
  if (fault == Fault::Conflict) {
    CHECK(driver.owners[driver.channel] == Owner::Foreign);
    driver.owners[driver.channel] = Owner::Free;  // The other user releases its channel.
  }
  CHECK(driver.owners[driver.channel] == Owner::Free);
  driver.fault = Fault::None;
  CHECK(led.begin(config()).ok() && led.isInitialized());
  led.tick(0);
  CHECK(driver.writeCalls == 1);
}

static void testOutput(StatusLed::ColorOrder order) {
  driver = FakeDriver{};
  Led led;
  auto cfg = config();
  cfg.colorOrder = order;
  cfg.ledCount = Led::kMaxLedCount;
  cfg.rmtFullFrameBuffer = true;  // NeoPixelBus still uses one block.
  CHECK(led.begin(cfg).ok());
  CHECK(led.setAllMode(StatusLed::Mode::Solid).ok());
  CHECK(led.setColor(0, {1, 2, 3}).ok());
  CHECK(led.setColor(cfg.ledCount - 1, {4, 5, 6}).ok());
  led.tick(0);
  const bool grb = order == StatusLed::ColorOrder::GRB;
  Bytes expected(cfg.ledCount * 3, 0);
  expected[0] = grb ? 2 : 1;
  expected[1] = grb ? 1 : 2;
  expected[2] = 3;
  expected[expected.size() - 3] = grb ? 5 : 4;
  expected[expected.size() - 2] = grb ? 4 : 5;
  expected.back() = 6;
  CHECK(driver.submitted == expected);
  CHECK(led.setColor(0, {7, 8, 9}).ok());
  led.tick(1);
  CHECK(led.setColor(0, {10, 11, 12}).ok());
  led.tick(2);
  CHECK(driver.writeCalls == 1 && led.outputErrorCount() == 0);
  driver.complete();
  led.tick(3);
  expected[0] = grb ? 11 : 10;
  expected[1] = grb ? 10 : 11;
  expected[2] = 12;
  CHECK(driver.submitted == expected);
  driver.complete();
  led.tick(4);
  CHECK(driver.writeCalls == 2);
  for (auto wait : driver.waits) CHECK(wait == 0);
  led.end();
  CHECK(driver.writeCalls == 3 && driver.submitted == Bytes(expected.size(), 0));
}

static void testRetry(Fault fault) {
  driver = FakeDriver{};
  Led led;
  CHECK(led.begin(config()).ok());
  driver.fault = fault;
  led.tick(0);
  CHECK(led.lastOutputStatus().code == Err::HARDWARE_FAULT);
  CHECK(led.lastOutputStatus().detail == ESP_FAIL);
  CHECK(led.outputErrorCount() == 1 && !driver.pending);
  CHECK(driver.writeCalls == (fault == Fault::Poll ? 0 : 1));
  const auto polls = driver.waits.size();
  led.tick(99);
  CHECK(driver.waits.size() == polls && !driver.pending);
  led.tick(100);
  CHECK(driver.pending && led.outputErrorCount() == 1);
  CHECK(led.lastOutputStatus().code == Err::HARDWARE_FAULT);
  CHECK(led.lastOutputStatus().detail == ESP_FAIL);
}

enum class Shutdown { Idle, Busy, Stuck, BlankFailure, BlankStuck };

static void testShutdown(Shutdown scenario) {
  driver = FakeDriver{};
  {
    Led led;
    CHECK(led.begin(config()).ok());
    CHECK(led.setPreset(0, StatusLed::StatusPreset::Ready).ok());
    led.tick(0);
    CHECK(driver.submitted == Bytes({255, 0, 0}));
    if (scenario == Shutdown::Idle || scenario == Shutdown::BlankStuck) driver.complete();
    driver.stuck = scenario == Shutdown::Stuck || scenario == Shutdown::BlankStuck;
    if (scenario == Shutdown::BlankFailure) driver.fault = Fault::Write;
    driver.waits.clear();
    led.end();
    CHECK(!led.isInitialized());
    led.end();
  }
  CHECK(driver.waits.size() <= 2);
  CHECK(driver.writeCalls == (scenario == Shutdown::Stuck ? 1 : 2));
  if (scenario != Shutdown::Stuck) CHECK(driver.submitted == Bytes({0, 0, 0}));
  if (scenario == Shutdown::Idle || scenario == Shutdown::Busy) {
    CHECK(driver.completions == 2);
  } else {
    CHECK(driver.completions == (scenario == Shutdown::Stuck ? 0 : 1));
  }
  CHECK(driver.uninstallCalls == 1 && driver.releases == 1 && !driver.pending);
  CHECK(!driver.routed && driver.output && driver.low);
}

int main() {
  testValidation();
  testOverlap();
  testSharedClock();
  // Expected config, install, translator and uninstall calls for each fault.
  testRollback(Fault::Status, Err::HARDWARE_FAULT, ESP_FAIL, 0, 0, 0, 0);
  testRollback(Fault::Blocks, Err::HARDWARE_FAULT, ESP_FAIL, 0, 0, 0, 0);
  testRollback(Fault::Clock, Err::HARDWARE_FAULT, ESP_FAIL, 0, 0, 0, 0);
  testRollback(Fault::Config, Err::HARDWARE_FAULT, ESP_FAIL, 1, 0, 0, 0);
  testRollback(Fault::Conflict, Err::RESOURCE_BUSY, ESP_ERR_INVALID_STATE, 1, 1, 0, 0);
  testRollback(Fault::NoMemory, Err::OUT_OF_MEMORY, ESP_ERR_NO_MEM, 1, 1, 0, 0);
  testRollback(Fault::Partial, Err::HARDWARE_FAULT, ESP_ERR_NOT_FOUND, 1, 1, 0, 1);
  testRollback(Fault::PartialNoMemory, Err::OUT_OF_MEMORY, ESP_ERR_NO_MEM, 1, 1, 0, 1);
  testRollback(Fault::Translator, Err::HARDWARE_FAULT, ESP_FAIL, 1, 1, 1, 1);
  testOutput(StatusLed::ColorOrder::GRB);
  testOutput(StatusLed::ColorOrder::RGB);
  testRetry(Fault::Poll);
  testRetry(Fault::Write);
  testShutdown(Shutdown::Idle);
  testShutdown(Shutdown::Busy);
  testShutdown(Shutdown::Stuck);
  testShutdown(Shutdown::BlankFailure);
  testShutdown(Shutdown::BlankStuck);
  std::puts("NeoPixelBus lifecycle passed");
}
