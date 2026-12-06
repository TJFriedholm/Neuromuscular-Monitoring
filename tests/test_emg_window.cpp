// Test 20 window bookkeeping (nmt_device/emg_window.hpp).

#include "nmt_device/emg_window.hpp"
#include "unity.h"

using device::EmgCounters;
using device::EmgWindow;
using device::EmgWindowRun;

void setUp() {}
void tearDown() {}

static EmgCounters at(std::uint64_t t_us, std::uint32_t fresh, std::uint32_t missed = 0,
                      std::uint32_t bus = 0, std::uint32_t clipped = 0) {
    EmgCounters c;
    c.t_us = t_us;
    c.fresh = fresh;
    c.missed = missed;
    c.bus_errors = bus;
    c.clipped = clipped;
    return c;
}

static void test_window_differences_and_rate() {
    const EmgWindow w = device::emg_window(at(1000000, 500, 2, 1, 3), at(11000000, 20020, 2, 1, 5));
    TEST_ASSERT_EQUAL_UINT32(19520, w.fresh);
    TEST_ASSERT_EQUAL_UINT32(0, w.missed);
    TEST_ASSERT_EQUAL_UINT32(0, w.bus_errors);
    TEST_ASSERT_EQUAL_UINT32(2, w.clipped);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1952.0f, static_cast<float>(w.firmware_sps));
    TEST_ASSERT_TRUE(w.no_drops);
}

static void test_a_missed_conversion_or_bus_error_is_a_drop() {
    TEST_ASSERT_FALSE(device::emg_window(at(0, 0), at(10000000, 19520, 1)).no_drops);
    TEST_ASSERT_FALSE(device::emg_window(at(0, 0), at(10000000, 19520, 0, 1)).no_drops);
}

static void test_no_fresh_samples_is_not_a_clean_window() {
    const EmgWindow w = device::emg_window(at(0, 7), at(10000000, 7));
    TEST_ASSERT_FALSE(w.no_drops);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, static_cast<float>(w.firmware_sps));
}

static void test_counter_wrap_gives_the_true_difference() {
    const EmgWindow w = device::emg_window(at(0, 0xFFFFFF00u), at(10000000, 0x00004B00u));
    TEST_ASSERT_EQUAL_UINT32(0x4C00u, w.fresh);
}

static void test_time_going_backwards_is_a_zero_length_window() {
    const EmgWindow w = device::emg_window(at(5000, 0), at(4000, 10));
    TEST_ASSERT_EQUAL_UINT64(5000, w.end_us);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, static_cast<float>(w.firmware_sps));
}

static void test_start_rejects_bad_arguments() {
    EmgWindowRun run;
    TEST_ASSERT_FALSE(run.start(at(0, 0), 0, 10000000));
    TEST_ASSERT_FALSE(run.start(at(0, 0), EmgWindowRun::kMaxWindows + 1, 10000000));
    TEST_ASSERT_FALSE(run.start(at(0, 0), 5, 0));
    TEST_ASSERT_FALSE(run.active());
}

static void test_run_closes_back_to_back_windows_then_ends() {
    EmgWindowRun run;
    TEST_ASSERT_TRUE(run.start(at(0, 0), 2, 10000000));
    EmgWindow w;
    std::uint32_t idx = 0;
    TEST_ASSERT_FALSE(run.poll(at(9999999, 19519), w, idx));
    // A frame late: the window closes at this snapshot, not at 10 s.
    TEST_ASSERT_TRUE(run.poll(at(10033000, 19584), w, idx));
    TEST_ASSERT_EQUAL_UINT32(1, idx);
    TEST_ASSERT_EQUAL_UINT64(10033000, w.end_us);
    TEST_ASSERT_EQUAL_UINT32(19584, w.fresh);
    TEST_ASSERT_TRUE(run.active());
    // Second window starts where the first ended; its nominal end stays at 20 s.
    TEST_ASSERT_FALSE(run.poll(at(19990000, 39000), w, idx));
    TEST_ASSERT_TRUE(run.poll(at(20000000, 39040, 1), w, idx));
    TEST_ASSERT_EQUAL_UINT32(2, idx);
    TEST_ASSERT_EQUAL_UINT64(10033000, w.start_us);
    TEST_ASSERT_EQUAL_UINT32(39040 - 19584, w.fresh);
    TEST_ASSERT_EQUAL_UINT32(1, w.missed);
    TEST_ASSERT_FALSE(run.active());
    TEST_ASSERT_EQUAL_UINT32(1, run.windows_without_drops());
    TEST_ASSERT_FALSE(run.poll(at(30000000, 60000), w, idx));
}

static void test_cancel_stops_the_run() {
    EmgWindowRun run;
    TEST_ASSERT_TRUE(run.start(at(0, 0), 5, 10000000));
    run.cancel();
    EmgWindow w;
    std::uint32_t idx = 0;
    TEST_ASSERT_FALSE(run.poll(at(10000000, 19520), w, idx));
    TEST_ASSERT_FALSE(run.active());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_window_differences_and_rate);
    RUN_TEST(test_a_missed_conversion_or_bus_error_is_a_drop);
    RUN_TEST(test_no_fresh_samples_is_not_a_clean_window);
    RUN_TEST(test_counter_wrap_gives_the_true_difference);
    RUN_TEST(test_time_going_backwards_is_a_zero_length_window);
    RUN_TEST(test_start_rejects_bad_arguments);
    RUN_TEST(test_run_closes_back_to_back_windows_then_ends);
    RUN_TEST(test_cancel_stops_the_run);
    return UNITY_END();
}
