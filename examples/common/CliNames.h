/**
 * @file CliNames.h
 * @brief Mode and preset names shared by the Arduino and ESP-IDF examples.
 */

#pragma once

#include <string.h>

#include "StatusLed/StatusLed.h"

namespace cli {

struct ModeNameMap {
  const char* name;
  StatusLed::Mode mode;
};

struct PresetNameMap {
  const char* name;
  StatusLed::StatusPreset preset;
};

constexpr ModeNameMap kModes[] = {
  {"off", StatusLed::Mode::Off},
  {"solid", StatusLed::Mode::Solid},
  {"dim", StatusLed::Mode::Dim},
  {"blinkslow", StatusLed::Mode::BlinkSlow},
  {"blinkfast", StatusLed::Mode::BlinkFast},
  {"doubleblink", StatusLed::Mode::DoubleBlink},
  {"tripleblink", StatusLed::Mode::TripleBlink},
  {"beacon", StatusLed::Mode::Beacon},
  {"strobe", StatusLed::Mode::Strobe},
  {"fadein", StatusLed::Mode::FadeIn},
  {"fadeout", StatusLed::Mode::FadeOut},
  {"pulsesoft", StatusLed::Mode::PulseSoft},
  {"pulsesharp", StatusLed::Mode::PulseSharp},
  {"breathing", StatusLed::Mode::Breathing},
  {"heartbeat", StatusLed::Mode::Heartbeat},
  {"throb", StatusLed::Mode::Throb},
  {"flicker", StatusLed::Mode::FlickerCandle},
  {"glitch", StatusLed::Mode::Glitch},
  {"alternate", StatusLed::Mode::Alternate},
  {"sos", StatusLed::Mode::SOS},
};

constexpr PresetNameMap kPresets[] = {
  {"off", StatusLed::StatusPreset::Off},
  {"ready", StatusLed::StatusPreset::Ready},
  {"busy", StatusLed::StatusPreset::Busy},
  {"warning", StatusLed::StatusPreset::Warning},
  {"error", StatusLed::StatusPreset::Error},
  {"critical", StatusLed::StatusPreset::Critical},
  {"updating", StatusLed::StatusPreset::Updating},
  {"info", StatusLed::StatusPreset::Info},
  {"maintenance", StatusLed::StatusPreset::Maintenance},
  {"police", StatusLed::StatusPreset::AlarmPolice},
  {"hazard", StatusLed::StatusPreset::HazardAmber},
  {"success", StatusLed::StatusPreset::Success},
  {"connecting", StatusLed::StatusPreset::Connecting},
  {"lowbat", StatusLed::StatusPreset::LowBattery},
};

inline const char* modeName(StatusLed::Mode mode) {
  for (const auto& item : kModes) {
    if (item.mode == mode) {
      return item.name;
    }
  }
  return "unknown";
}

inline const char* presetName(StatusLed::StatusPreset preset) {
  for (const auto& item : kPresets) {
    if (item.preset == preset) {
      return item.name;
    }
  }
  return "unknown";
}

inline bool parseMode(const char* value, StatusLed::Mode* out) {
  if (value == nullptr || out == nullptr) {
    return false;
  }
  for (const auto& item : kModes) {
    if (strcmp(value, item.name) == 0) {
      *out = item.mode;
      return true;
    }
  }
  return false;
}

inline bool parsePreset(const char* value, StatusLed::StatusPreset* out) {
  if (value == nullptr || out == nullptr) {
    return false;
  }
  for (const auto& item : kPresets) {
    if (strcmp(value, item.name) == 0) {
      *out = item.preset;
      return true;
    }
  }
  return false;
}

}  // namespace cli
