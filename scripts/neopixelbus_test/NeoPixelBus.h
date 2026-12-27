#pragma once

#include "driver/rmt.h"

// Only the feature and speed traits used by the backend. Firmware builds
// compile and link the actual pinned translator.
#define NEOPIXELBUS_RMT_INT_FLAGS 0x0e

struct RgbColor {
  uint8_t R, G, B;
  RgbColor(uint8_t r, uint8_t g, uint8_t b) : R(r), G(g), B(b) {}
};

struct NeoGrbFeature {
  static void applyPixelColor(uint8_t* pixels, uint16_t index, const RgbColor& color) {
    pixels[3 * index] = color.G;
    pixels[3 * index + 1] = color.R;
    pixels[3 * index + 2] = color.B;
  }
};

struct NeoEsp32RmtSpeedWs2812x {
  static constexpr uint8_t RmtClockDivider = 2;
  static void Translate(const void*, rmt_item32_t*, size_t, size_t, size_t*, size_t*) {}
};
