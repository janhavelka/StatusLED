/**
 * @file main.cpp
 * @brief Interactive CLI example for StatusLed.
 *
 * Demonstrates library lifecycle with serial commands.
 * Type 'help' for available commands.
 */

#include <Arduino.h>
#include <ctype.h>
#include <string.h>

#include "examples/common/BoardPins.h"
#include "examples/common/CliNames.h"
#include "examples/common/CliParse.h"
#include "examples/common/CliStress.h"
#include "examples/common/Log.h"
#include "StatusLed/StatusLed.h"
#include "StatusLed/Version.h"

static StatusLed::StatusLed g_leds;
static cli::StressState g_stress;
static char g_line[128];
static uint8_t g_line_len = 0;

static void print_help_section(const char* title) {
  Serial.printf("%s[%s]%s\n", LOG_COLOR_GREEN, title, LOG_COLOR_RESET);
}

static void print_help_item(const char* cmd, const char* desc) {
  Serial.printf("  %s%-42s%s - %s\n", LOG_COLOR_CYAN, cmd, LOG_COLOR_RESET, desc);
}

static const char* backend_name(StatusLed::BackendType backend) {
  switch (backend) {
    case StatusLed::BackendType::IdfWs2812:
      return "idf-ws2812";
    case StatusLed::BackendType::Idf5Ws2812:
      return "idf5-ws2812";
    case StatusLed::BackendType::NeoPixelBus:
      return "neopixelbus";
    case StatusLed::BackendType::Null:
      return "null";
    default:
      return "unknown";
  }
}

static bool log_status(const StatusLed::Status& st) {
  if (!st.ok()) {
    LOGE("command failed: %s", st.msg);
    return false;
  }
  return true;
}

static int split_args(char* line, char* argv[], int max_args) {
  int argc = 0;
  char* p = line;
  while (*p && argc < max_args) {
    while (*p && isspace(static_cast<unsigned char>(*p))) {
      ++p;
    }
    if (!*p) {
      break;
    }
    argv[argc++] = p;
    while (*p && !isspace(static_cast<unsigned char>(*p))) {
      ++p;
    }
    if (*p) {
      *p = '\0';
      ++p;
    }
  }
  return argc;
}

static char* read_line() {
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      g_line[g_line_len] = '\0';
      g_line_len = 0;
      return g_line;
    }
    if (g_line_len + 1U < sizeof(g_line)) {
      g_line[g_line_len++] = c;
    }
  }
  return nullptr;
}

static void print_version() {
  Serial.print(F("Version: "));
  Serial.println(StatusLed::VERSION);
  Serial.print(F("Built:   "));
  Serial.println(StatusLed::BUILD_TIMESTAMP);
  Serial.print(F("Commit:  "));
  Serial.print(StatusLed::GIT_COMMIT);
  Serial.print(F(" ("));
  Serial.print(StatusLed::GIT_STATUS);
  Serial.println(F(")"));
}

static void print_help() {
  Serial.println();
  Serial.printf("%s=== StatusLed CLI Help ===%s\n", LOG_COLOR_CYAN, LOG_COLOR_RESET);
  print_version();
  Serial.println();
  print_help_section("Common");
  print_help_item("help", "Show this help");
  print_help_item("version", "Print build/version metadata");
  Serial.println();
  print_help_section("Lifecycle");
  print_help_item("begin [pin] [count] [grb|rgb] [rmt] [smooth_ms] [full_frame]", "Initialize driver");
  print_help_item("end", "Stop driver");
  print_help_item("stress on [period_ms]", "Enable mixed stress mode");
  print_help_item("stress off", "Disable stress mode");
  Serial.println();
  print_help_section("Inspect");
  print_help_item("info", "Print version, backend, config, and last status");
  print_help_item("status [index]", "Show LED snapshot (one or all)");
  print_help_item("config", "Print active configuration");
  print_help_item("last", "Print last driver status");
  print_help_item("list_modes", "List mode names");
  print_help_item("list_presets", "List preset names");
  Serial.println();
  print_help_section("Control");
  print_help_item("mode <i> <mode>", "Set mode");
  print_help_item("modep <i> <mode> <period> <on> <rise> <fall> <min> <max>", "Set mode with params");
  print_help_item("color <i> <r> <g> <b>", "Set primary color");
  print_help_item("alt <i> <r> <g> <b>", "Set secondary color");
  print_help_item("preset <i> <preset>", "Set current preset");
  print_help_item("default <i> <preset>", "Set default preset");
  print_help_item("temp <i> <preset> <duration_ms>", "Set temporary preset");
  print_help_item("bright <i> <level>", "Set LED brightness");
  print_help_item("gbright <level>", "Set global brightness");
  print_help_item("clear", "Clear all LEDs");
  print_help_item("cleartemp <i>", "Clear temporary state");
  print_help_item("allpreset <preset>", "Set preset on all LEDs");
  print_help_item("allmode <mode>", "Set mode on all LEDs");
  print_help_item("allcolor <r> <g> <b>", "Set color on all LEDs");
  print_help_item("refresh", "Force refresh");
  Serial.println();
}

