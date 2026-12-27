#pragma once

#include <stddef.h>
#include "driver/gpio.h"
#include "soc/soc_caps.h"

#define pdMS_TO_TICKS(ms) (ms)
typedef uint32_t TickType_t;
typedef enum { RMT_CHANNEL_0, RMT_CHANNEL_1, RMT_CHANNEL_2, RMT_CHANNEL_3, RMT_CHANNEL_4,
               RMT_CHANNEL_MAX = SOC_RMT_CHANNELS_PER_GROUP } rmt_channel_t;
typedef enum { RMT_BASECLK_APB = 1, RMT_BASECLK_XTAL = 3 } rmt_source_clk_t;
enum { RMT_CHANNEL_UNINIT, RMT_CHANNEL_IDLE, RMT_CHANNEL_BUSY };
enum { RMT_MODE_TX = 0, RMT_IDLE_LEVEL_LOW = 0, RMT_CARRIER_LEVEL_LOW = 0 };
struct rmt_channel_status_result_t {
  int status[RMT_CHANNEL_MAX];
};
struct rmt_config_t {
  int rmt_mode;
  rmt_channel_t channel;
  gpio_num_t gpio_num;
  uint8_t mem_block_num;
  uint8_t clk_div;
  uint32_t flags;
  struct {
    bool loop_en;
    bool idle_output_en;
    int idle_level;
    bool carrier_en;
    int carrier_level;
  } tx_config;
};
struct rmt_item32_t;
typedef void (*sample_to_rmt_t)(const void*, rmt_item32_t*, size_t, size_t, size_t*, size_t*);

extern "C" {
esp_err_t rmt_get_channel_status(rmt_channel_status_result_t* channels);
esp_err_t rmt_get_mem_block_num(rmt_channel_t channel, uint8_t* blocks);
esp_err_t rmt_get_source_clk(rmt_channel_t channel, rmt_source_clk_t* source);
esp_err_t rmt_config(const rmt_config_t* config);
esp_err_t rmt_driver_install(rmt_channel_t channel, size_t rxBytes, int flags);
esp_err_t rmt_translator_init(rmt_channel_t channel, sample_to_rmt_t translator);
esp_err_t rmt_wait_tx_done(rmt_channel_t channel, TickType_t timeout);
esp_err_t rmt_write_sample(rmt_channel_t channel, const uint8_t* bytes, size_t length, bool wait);
esp_err_t rmt_tx_stop(rmt_channel_t channel);
esp_err_t rmt_driver_uninstall(rmt_channel_t channel);
}
