// Verification Plan Rev 3, Test 19: stimulus current command range.
//
// Acceptance (Table 2): accept 0, 0.1, 20, 29.9 and 30 mA; reject -1, 30.1 and
// 100 mA with the output unchanged. Pass: 8/8.
//
// Three layers are checked, because a command reaches the hardware through all
// of them:
//   1. hal::current_in_range, the shared check every IStimulator applies;
//   2. an IStimulator (the mock, which uses the same check as ShieldStimulator,
//      whose GPIO and I2C code cannot run on the host): a rejected command
//      leaves the amplitude, the output state and the pulse record unchanged;
//   3. shield::AmplitudeTable, the mA -> pot conversion: a rejected current
//      leaves the caller's pot code untouched. The table here is test data
//      spanning 0-30 mA, not a calibration.

#include <cmath>
#include <cstdio>
#include <limits>

#include "hal/stimulator.hpp"
#include "hal_mock/mock_stimulator.hpp"
#include "shield/amplitude_table.hpp"
#include "unity.h"

void setUp() {}
void tearDown() {}

namespace {

const float kAccepted[] = {0.0f, 0.1f, 20.0f, 29.9f, 30.0f};
const float kRejected[] = {-1.0f, 30.1f, 100.0f};

constexpr float kPreviousMa = 10.0f;  // set before each rejected command

}  // namespace

// ---- 1. The shared range check ---------------------------------------------

void test_v19_range_check_accepts_in_range_values(void) {
    for (float ma : kAccepted) {
        TEST_ASSERT_TRUE_MESSAGE(hal::current_in_range(ma), "in-range value rejected");
    }
}

void test_v19_range_check_rejects_out_of_range_values(void) {
    for (float ma : kRejected) {
        TEST_ASSERT_FALSE_MESSAGE(hal::current_in_range(ma), "out-of-range value accepted");
    }
    // Beyond the plan's 8: a NaN command (e.g. from a failed parse) is refused.
    TEST_ASSERT_FALSE(hal::current_in_range(std::numeric_limits<float>::quiet_NaN()));
}

void test_v19_limits_are_the_board_limits(void) {
    // 0-30 mA is shield V1.0's range (ADR-0010), not the spec's 60 mA.
    TEST_ASSERT_EQUAL_FLOAT(0.0f, hal::kCurrentMinMa);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, hal::kCurrentMaxMa);
}

// ---- 2. Through an IStimulator: output unchanged on rejection --------------

void test_v19_stimulator_accepts_and_applies_in_range_commands(void) {
    for (float ma : kAccepted) {
        hal_mock::MockStimulator stim;
        TEST_ASSERT_TRUE(stim.set_amplitude_ma(ma));
        TEST_ASSERT_EQUAL_FLOAT(ma, stim.amplitude_ma());
    }
}

void test_v19_stimulator_rejects_with_output_unchanged(void) {
    for (float ma : kRejected) {
        hal_mock::MockStimulator stim;
        TEST_ASSERT_TRUE(stim.set_amplitude_ma(kPreviousMa));
        TEST_ASSERT_TRUE(stim.enable_output(true));
        TEST_ASSERT_TRUE(stim.fire_pulse(250));

        TEST_ASSERT_FALSE(stim.set_amplitude_ma(ma));

        TEST_ASSERT_EQUAL_FLOAT(kPreviousMa, stim.amplitude_ma());
        TEST_ASSERT_TRUE(stim.output_enabled());
        TEST_ASSERT_FALSE(stim.faulted());
        TEST_ASSERT_EQUAL_UINT(1, stim.pulses().size());

        // The next pulse still uses the previous amplitude.
        TEST_ASSERT_TRUE(stim.fire_pulse(250));
        TEST_ASSERT_EQUAL_FLOAT(kPreviousMa, stim.pulses().back().amplitude_ma);
    }
}

// ---- 3. Through the mA -> pot conversion -----------------------------------

void test_v19_amplitude_table_follows_the_same_range(void) {
    // Test data: a straight line, 0 mA at code 0 to 30 mA at code 128.
    const shield::AmplitudeTable table({{0.0f, 0}, {30.0f, 128}});
    TEST_ASSERT_TRUE(table.valid());

    for (float ma : kAccepted) {
        std::uint8_t code = 0xEE;
        TEST_ASSERT_TRUE(table.code_for_ma(ma, &code));
        TEST_ASSERT_NOT_EQUAL(0xEE, code);
    }
    for (float ma : kRejected) {
        std::uint8_t code = 0xEE;
        TEST_ASSERT_FALSE(table.code_for_ma(ma, &code));
        TEST_ASSERT_EQUAL_UINT8(0xEE, code);  // caller's value untouched
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_v19_range_check_accepts_in_range_values);
    RUN_TEST(test_v19_range_check_rejects_out_of_range_values);
    RUN_TEST(test_v19_limits_are_the_board_limits);
    RUN_TEST(test_v19_stimulator_accepts_and_applies_in_range_commands);
    RUN_TEST(test_v19_stimulator_rejects_with_output_unchanged);
    RUN_TEST(test_v19_amplitude_table_follows_the_same_range);
    std::printf("Test 19: %zu accepted and %zu rejected values checked at 3 layers\n",
                sizeof kAccepted / sizeof kAccepted[0], sizeof kRejected / sizeof kRejected[0]);
    return UNITY_END();
}
