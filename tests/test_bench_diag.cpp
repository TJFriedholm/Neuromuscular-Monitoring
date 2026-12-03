#include "unity.h"
#include "nmt_bench_diag/scan.hpp"

namespace diag = nmt_bench_diag;
namespace {
struct Bus {
    std::array<unsigned, 128> calls{};
    bool all_ack = false;
    int ack_address = -1;
    int error_address = -1;
};
diag::ProbeResult probe(void* context, std::uint8_t address) {
    auto& bus = *static_cast<Bus*>(context);
    ++bus.calls[address];
    if (address == bus.error_address) return diag::ProbeResult::TransportError;
    return bus.all_ack || address == bus.ack_address
        ? diag::ProbeResult::Ack : diag::ProbeResult::Nack;
}

void empty_bus_completes_without_false_ack() {
    Bus bus;
    const auto result = diag::scan(probe, &bus);
    TEST_ASSERT_TRUE(result.complete);
    TEST_ASSERT_EQUAL_UINT(112, result.attempted);
    TEST_ASSERT_EQUAL_UINT(0, result.acknowledged);
}
void excludes_general_call_and_reserved_addresses() {
    Bus bus;
    const auto result = diag::scan(probe, &bus);
    for (unsigned address = 0; address < 128; ++address) {
        const bool ordinary = address >= 0x08 && address <= 0x77;
        TEST_ASSERT_EQUAL_UINT(ordinary ? 1 : 0, bus.calls[address]);
        if (!ordinary) TEST_ASSERT_TRUE(result.addresses[address] == diag::AddressState::NotProbed);
    }
}
void records_a_40_response_without_labeling_other_addresses_present() {
    Bus bus;
    bus.ack_address = 0x40;
    const auto result = diag::scan(probe, &bus);
    TEST_ASSERT_TRUE(result.complete);
    TEST_ASSERT_EQUAL_UINT(1, result.acknowledged);
    TEST_ASSERT_TRUE(result.addresses[0x40] == diag::AddressState::Ack);
    TEST_ASSERT_TRUE(result.addresses[0x41] == diag::AddressState::Nack);
}
void aborts_on_transport_failure_and_preserves_unprobed_status() {
    Bus bus;
    bus.error_address = 0x20;
    const auto result = diag::scan(probe, &bus);
    TEST_ASSERT_FALSE(result.complete);
    TEST_ASSERT_EQUAL_UINT8(0x20, result.error_address);
    TEST_ASSERT_EQUAL_UINT(25, result.attempted);
    TEST_ASSERT_EQUAL_UINT(0, bus.calls[0x21]);
    TEST_ASSERT_TRUE(result.addresses[0x20] == diag::AddressState::NotProbed);
    TEST_ASSERT_TRUE(result.addresses[0x40] == diag::AddressState::NotProbed);
}
void preserves_earlier_responses_when_later_transaction_fails() {
    Bus bus;
    bus.ack_address = 0x18;
    bus.error_address = 0x40;
    const auto result = diag::scan(probe, &bus);
    TEST_ASSERT_FALSE(result.complete);
    TEST_ASSERT_EQUAL_UINT(1, result.acknowledged);
    TEST_ASSERT_TRUE(result.addresses[0x18] == diag::AddressState::Ack);
    TEST_ASSERT_TRUE(result.addresses[0x40] == diag::AddressState::NotProbed);
}
void handles_all_addresses_responding_without_count_overflow() {
    Bus bus;
    bus.all_ack = true;
    const auto result = diag::scan(probe, &bus);
    TEST_ASSERT_TRUE(result.complete);
    TEST_ASSERT_EQUAL_UINT(112, result.acknowledged);
}
void missing_probe_cannot_report_success() {
    const auto result = diag::scan(nullptr, nullptr);
    TEST_ASSERT_FALSE(result.complete);
    TEST_ASSERT_EQUAL_UINT(0, result.attempted);
}
}  // namespace

extern "C" void setUp() {}
extern "C" void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(empty_bus_completes_without_false_ack);
    RUN_TEST(excludes_general_call_and_reserved_addresses);
    RUN_TEST(records_a_40_response_without_labeling_other_addresses_present);
    RUN_TEST(aborts_on_transport_failure_and_preserves_unprobed_status);
    RUN_TEST(preserves_earlier_responses_when_later_transaction_fails);
    RUN_TEST(handles_all_addresses_responding_without_count_overflow);
    RUN_TEST(missing_probe_cannot_report_success);
    return UNITY_END();
}
