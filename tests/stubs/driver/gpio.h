#pragma once
#include <cstdint>
#include "esp_err.h"
using gpio_num_t = int;
inline constexpr int GPIO_MODE_OUTPUT = 2;
inline constexpr int GPIO_PULLDOWN_ENABLE = 1;
inline constexpr int GPIO_INTR_DISABLE = 0;
struct gpio_config_t {
    std::uint64_t pin_bit_mask = 0;
    int mode = 0;
    int pull_up_en = 0;
    int pull_down_en = 0;
    int intr_type = 0;
};
esp_err_t gpio_set_level(gpio_num_t pin, unsigned level);
esp_err_t gpio_config(const gpio_config_t* config);
