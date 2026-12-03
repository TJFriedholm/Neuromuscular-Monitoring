#include "unity.h"
#include "nmt_bench_diag/digipot_zero.hpp"

namespace diag = nmt_bench_diag;
namespace {
struct Device {
    unsigned writes = 0;
    unsigned reads = 0;
    bool fail_zero = false;
    bool fail_read = false;
    bool fail_shutdown = false;
    bool ignore_zero = false;
    std::uint8_t code = 0x80;  // Documented power-on midscale.
};
bool write(void* opaque, std::uint8_t instruction, std::uint8_t data) {
    auto& d = *static_cast<Device*>(opaque);
    TEST_ASSERT_LESS_THAN_UINT(2, d.writes);
    TEST_ASSERT_EQUAL_HEX8(d.writes == 0 ? 0x00 : 0x20, instruction);
    TEST_ASSERT_EQUAL_HEX8(0x00, data);  // Never program a nonzero setting.
    ++d.writes;
    if (!d.ignore_zero) d.code = data;
    return !(instruction == 0 ? d.fail_zero : d.fail_shutdown);
}
bool read(void* opaque, std::uint8_t& value) {
    auto& d = *static_cast<Device*>(opaque);
    TEST_ASSERT_EQUAL_UINT(1, d.writes);  // Read before final SD; never after.
    TEST_ASSERT_EQUAL_UINT(0, d.reads++);
    value = d.code;
    return !d.fail_read;
}
void programs_zero_reads_it_then_sends_shutdown_last() {
    Device d;
    const auto report = diag::digipot_zero_check(write, read, &d);
    TEST_ASSERT_TRUE(report.passed());
    TEST_ASSERT_TRUE(report.zero_observed());
    TEST_ASSERT_TRUE(report.shutdown_instruction_ack);
    TEST_ASSERT_EQUAL_UINT(2, d.writes);
    TEST_ASSERT_EQUAL_UINT(1, d.reads);
    TEST_ASSERT_EQUAL_HEX8(0, d.code);
}
void ambiguous_first_write_error_still_attempts_final_zero_and_shutdown() {
    Device d;
    d.fail_zero = true;
    const auto report = diag::digipot_zero_check(write, read, &d);
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_FALSE(report.zero_observed());
    TEST_ASSERT_TRUE(report.shutdown_instruction_ack);
    TEST_ASSERT_EQUAL_UINT(0, d.reads);
    TEST_ASSERT_EQUAL_UINT(2, d.writes);
}
void failed_read_cannot_validate_a_dirty_zero_receive_byte() {
    Device d;
    d.fail_read = true;
    const auto report = diag::digipot_zero_check(write, read, &d);
    TEST_ASSERT_EQUAL_HEX8(0, report.value);
    TEST_ASSERT_FALSE(report.zero_observed());
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_TRUE(report.shutdown_instruction_ack);
    TEST_ASSERT_EQUAL_UINT(2, d.writes);
}
void mismatched_read_fails_and_never_restores_midscale() {
    Device d;
    d.ignore_zero = true;
    const auto report = diag::digipot_zero_check(write, read, &d);
    TEST_ASSERT_EQUAL_HEX8(0x80, report.value);
    TEST_ASSERT_FALSE(report.zero_observed());
    TEST_ASSERT_FALSE(report.passed());
    TEST_ASSERT_EQUAL_UINT(2, d.writes);
}
void failed_shutdown_instruction_is_not_a_pass_despite_zero_readback() {
    Device d;
    d.fail_shutdown = true;
    const auto report = diag::digipot_zero_check(write, read, &d);
    TEST_ASSERT_TRUE(report.zero_observed());
    TEST_ASSERT_FALSE(report.shutdown_instruction_ack);
    TEST_ASSERT_FALSE(report.passed());
}
void missing_callbacks_do_not_report_a_check_or_issue_commands() {
    Device d;
    TEST_ASSERT_FALSE(diag::digipot_zero_check(nullptr, read, &d).attempted);
    TEST_ASSERT_FALSE(diag::digipot_zero_check(write, nullptr, &d).attempted);
    TEST_ASSERT_EQUAL_UINT(0, d.writes);
    TEST_ASSERT_EQUAL_UINT(0, d.reads);
}
}  // namespace

extern "C" void setUp() {}
extern "C" void tearDown() {}
int main() {
    UNITY_BEGIN();
    RUN_TEST(programs_zero_reads_it_then_sends_shutdown_last);
    RUN_TEST(ambiguous_first_write_error_still_attempts_final_zero_and_shutdown);
    RUN_TEST(failed_read_cannot_validate_a_dirty_zero_receive_byte);
    RUN_TEST(mismatched_read_fails_and_never_restores_midscale);
    RUN_TEST(failed_shutdown_instruction_is_not_a_pass_despite_zero_readback);
    RUN_TEST(missing_callbacks_do_not_report_a_check_or_issue_commands);
    return UNITY_END();
}
