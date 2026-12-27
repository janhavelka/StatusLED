/**
 * @file StatusLedBackendNeoPixelBus.cpp
 * @brief NeoPixelBus backend for StatusLed.
 */

#include "StatusLedBackend.h"
#include "StatusLedInternal.h"

#if STATUSLED_BACKEND_NEOPIXELBUS

#include <esp_idf_version.h>

// NeoPixelBus drives the LEDs through the legacy <driver/rmt.h> API. The pinned
// 2.7.6 needs Arduino-ESP32 2.x (ESP-IDF 4.4); 2.8.0 and later build on
// ESP-IDF 5.x only through the deprecated RMT shim, and that shim is gone in
// ESP-IDF 6.0. Fail here rather than deep inside the dependency.
#if ESP_IDF_VERSION_MAJOR >= 5
#error "STATUSLED_BACKEND_NEOPIXELBUS requires Arduino-ESP32 2.x (ESP-IDF 4.4). Select STATUSLED_BACKEND_IDF5_WS2812 instead."
#endif

#include <NeoPixelBus.h>
#include <new>
#include <string.h>

#include "driver/gpio.h"
#include "driver/rmt.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#include "soc/soc_caps.h"

namespace StatusLed {
namespace {

Status driverError(esp_err_t err, const char* message) {
  return Status(err == ESP_ERR_NO_MEM ? Err::OUT_OF_MEMORY : Err::HARDWARE_FAULT, err, message);
}

// A channel can be free but its memory borrowed by an earlier channel. The
// application must serialize all legacy RMT setup and teardown across users.
Status checkChannel(uint8_t requested) {
  rmt_channel_status_result_t channels{};
  esp_err_t err = rmt_get_channel_status(&channels);
  if (err != ESP_OK) {
    return driverError(err, "rmt_get_channel_status failed");
  }
  if (channels.status[requested] != RMT_CHANNEL_UNINIT) {
    return Status(Err::RESOURCE_BUSY, requested, "RMT channel already installed");
  }
  for (uint8_t ch = 0; ch < requested; ++ch) {
    if (channels.status[ch] == RMT_CHANNEL_UNINIT) {
      continue;
    }
    uint8_t blocks = 0;
    err = rmt_get_mem_block_num(static_cast<rmt_channel_t>(ch), &blocks);
    if (err != ESP_OK) {
      return driverError(err, "rmt_get_mem_block_num failed");
    }
    if (ch + blocks > requested) {
      return Status(Err::RESOURCE_BUSY, ch, "RMT memory is already in use");
    }
  }
#if !SOC_RMT_CHANNEL_CLK_INDEPENDENT
  // S3 rmt_config() briefly gates the entire group's clock and selects APB.
  // Even a disjoint TX or RX channel shares that clock. S2 clocks are per channel.
  rmt_channel_t owner = RMT_CHANNEL_MAX;
  for (uint8_t ch = 0; ch < RMT_CHANNEL_MAX; ++ch) {
    if (channels.status[ch] == RMT_CHANNEL_BUSY) {
      return Status(Err::RESOURCE_BUSY, ch, "Shared RMT clock is in use");
    }
    if (channels.status[ch] == RMT_CHANNEL_IDLE) {
      owner = static_cast<rmt_channel_t>(ch);
    }
  }
  if (owner != RMT_CHANNEL_MAX) {
    rmt_source_clk_t source;
    err = rmt_get_source_clk(owner, &source);
    if (err != ESP_OK) {
      return driverError(err, "rmt_get_source_clk failed");
    }
    if (source != RMT_BASECLK_APB) {
      return Status(Err::RESOURCE_BUSY, owner, "Shared RMT clock is not APB");
    }
  }
#endif
  return Ok();
}

// Use NeoPixelBus's wire format and translator, but own the RMT lifecycle.
// The stock method checks setup and teardown with ESP_ERROR_CHECK, which
// either aborts or discards the error depending on the assertion settings.
class BackendNeoPixelBus final : public BackendBase {
 public:
  ~BackendNeoPixelBus() override { end(); }

  Status begin(const Config& config) override {
    end();
    if (config.dataPin < 0 || config.dataPin >= GPIO_NUM_MAX ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config.dataPin)) {
      return Status(Err::INVALID_CONFIG, config.dataPin, "dataPin is not a valid output GPIO");
    }
    if (config.ledCount == 0 || config.ledCount > StatusLed::kMaxLedCount) {
      return Status(Err::INVALID_CONFIG, config.ledCount, "ledCount out of range");
    }
    if (config.rmtChannel > 3) {
      return Status(Err::INVALID_CONFIG, config.rmtChannel, "rmtChannel is not TX capable");
    }
    const Status available = checkChannel(config.rmtChannel);
    if (!available.ok()) {
      return available;
    }

    _channel = static_cast<rmt_channel_t>(config.rmtChannel);
    // IDF 4.4 routes the dedicated pin before finishing rmt_config().
    _gpio = static_cast<gpio_num_t>(config.dataPin);
    const Status setup = installDriver();
    if (!setup.ok()) {
      end();
      return setup;
    }
    _count = config.ledCount;  // Only fully initialized channels may transmit.
    return Ok();
  }