static void print_config() {
  Serial.print(F("dataPin="));
  Serial.print(g_leds.config().dataPin);
  Serial.print(F(" ledCount="));
  Serial.print(g_leds.config().ledCount);
  Serial.print(F(" order="));
  Serial.printf("%s%s%s",
                LOG_COLOR_CYAN,
                g_leds.config().colorOrder == StatusLed::ColorOrder::GRB ? "GRB" : "RGB",
                LOG_COLOR_RESET);
  Serial.print(F(" rmt="));
  Serial.print(g_leds.config().rmtChannel);
  Serial.print(F(" smoothStepMs="));
  Serial.print(g_leds.config().smoothStepMs);
  Serial.print(F(" fullFrame="));
  Serial.println(g_leds.config().rmtFullFrameBuffer ? 1 : 0);
}

static void print_info() {
  print_version();
  Serial.print(F("Backend: "));
  Serial.println(backend_name(StatusLed::kSelectedBackend));
  Serial.print(F("Initialized: "));
  Serial.println(g_leds.isInitialized() ? "true" : "false");
  Serial.print(F("Configured LEDs: "));
  Serial.println(g_leds.ledCount());
  Serial.print(F("Config: "));
  print_config();

  const StatusLed::Status st = g_leds.lastStatus();
  Serial.print(F("Last status: code="));
  Serial.print(st.ok() ? LOG_COLOR_GREEN : LOG_COLOR_RED);
  Serial.print(static_cast<int>(st.code));
  Serial.print(LOG_COLOR_RESET);
  Serial.print(F(" inProgress="));
  Serial.print(st.inProgress() ? "true" : "false");
  Serial.print(F(" detail="));
  Serial.print(st.detail);
  Serial.print(F(" msg="));
  if (st.msg && st.msg[0] != '\0') {
    Serial.printf("%s%s%s\n", LOG_COLOR_YELLOW, st.msg, LOG_COLOR_RESET);
  } else {
    Serial.println("-");
  }
  const StatusLed::Status output = g_leds.lastOutputStatus();
  Serial.printf("Output errors: %lu last: code=%u detail=%ld msg=%s\n",
                static_cast<unsigned long>(g_leds.outputErrorCount()),
                static_cast<unsigned>(output.code), static_cast<long>(output.detail),
                output.msg != nullptr && output.msg[0] != '\0' ? output.msg : "-");
}

static void print_status_one(uint8_t index) {
  StatusLed::LedSnapshot snap;
  const StatusLed::Status st = g_leds.getLedSnapshot(index, &snap);
  if (!st.ok()) {
    LOGE("snapshot failed: %s", st.msg);
    return;
  }
  Serial.print(F("LED "));
  Serial.print(index);
  Serial.print(F(" mode="));
  Serial.print(cli::modeName(snap.mode));
  Serial.print(F(" preset="));
  Serial.print(cli::presetName(snap.preset));
  Serial.print(F(" default="));
  Serial.print(cli::presetName(snap.defaultPreset));
  Serial.print(F(" color="));
  Serial.print(snap.color.r);
  Serial.print(F(","));
  Serial.print(snap.color.g);
  Serial.print(F(","));
  Serial.print(snap.color.b);
  Serial.print(F(" alt="));
  Serial.print(snap.altColor.r);
  Serial.print(F(","));
  Serial.print(snap.altColor.g);
  Serial.print(F(","));
  Serial.print(snap.altColor.b);
  Serial.print(F(" brightness="));
  Serial.print(snap.brightness);
  Serial.print(F(" intensity="));
  Serial.print(snap.intensity);
  if (snap.tempActive) {
    Serial.print(F(" temp="));
    Serial.print(snap.tempRemainingMs);
    Serial.print(F("ms"));
  }
  Serial.println();
}

static void list_modes() {
  Serial.println(F("Modes:"));
  for (const auto& item : cli::kModes) {
    Serial.print(F("  "));
    Serial.println(item.name);
  }
}

