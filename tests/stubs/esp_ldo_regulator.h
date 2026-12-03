#pragma once
#include "esp_err.h"
using esp_ldo_channel_handle_t = void*;
struct esp_ldo_channel_config_t {
    int chan_id = 0;
    int voltage_mv = 0;
};
esp_err_t esp_ldo_acquire_channel(const esp_ldo_channel_config_t* config,
                                esp_ldo_channel_handle_t* handle);
