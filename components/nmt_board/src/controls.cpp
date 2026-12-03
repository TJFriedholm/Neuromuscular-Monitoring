#include "nmt_board/controls.hpp"

#include "driver/gpio.h"
#include "esp_ldo_regulator.h"
#include "shield/board.hpp"

namespace board_controls {
namespace {
constexpr auto kPulse = static_cast<gpio_num_t>(shield::kStimPulseGpio);
constexpr auto kEnable = static_cast<gpio_num_t>(shield::kStimOutputEnableGpio);
esp_ldo_channel_handle_t io_ldo = nullptr;

esp_err_t stop_initialization(esp_err_t error) {
    // Best effort on both lines even if a previous GPIO operation failed.
    // Preserve the original error; never continue to power or driver startup.
    gpio_set_level(kPulse, 0);
    gpio_set_level(kEnable, 0);
    return error;
}
}  // namespace

esp_err_t initialize_inactive() {
    esp_err_t error = gpio_set_level(kPulse, 0);
    if (error != ESP_OK) return stop_initialization(error);
    error = gpio_set_level(kEnable, 0);
    if (error != ESP_OK) return stop_initialization(error);

    gpio_config_t config{};
    config.pin_bit_mask = (1ULL << kPulse) | (1ULL << kEnable);
    config.mode = GPIO_MODE_OUTPUT;
    config.pull_down_en = GPIO_PULLDOWN_ENABLE;
    config.intr_type = GPIO_INTR_DISABLE;
    error = gpio_config(&config);
    if (error != ESP_OK) return stop_initialization(error);
    error = gpio_set_level(kPulse, 0);
    if (error != ESP_OK) return stop_initialization(error);
    error = gpio_set_level(kEnable, 0);
    if (error != ESP_OK) return stop_initialization(error);

    if (io_ldo == nullptr) {
        esp_ldo_channel_config_t supply{};
        supply.chan_id = shield::kStimIoLdoChannel;
        supply.voltage_mv = shield::kStimIoLdoMv;
        esp_ldo_channel_handle_t acquired = nullptr;
        error = esp_ldo_acquire_channel(&supply, &acquired);
        if (error != ESP_OK) return stop_initialization(error);
        if (acquired == nullptr) return stop_initialization(ESP_ERR_INVALID_STATE);
        io_ldo = acquired;
    }
    return ESP_OK;
}
}  // namespace board_controls
