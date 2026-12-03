#include "unity.h"
#include "nmt_bench_diag/adc_write_restore.hpp"

namespace diag = nmt_bench_diag;
namespace {
struct Device {
    unsigned writes = 0;
    unsigned reads = 0;
    int fail_write = -1;
    int fail_read = -1;
    bool wrong_pattern = false;
    bool wrong_restoration = false;
};
diag::AdcRegisterReport baseline() {
    diag::AdcRegisterReport result;
    result.complete = true;
    result.read_count = 4;
    return result;
}
bool write(void* opaque, std::uint8_t value) {
    auto& device = *static_cast<Device*>(opaque);
    TEST_ASSERT_LESS_THAN_UINT(2, device.writes);
    TEST_ASSERT_EQUAL_HEX8(device.writes == 0 ? 0x01 : 0x00, value);
    return static_cast<int>(device.writes++) != device.fail_write;
}
bool read(void* opaque, std::uint8_t command, std::uint8_t& value) {
    auto& device = *static_cast<Device*>(opaque);
    TEST_ASSERT_EQUAL_HEX8(0x20, command);
    // Restore must be attempted even after an ambiguous failed test write.
    const bool restoring = device.writes == 2;
    if (restoring) value = device.wrong_restoration ? 0x01 : 0x00;
    else value = device.wrong_pattern ? 0x00 : 0x01;
    return static_cast<int>(device.reads++) != device.fail_read;
}
void verifies_pattern_then_restoration() {
    Device device;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_TRUE(report.passed());
    TEST_ASSERT_TRUE(report.restoration_observed());
    TEST_ASSERT_EQUAL_UINT(2, device.writes);
    TEST_ASSERT_EQUAL_UINT(2, device.reads);
}
void nonzero_or_incomplete_baseline_makes_no_changes() {
    for (unsigned reg = 0; reg < 4; ++reg) {
        Device device;
        auto before = baseline();
        before.values[reg] = 1;
        const auto report = diag::adc_write_restore(before, read, write, &device);
        TEST_ASSERT_FALSE(report.attempted);
        TEST_ASSERT_EQUAL_UINT(0, device.writes);
    }
    auto before = baseline();
    before.complete = false;
    TEST_ASSERT_FALSE(diag::adc_write_baseline_ok(before));
    before.complete = true;
    before.read_count = 3;
    TEST_ASSERT_FALSE(diag::adc_write_baseline_ok(before));
}
void missing_callbacks_make_no_changes() {
    Device device;
    TEST_ASSERT_FALSE(diag::adc_write_restore(baseline(), nullptr, write, &device).attempted);
    TEST_ASSERT_FALSE(diag::adc_write_restore(baseline(), read, nullptr, &device).attempted);
    TEST_ASSERT_EQUAL_UINT(0, device.writes);
}
void failed_test_write_still_attempts_and_reads_restoration() {
    Device device;
    device.fail_write = 0;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_FALSE(report.test_read_ok);
    TEST_ASSERT_TRUE(report.restoration_observed());
    TEST_ASSERT_EQUAL_UINT(2, device.writes);
    TEST_ASSERT_EQUAL_UINT(1, device.reads);
}
void failed_pattern_read_still_restores() {
    Device device;
    device.fail_read = 0;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_TRUE(report.restoration_observed());
    TEST_ASSERT_EQUAL_UINT(2, device.writes);
}
void incorrect_pattern_fails_even_when_restoration_succeeds() {
    Device device;
    device.wrong_pattern = true;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_TRUE(report.restoration_observed());
}
void failed_restore_write_is_never_a_pass_even_if_zero_is_observed() {
    Device device;
    device.fail_write = 1;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_TRUE(report.restoration_observed());
    TEST_ASSERT_EQUAL_UINT(2, device.reads);
}
void failed_restore_read_does_not_turn_a_default_zero_into_success() {
    Device device;
    device.fail_read = 1;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_FALSE(report.restoration_observed());
}
void incorrect_restore_value_is_reported_unconfirmed() {
    Device device;
    device.wrong_restoration = true;
    const auto report = diag::adc_write_restore(baseline(), read, write, &device);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_FALSE(report.restoration_observed());
}
}  // namespace

extern "C" void setUp() {}
extern "C" void tearDown() {}
int main() {
    UNITY_BEGIN();
    RUN_TEST(verifies_pattern_then_restoration);
    RUN_TEST(nonzero_or_incomplete_baseline_makes_no_changes);
    RUN_TEST(missing_callbacks_make_no_changes);
    RUN_TEST(failed_test_write_still_attempts_and_reads_restoration);
    RUN_TEST(failed_pattern_read_still_restores);
    RUN_TEST(incorrect_pattern_fails_even_when_restoration_succeeds);
    RUN_TEST(failed_restore_write_is_never_a_pass_even_if_zero_is_observed);
    RUN_TEST(failed_restore_read_does_not_turn_a_default_zero_into_success);
    RUN_TEST(incorrect_restore_value_is_reported_unconfirmed);
    return UNITY_END();
}
