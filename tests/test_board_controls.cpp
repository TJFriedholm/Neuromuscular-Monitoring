#include <vector>

#include "unity.h"
#include "driver/gpio.h"
#include "esp_ldo_regulator.h"
#include "nmt_board/controls.hpp"

namespace {
enum class Kind { Level, Configure, Acquire };
struct Event { Kind kind; int pin; unsigned value; };
std::vector<Event> events;
int failure_at = 0;
bool null_ldo_handle = false;
gpio_config_t gpio_settings{};
esp_ldo_channel_config_t ldo_settings{};

esp_err_t result_for_call() {
    return static_cast<int>(events.size()) == failure_at ? ESP_FAIL : ESP_OK;
}
void reset_fake(int fail = 0) {
    events.clear();
    failure_at = fail;
    null_ldo_handle = false;
}
void assert_only_low_levels() {
    for (const auto& event : events) {
        if (event.kind == Kind::Level) {
            TEST_ASSERT_TRUE(event.pin == 46 || event.pin == 47);
            TEST_ASSERT_EQUAL_UINT(0, event.value);
        }
    }
}
void test_each_gpio_failure_aborts_before_powering_the_bank() {
    for (int step = 1; step <= 5; ++step) {
        reset_fake(step);
        TEST_ASSERT_EQUAL_INT(ESP_FAIL, board_controls::initialize_inactive());
        for (const auto& event : events) TEST_ASSERT_TRUE(event.kind != Kind::Acquire);
        assert_only_low_levels();
        TEST_ASSERT_EQUAL_INT(46, events[events.size() - 2].pin);
        TEST_ASSERT_EQUAL_INT(47, events.back().pin);
    }
}
void test_ldo_failure_is_reported_and_both_lines_are_left_low() {
    reset_fake(6);
    TEST_ASSERT_EQUAL_INT(ESP_FAIL, board_controls::initialize_inactive());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Acquire), static_cast<int>(events[5].kind));
    TEST_ASSERT_EQUAL_INT(46, events[6].pin);
    TEST_ASSERT_EQUAL_INT(47, events[7].pin);
    assert_only_low_levels();
}
void test_success_preloads_both_lines_before_direction_and_power() {
    reset_fake();
    TEST_ASSERT_EQUAL_INT(ESP_OK, board_controls::initialize_inactive());
    TEST_ASSERT_EQUAL_UINT(6, events.size());
    TEST_ASSERT_EQUAL_INT(46, events[0].pin);
    TEST_ASSERT_EQUAL_INT(47, events[1].pin);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Configure), static_cast<int>(events[2].kind));
    TEST_ASSERT_EQUAL_INT(46, events[3].pin);
    TEST_ASSERT_EQUAL_INT(47, events[4].pin);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Acquire), static_cast<int>(events[5].kind));
    TEST_ASSERT_EQUAL_UINT64((1ULL << 46) | (1ULL << 47), gpio_settings.pin_bit_mask);
    TEST_ASSERT_EQUAL_INT(GPIO_MODE_OUTPUT, gpio_settings.mode);
    TEST_ASSERT_EQUAL_INT(GPIO_PULLDOWN_ENABLE, gpio_settings.pull_down_en);
    TEST_ASSERT_EQUAL_INT(0, gpio_settings.pull_up_en);
    TEST_ASSERT_EQUAL_INT(GPIO_INTR_DISABLE, gpio_settings.intr_type);
    TEST_ASSERT_EQUAL_INT(4, ldo_settings.chan_id);
    TEST_ASSERT_EQUAL_INT(3300, ldo_settings.voltage_mv);
    assert_only_low_levels();
}
void test_success_without_an_ldo_handle_is_refused() {
    reset_fake();
    null_ldo_handle = true;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, board_controls::initialize_inactive());
    TEST_ASSERT_EQUAL_UINT(8, events.size());
    assert_only_low_levels();
}
void test_repeated_initialization_retains_the_ldo_handle() {
    reset_fake();
    TEST_ASSERT_EQUAL_INT(ESP_OK, board_controls::initialize_inactive());
    TEST_ASSERT_EQUAL_UINT(5, events.size());
    for (const auto& event : events) TEST_ASSERT_TRUE(event.kind != Kind::Acquire);
    assert_only_low_levels();
}
}  // namespace

esp_err_t gpio_set_level(gpio_num_t pin, unsigned level) {
    events.push_back({Kind::Level, pin, level});
    return result_for_call();
}
esp_err_t gpio_config(const gpio_config_t* config) {
    gpio_settings = *config;
    events.push_back({Kind::Configure, 0, 0});
    return result_for_call();
}
esp_err_t esp_ldo_acquire_channel(const esp_ldo_channel_config_t* config,
                                esp_ldo_channel_handle_t* handle) {
    ldo_settings = *config;
    events.push_back({Kind::Acquire, 0, 0});
    const esp_err_t result = result_for_call();
    // A failed SDK call may dirty an output argument. It must not be retained.
    *handle = null_ldo_handle ? nullptr : &ldo_settings;
    return result;
}
extern "C" void setUp() {}
extern "C" void tearDown() {}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_each_gpio_failure_aborts_before_powering_the_bank);
    RUN_TEST(test_ldo_failure_is_reported_and_both_lines_are_left_low);
    RUN_TEST(test_success_without_an_ldo_handle_is_refused);
    RUN_TEST(test_success_preloads_both_lines_before_direction_and_power);
    RUN_TEST(test_repeated_initialization_retains_the_ldo_handle);
    return UNITY_END();
}