  void end() override {
    if (_count != 0) {
      const auto waitTicks = pdMS_TO_TICKS(kCleanupWaitMs);
      if (rmt_wait_tx_done(_channel, waitTicks) == ESP_OK) {
        memset(_payload, 0, _count * kBytesPerPixel);
        if (submit(_count) == ESP_OK) {
          (void)rmt_wait_tx_done(_channel, waitTicks);
        }
      }
      // Even on timeout, stop TX and disable driver refills before the
      // payload is released. All submissions use wait_tx_done=false.
      (void)rmt_tx_stop(_channel);
      _count = 0;
    }
    if (_installed) {
      (void)rmt_driver_uninstall(_channel);
      _installed = false;
    }
    if (_gpio != GPIO_NUM_NC) {
      esp_rom_gpio_connect_out_signal(_gpio, SIG_GPIO_OUT_IDX, false, false);
      (void)gpio_set_direction(_gpio, GPIO_MODE_OUTPUT);
      (void)gpio_set_level(_gpio, 0);
      _gpio = GPIO_NUM_NC;
    }
    _pollResult = ESP_ERR_TIMEOUT;
  }

  bool canShow() const override {
    if (_count == 0) {
      return false;
    }
    // The engine calls show() immediately on true. Pass a one-shot driver
    // error through this boolean interface without losing it to a second poll.
    _pollResult = rmt_wait_tx_done(_channel, 0);
    return _pollResult != ESP_ERR_TIMEOUT;
  }

  Status show(const RgbColor* frame, uint8_t count, ColorOrder order) override {
    if (_count == 0) {
      return Status(Err::NOT_INITIALIZED, 0, "Backend not initialized");
    }
    if (frame == nullptr) {
      return Status(Err::INVALID_CONFIG, 0, "frame must not be null");
    }
    if (count == 0 || count > _count) {
      return Status(Err::INVALID_CONFIG, count, "count out of range");
    }
    if (_pollResult == ESP_ERR_TIMEOUT && !canShow()) {
      return Status(Err::RESOURCE_BUSY, 0, "NeoPixelBus busy");
    }
    const esp_err_t ready = _pollResult;
    _pollResult = ESP_ERR_TIMEOUT;
    if (ready != ESP_OK) {
      return driverError(ready, "rmt_wait_tx_done failed");
    }

    // NeoGrbFeature emits green first. Pre-swap for RGB strips only.
    for (uint8_t i = 0; i < count; ++i) {
      const RgbColor& c = frame[i];
      const ::RgbColor pixel = order == ColorOrder::GRB ? ::RgbColor(c.r, c.g, c.b)
                                                       : ::RgbColor(c.g, c.r, c.b);
      NeoGrbFeature::applyPixelColor(_payload, i, pixel);
    }
    const esp_err_t err = submit(count);
    return err == ESP_OK ? Ok() : driverError(err, "rmt_write_sample failed");
  }

 private:
  Status installDriver() {
    rmt_config_t cfg{};
    cfg.rmt_mode = RMT_MODE_TX;
    cfg.channel = _channel;
    cfg.gpio_num = _gpio;
    cfg.mem_block_num = 1;
    cfg.clk_div = NeoEsp32RmtSpeedWs2812x::RmtClockDivider;
    cfg.tx_config.idle_output_en = true;
    cfg.tx_config.idle_level = RMT_IDLE_LEVEL_LOW;
    cfg.tx_config.carrier_level = RMT_CARRIER_LEVEL_LOW;
    esp_err_t err = rmt_config(&cfg);
    if (err != ESP_OK) {
      return driverError(err, "rmt_config failed");
    }

    err = rmt_driver_install(_channel, 0, NEOPIXELBUS_RMT_INT_FLAGS);
    if (err == ESP_ERR_INVALID_STATE) {
      return Status(Err::RESOURCE_BUSY, err, "RMT channel already installed");
    }
    if (err != ESP_OK) {
      // IDF can fail during ISR registration after allocating the channel.
      // Under serialized ownership only this attempt could have acquired it.
      rmt_channel_status_result_t channels{};
      _installed = rmt_get_channel_status(&channels) == ESP_OK &&
                   channels.status[_channel] != RMT_CHANNEL_UNINIT;
      return driverError(err, "rmt_driver_install failed");
    }
    _installed = true;
    err = rmt_translator_init(_channel, NeoEsp32RmtSpeedWs2812x::Translate);
    return err == ESP_OK ? Ok() : driverError(err, "rmt_translator_init failed");
  }

  esp_err_t submit(uint8_t count) {
    // IDF takes the TX semaphore even for asynchronous writes. Both callers
    // just released it via wait_tx_done. The application must keep other
    // users' channel-status queries out of this interval.
    return rmt_write_sample(_channel, _payload, count * kBytesPerPixel, false);
  }

  static constexpr uint32_t kCleanupWaitMs = 50;
  uint8_t _payload[StatusLed::kMaxLedCount * kBytesPerPixel]{};
  rmt_channel_t _channel = RMT_CHANNEL_0;
  gpio_num_t _gpio = GPIO_NUM_NC;
  bool _installed = false;
  uint8_t _count = 0;
  mutable esp_err_t _pollResult = ESP_ERR_TIMEOUT;
};

}  // namespace

BackendBase* createBackend() {
  return new (std::nothrow) BackendNeoPixelBus();
}

void destroyBackend(BackendBase* backend) {
  delete backend;
}

}  // namespace StatusLed

#endif  // STATUSLED_BACKEND_NEOPIXELBUS
