/**
 * @file CliStress.h
 * @brief Mixed LED operations for the Arduino and ESP-IDF bench CLIs.
 */

#pragma once

#include "CliNames.h"
#include "CliParse.h"

namespace cli {

struct StressState {
  bool active = false;
  uint16_t periodMs = 50;
  uint32_t nextMs = 0;
  uint32_t step = 0;

  bool start(uint32_t now, const char* period) {
    // Omission keeps the previous period. Invalid input leaves the run untouched.
    if (period != nullptr && !parseU16(period, &periodMs, 1, UINT16_MAX)) {
      return false;
    }
    active = true;
    nextMs = now;
    step = 0;
    return true;
  }

  void tick(StatusLed::StatusLed& leds, uint32_t now) {
    if (!active || !leds.isInitialized() || static_cast<int32_t>(now - nextMs) < 0) {
      return;
    }
    nextMs = now + periodMs;
    const uint8_t index = static_cast<uint8_t>(step % leds.ledCount());
    const uint32_t cycle = step / 6;
    constexpr size_t presetCount = sizeof(kPresets) / sizeof(kPresets[0]);
    constexpr size_t modeCount = sizeof(kModes) / sizeof(kModes[0]);
    switch (step % 6) {
      case 0:
        leds.setPreset(index, kPresets[cycle % presetCount].preset);
        break;
      case 1:
        leds.setMode(index, kModes[cycle % modeCount].mode);
        break;
      case 2:
        leds.setColor(index, StatusLed::RgbColor(static_cast<uint8_t>(step * 37),
                                                 static_cast<uint8_t>(step * 53),
                                                 static_cast<uint8_t>(step * 91)));
        break;
      case 3:
        leds.setBrightness(index, static_cast<uint8_t>(step * 13));
        break;
      case 4:
        leds.setTemporaryPreset(index, StatusLed::StatusPreset::Error, 200);
        break;
      case 5:
        leds.setGlobalBrightness(static_cast<uint8_t>(step * 17));
        break;
    }
    ++step;
  }
};

}  // namespace cli
