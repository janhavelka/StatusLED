#pragma once

#include <stdint.h>

extern "C" void esp_rom_gpio_connect_out_signal(uint32_t pin, uint32_t signal, bool invert,
                                                 bool invertEnable);