static void list_presets() {
  Serial.println(F("Presets:"));
  for (const auto& item : cli::kPresets) {
    Serial.print(F("  "));
    Serial.println(item.name);
  }
}

static void begin_default() {
  StatusLed::Config cfg;
  cfg.dataPin = pins::LED_DATA;
  cfg.ledCount = pins::LED_COUNT;

  const StatusLed::Status st = g_leds.begin(cfg);
  if (!st.ok()) {
    LOGE("begin failed: %s", st.msg);
    return;
  }

  log_status(g_leds.setPreset(0, StatusLed::StatusPreset::Ready));
  if (cfg.ledCount > 1) {
    log_status(g_leds.setPreset(1, StatusLed::StatusPreset::Busy));
  }
  if (cfg.ledCount > 2) {
    log_status(g_leds.setPreset(2, StatusLed::StatusPreset::Warning));
  }
  LOGI("Started with defaults. dataPin=%d ledCount=%u", cfg.dataPin, cfg.ledCount);
}

static void handle_command(char* line) {
  char* argv[12];
  const int argc = split_args(line, argv, 12);
  if (argc == 0) {
    return;
  }

  if (strcmp(argv[0], "help") == 0) {
    print_help();
    return;
  }

  if (strcmp(argv[0], "version") == 0) {
    print_version();
    return;
  }

  if (strcmp(argv[0], "info") == 0) {
    print_info();
    return;
  }

  if (strcmp(argv[0], "begin") == 0) {
    int pin = pins::LED_DATA;
    uint8_t count = pins::LED_COUNT;
    StatusLed::ColorOrder order = StatusLed::ColorOrder::GRB;
    uint8_t rmt = 0;
    uint16_t smooth = 20;
    uint8_t fullFrame = 0;

    if (argc > 1) {
      uint8_t parsedPin = 0;
      if (!cli::parseU8(argv[1], &parsedPin, UINT8_MAX)) {
        LOGE("invalid data pin");
        return;
      }
      pin = parsedPin;
    }
    if (argc > 2) {
      if (!cli::parseU8(argv[2], &count, StatusLed::StatusLed::kMaxLedCount)) {
        LOGE("invalid LED count");
        return;
      }
    }
    if (argc > 3) {
      if (strcmp(argv[3], "rgb") == 0) {
        order = StatusLed::ColorOrder::RGB;
      } else if (strcmp(argv[3], "grb") == 0) {
        order = StatusLed::ColorOrder::GRB;
      } else {
        LOGE("invalid color order");
        return;
      }
    }
    if (argc > 4) {
      if (!cli::parseU8(argv[4], &rmt, 3)) {
        LOGE("invalid RMT channel");
        return;
      }
    }
    if (argc > 5) {
      if (!cli::parseU16(argv[5], &smooth, 5, 1000)) {
        LOGE("invalid smooth_ms");
        return;
      }
    }

    if (argc > 6 && !cli::parseU8(argv[6], &fullFrame, 1)) {
      LOGE("invalid full_frame (0 or 1)");
      return;
    }
    StatusLed::Config cfg;
    cfg.rmtFullFrameBuffer = fullFrame != 0;
    cfg.dataPin = pin;
    cfg.ledCount = count;
    cfg.colorOrder = order;
    cfg.rmtChannel = rmt;
    cfg.smoothStepMs = smooth;

    const StatusLed::Status st = g_leds.begin(cfg);
    if (!st.ok()) {
      LOGE("begin failed: %s", st.msg);
    } else {
      LOGI("Started.");
    }
    return;
  }

  if (strcmp(argv[0], "end") == 0) {
    g_leds.end();
    LOGI("Stopped.");
    return;
  }

  if (strcmp(argv[0], "status") == 0) {
    if (!g_leds.isInitialized()) {
      LOGI("Not running.");
      Serial.printf("  Driver: %sNOT_RUNNING%s\n", LOG_COLOR_YELLOW, LOG_COLOR_RESET);
      return;
    }
    if (argc > 1) {
      uint32_t idx = 0;
      if (cli::parseU32(argv[1], &idx) && idx <= UINT8_MAX) {
        print_status_one(static_cast<uint8_t>(idx));
      } else {
        LOGE("invalid index");
      }
    } else {
      for (uint8_t i = 0; i < g_leds.ledCount(); ++i) {
        print_status_one(i);
      }
    }
    return;
  }

  if (strcmp(argv[0], "config") == 0) {
    print_config();
    return;
  }

  if (strcmp(argv[0], "last") == 0) {
    const StatusLed::Status st = g_leds.lastStatus();
    Serial.print(F("last: code="));
    Serial.print(st.ok() ? LOG_COLOR_GREEN : LOG_COLOR_RED);
    Serial.print(static_cast<int>(st.code));
    Serial.print(LOG_COLOR_RESET);
    Serial.print(F(" inProgress="));
    Serial.print(st.inProgress() ? "true" : "false");
    Serial.print(F(" detail="));
    Serial.print(st.detail);
    Serial.print(F(" msg="));
    if (st.msg && st.msg[0] != '\0') {
      Serial.printf("%s%s%s\n", LOG_COLOR_YELLOW, st.msg, LOG_COLOR_RESET);
    } else {
      Serial.println("-");
    }
    return;
  }

  if (strcmp(argv[0], "list_modes") == 0) {
    list_modes();
    return;
  }

  if (strcmp(argv[0], "list_presets") == 0) {
    list_presets();
    return;
  }

  if (strcmp(argv[0], "mode") == 0 && argc >= 3) {
    uint32_t idx = 0;
    if (!cli::parseU32(argv[1], &idx)) {
      LOGE("invalid index");
      return;
    }
    StatusLed::Mode mode;
    if (!cli::parseMode(argv[2], &mode)) {
      LOGE("invalid mode");
      return;
    }
    if (idx > UINT8_MAX) {
      LOGE("invalid index");
      return;
    }
    log_status(g_leds.setMode(static_cast<uint8_t>(idx), mode));
    return;
  }

  if (strcmp(argv[0], "modep") == 0 && argc >= 9) {
    uint32_t idx = 0;
    if (!cli::parseU32(argv[1], &idx)) {
      LOGE("invalid index");
      return;
    }
    StatusLed::Mode mode;
    if (!cli::parseMode(argv[2], &mode)) {
      LOGE("invalid mode");
      return;
    }
    if (idx > UINT8_MAX) {
      LOGE("invalid index");
      return;
    }
    StatusLed::ModeParams params;
    if (!cli::parseU16(argv[3], &params.periodMs, 1, UINT16_MAX) ||
        !cli::parseU16(argv[4], &params.onMs, 0, UINT16_MAX) ||
        !cli::parseU16(argv[5], &params.riseMs, 0, UINT16_MAX) ||
        !cli::parseU16(argv[6], &params.fallMs, 0, UINT16_MAX) ||
        !cli::parseU8(argv[7], &params.minLevel, 255) ||
        !cli::parseU8(argv[8], &params.maxLevel, 255)) {
      LOGE("invalid mode parameters");
      return;
    }
    log_status(g_leds.setMode(static_cast<uint8_t>(idx), mode, params));
    return;
  }

  if (strcmp(argv[0], "color") == 0 && argc >= 5) {
    uint32_t idx = 0;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    if (cli::parseU32(argv[1], &idx) && idx <= UINT8_MAX &&
        cli::parseU8(argv[2], &r, 255) &&
        cli::parseU8(argv[3], &g, 255) &&
        cli::parseU8(argv[4], &b, 255)) {
      log_status(g_leds.setColor(static_cast<uint8_t>(idx), StatusLed::RgbColor(r, g, b)));
    } else {
      LOGE("invalid color args");
    }
    return;
  }

  if (strcmp(argv[0], "alt") == 0 && argc >= 5) {
    uint32_t idx = 0;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    if (cli::parseU32(argv[1], &idx) && idx <= UINT8_MAX &&
        cli::parseU8(argv[2], &r, 255) &&
        cli::parseU8(argv[3], &g, 255) &&
        cli::parseU8(argv[4], &b, 255)) {
      log_status(g_leds.setSecondaryColor(static_cast<uint8_t>(idx), StatusLed::RgbColor(r, g, b)));
    } else {
      LOGE("invalid color args");
    }
    return;
  }

  if (strcmp(argv[0], "preset") == 0 && argc >= 3) {
    uint32_t idx = 0;
    StatusLed::StatusPreset preset;
    if (!cli::parseU32(argv[1], &idx) || !cli::parsePreset(argv[2], &preset)) {
      LOGE("invalid preset");
      return;
    }
    if (idx > UINT8_MAX) {
      LOGE("invalid index");
      return;
    }
    log_status(g_leds.setPreset(static_cast<uint8_t>(idx), preset));
    return;
  }

  if (strcmp(argv[0], "default") == 0 && argc >= 3) {
    uint32_t idx = 0;
    StatusLed::StatusPreset preset;
    if (!cli::parseU32(argv[1], &idx) || !cli::parsePreset(argv[2], &preset)) {
      LOGE("invalid preset");
      return;
    }
    if (idx > UINT8_MAX) {
      LOGE("invalid index");
      return;
    }
    log_status(g_leds.setDefaultPreset(static_cast<uint8_t>(idx), preset));
    return;
  }

  if (strcmp(argv[0], "temp") == 0 && argc >= 4) {
    uint32_t idx = 0;
    uint32_t duration = 0;
    StatusLed::StatusPreset preset;
    if (!cli::parseU32(argv[1], &idx) || !cli::parsePreset(argv[2], &preset) || !cli::parseU32(argv[3], &duration)) {
      LOGE("invalid temp args");
      return;
    }
    if (idx > UINT8_MAX) {
      LOGE("invalid index");
      return;
    }
    log_status(g_leds.setTemporaryPreset(static_cast<uint8_t>(idx), preset, duration));
    return;
  }

  if (strcmp(argv[0], "bright") == 0 && argc >= 3) {
    uint32_t idx = 0;
    uint8_t level = 0;
    if (cli::parseU32(argv[1], &idx) && idx <= UINT8_MAX &&
        cli::parseU8(argv[2], &level, 255)) {
      log_status(g_leds.setBrightness(static_cast<uint8_t>(idx), level));
    } else {
      LOGE("invalid brightness args");
    }
    return;
  }

  if (strcmp(argv[0], "gbright") == 0 && argc >= 2) {
    uint8_t level = 0;
    if (cli::parseU8(argv[1], &level, 255)) {
      log_status(g_leds.setGlobalBrightness(level));
    } else {
      LOGE("invalid brightness");
    }
    return;
  }

  if (strcmp(argv[0], "clear") == 0) {
    if (log_status(g_leds.clear())) {
      LOGI("Cleared.");
    }
    return;
  }

  if (strcmp(argv[0], "cleartemp") == 0 && argc >= 2) {
    uint32_t idx = 0;
    if (cli::parseU32(argv[1], &idx) && idx <= UINT8_MAX) {
      log_status(g_leds.clearTemporary(static_cast<uint8_t>(idx)));
    } else {
      LOGE("invalid index");
    }
    return;
  }

  if (strcmp(argv[0], "allpreset") == 0 && argc >= 2) {
    StatusLed::StatusPreset preset;
    if (!cli::parsePreset(argv[1], &preset)) {
      LOGE("invalid preset");
      return;
    }
    log_status(g_leds.setAllPreset(preset));
    return;
  }

  if (strcmp(argv[0], "allmode") == 0 && argc >= 2) {
    StatusLed::Mode mode;
    if (!cli::parseMode(argv[1], &mode)) {
      LOGE("invalid mode");
      return;
    }
    log_status(g_leds.setAllMode(mode));
    return;
  }

  if (strcmp(argv[0], "allcolor") == 0 && argc >= 4) {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    if (cli::parseU8(argv[1], &r, 255) &&
        cli::parseU8(argv[2], &g, 255) &&
        cli::parseU8(argv[3], &b, 255)) {
      log_status(g_leds.setAllColor(StatusLed::RgbColor(r, g, b)));
    } else {
      LOGE("invalid color args");
    }
    return;
  }

  if (strcmp(argv[0], "refresh") == 0) {
    g_leds.forceRefresh();
    LOGI("Refresh queued.");
    return;
  }

  if (strcmp(argv[0], "stress") == 0 && argc >= 2) {
    if (strcmp(argv[1], "on") == 0) {
      if (!g_leds.isInitialized()) {
        LOGE("begin before enabling stress");
        return;
      }
      if (!g_stress.start(millis(), argc > 2 ? argv[2] : nullptr)) {
        LOGE("invalid stress period");
        return;
      }
      LOGI("Stress test enabled. period=%u ms", g_stress.periodMs);
      Serial.printf("  Stress: %sON%s\n", LOG_COLOR_GREEN, LOG_COLOR_RESET);
    } else if (strcmp(argv[1], "off") == 0) {
      g_stress.active = false;
      LOGI("Stress test disabled.");
      Serial.printf("  Stress: %sOFF%s\n", LOG_COLOR_YELLOW, LOG_COLOR_RESET);
    }
    return;
  }

  LOGE("Unknown command. Type 'help'.");
}

void setup() {
  log_begin(115200);
  print_help();
  begin_default();
  Serial.println(F("Ready. Type a command:"));
}

void loop() {
  const uint32_t now = millis();
  g_leds.tick(now);
  g_stress.tick(g_leds, now);

  char* line = read_line();
  if (line) {
    handle_command(line);
  }
}
