/**
 * @file BoardPins.h
 * @brief Example wiring for ESP32-S2 and ESP32-S3.
 * @note Check the board revision before using an onboard LED. Override these
 *       defaults with STATUSLED_EXAMPLE_DATA_PIN and STATUSLED_EXAMPLE_LED_COUNT.
 */

#pragma once

#include <stdint.h>

namespace pins {

/// @brief Example strip data pin (GPIO21 by default).
#ifdef STATUSLED_EXAMPLE_DATA_PIN
static constexpr int LED_DATA = STATUSLED_EXAMPLE_DATA_PIN;
#else
static constexpr int LED_DATA = 21;
#endif

/// @brief Default LED count for examples.
#ifdef STATUSLED_EXAMPLE_LED_COUNT
static_assert(STATUSLED_EXAMPLE_LED_COUNT >= 1 && STATUSLED_EXAMPLE_LED_COUNT <= 255,
              "STATUSLED_EXAMPLE_LED_COUNT must be in 1..255");
static constexpr uint8_t LED_COUNT = STATUSLED_EXAMPLE_LED_COUNT;
#else
static constexpr uint8_t LED_COUNT = 2;
#endif

}  // namespace pins
