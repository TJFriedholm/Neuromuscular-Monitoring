#include "unity.h"
#include "nmt_bench_diag/adc_registers.hpp"

namespace diag = nmt_bench_diag;
namespace {
struct Device {
    unsigned calls = 0;
    int fail_at = -1;
};

bool read(void* opaque, std::uint8_t command, std::uint8_t& value) {
    auto& device = *static_cast<Device*>(opaque);
    // Exact TI Rev. B RREG commands for R0..R3, not WREG/START/RESET.
    const std::uint8_t allowed[] = {0x20, 0x24, 0x28, 0x2C};
    TEST_ASSERT_LESS_THAN_UINT(4, device.calls);
    TEST_ASSERT_EQUAL_HEX8(allowed[device.calls], command);
    const unsigned call = device.calls++;
    value = static_cast<std::uint8_t>(0xA0 + call);
    return static_cast<int>(call) != device.fail_at;
}

diag::ScanReport pcb_scan() {
    diag::ScanReport report;
    report.complete = true;
    report.acknowledged = 2;
    report.addresses[0x40] = diag::AddressState::Ack;
    report.addresses[0x2C] = diag::AddressState::Ack;
    return report;
}

void reads_each_configuration_register_with_only_its_rreg_command() {
    Device device;
    const auto report = diag::read_adc_registers(read, &device);
    TEST_ASSERT_TRUE(report.complete);
    TEST_ASSERT_EQUAL_UINT(4, report.read_count);
    TEST_ASSERT_EQUAL_UINT(4, device.calls);
    for (unsigned reg = 0; reg < 4; ++reg)
        TEST_ASSERT_EQUAL_HEX8(0xA0 + reg, report.values[reg]);
}

void any_transfer_failure_aborts_and_preserves_only_valid_earlier_bytes() {
    for (int failure = 0; failure < 4; ++failure) {
        Device device;
        device.fail_at = failure;
        const auto report = diag::read_adc_registers(read, &device);
        TEST_ASSERT_FALSE(report.complete);
        TEST_ASSERT_EQUAL_UINT(failure, report.read_count);
        TEST_ASSERT_EQUAL_UINT(failure + 1, device.calls);
        for (int reg = 0; reg < failure; ++reg)
            TEST_ASSERT_EQUAL_HEX8(0xA0 + reg, report.values[reg]);
        // A callback can dirty the output byte before reporting failure.
        // That byte must not become a reported successful register value.
        TEST_ASSERT_EQUAL_HEX8(0, report.values[failure]);
    }
}

void missing_read_callback_cannot_report_completed_reads() {
    const auto report = diag::read_adc_registers(nullptr, nullptr);
    TEST_ASSERT_FALSE(report.complete);
    TEST_ASSERT_EQUAL_UINT(0, report.read_count);
}

void incomplete_census_never_permits_register_commands() {
    auto scan = pcb_scan();
    TEST_ASSERT_TRUE(diag::permits_adc_register_check(scan));
    scan.complete = false;
    TEST_ASSERT_FALSE(diag::permits_adc_register_check(scan));
}

void additional_responder_prevents_register_commands() {
    auto scan = pcb_scan();
    scan.addresses[0x18] = diag::AddressState::Ack;
    scan.acknowledged = 3;
    TEST_ASSERT_FALSE(diag::permits_adc_register_check(scan));
}

void both_expected_addresses_are_required_not_just_any_two_responses() {
    for (unsigned missing : {0x2CU, 0x40U}) {
        auto scan = pcb_scan();
        scan.addresses[missing] = diag::AddressState::Nack;
        scan.addresses[0x18] = diag::AddressState::Ack;
        TEST_ASSERT_FALSE(diag::permits_adc_register_check(scan));
    }
}
}  // namespace

extern "C" void setUp() {}
extern "C" void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(reads_each_configuration_register_with_only_its_rreg_command);
    RUN_TEST(any_transfer_failure_aborts_and_preserves_only_valid_earlier_bytes);
    RUN_TEST(missing_read_callback_cannot_report_completed_reads);
    RUN_TEST(incomplete_census_never_permits_register_commands);
    RUN_TEST(additional_responder_prevents_register_commands);
    RUN_TEST(both_expected_addresses_are_required_not_just_any_two_responses);
    return UNITY_END();
}
