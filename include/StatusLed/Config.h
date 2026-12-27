/**
 * @file Config.h
 * @brief Configuration structure for StatusLed.
 *
 * All hardware-specific parameters (pins, interfaces) are injected via this
 * struct. The library never hardcodes pin values.
 */

#pragma once

#include <stdint.h>

namespace StatusLed {

/// @brief LED color byte order on the wire.
/// @note Covers 24-bit WS2812/WS2812B-class parts only. RGBW parts such as
///       SK6812RGBW are not supported: a white channel needs a fourth byte
///       through the whole frame buffer. Uncommon BRG-ordered strips are not
///       supported either.
enum class ColorOrder : uint8_t {
  GRB = 0,  ///< Green, Red, Blue (WS2812, WS2812B, WS2812C, SK6812)
  RGB = 1   ///< Red, Green, Blue
};

/**
 * @brief Configuration for StatusLed initialization.
 *
 * Set dataPin and ledCount before calling StatusLed::begin(). The defaults
 * for these two fields are intentionally invalid.
 */
struct Config {
  /// @brief GPIO pin for WS2812 data output.
  /// @note The engine accepts 0..255. Hardware backends require an output-capable
  ///       pin on the target chip. The default -1 means unconfigured.
  /// @note Dedicate this output to the instance until end() releases it.
  int dataPin = -1;

  /// @brief Number of LEDs on the bus.
  /// @note Valid range: 1..StatusLed::kMaxLedCount (default 10). Validated in begin().
  uint8_t ledCount = 0;

  /// @brief Color order of LEDs on the bus.
  ColorOrder colorOrder = ColorOrder::GRB;

  /// @brief RMT channel (ESP32-S2/S3: 0..3).
  /// @note Used by legacy IDF/NeoPixelBus backends. The IDF5 backend allocates
  ///       a channel dynamically and otherwise ignores this field.
  /// @note The common begin() validation requires 0..3 for every backend.
  /// @note Serialize legacy RMT setup, queries, submissions and teardown on the
  ///       core that installed the first RMT driver. Reserve the channel and
  ///       its memory blocks until end(). On S3, pause other transfers during
  ///       setup and use the shared APB clock across all legacy RMT channels.
  uint8_t rmtChannel = 0;

  /// @brief Global brightness scale (0..255).
  /// @note Applied after per-LED brightness.
  uint8_t globalBrightness = 255;

  /// @brief Minimum step period for smooth animations in milliseconds.
  /// @note Valid range: 5..1000. Lower values increase CPU usage.
  uint16_t smoothStepMs = 20;

  /// @brief Reserve RMT memory for the whole frame, reset and stop marker.
  /// @note Opt-in for both RMT backends; ignored by NeoPixelBus and Null.
  ///       Avoids timing-critical refill interrupts during flash writes but
  ///       consumes adjacent RMT memory blocks. false retains one-block streaming.
  /// @note begin() returns INVALID_CONFIG if the frame cannot fit the chip's
  ///       RMT memory, or the legacy rmtChannel leaves too few blocks after it.
  bool rmtFullFrameBuffer = false;
};

}  // namespace StatusLed
