// ADS122C04 Rev. B, sections 8.5.3.6 and 8.6.1. No WREG/RESET/START commands.
#pragma once

#include <array>
#include <cstdint>
#include "scan.hpp"

namespace nmt_bench_diag {

struct AdcRegisterReport {
    std::array<std::uint8_t, 4> values{};
    unsigned read_count = 0;  // Only this many leading values are valid.
    bool complete = false;
};

// The first device-specific check requires the exact observed PCB census.
// This is a wiring prerequisite, not proof of device identity or uniqueness.
inline bool permits_adc_register_check(const ScanReport& scan) {
    return scan.complete && scan.acknowledged == 2 &&
        scan.addresses[0x40] == AddressState::Ack &&
        scan.addresses[0x2C] == AddressState::Ack;
}

// One RREG command, repeated START, and one returned byte per transaction.
using ReadAdcCommand = bool (*)(void*, std::uint8_t command, std::uint8_t& value);

inline AdcRegisterReport read_adc_registers(ReadAdcCommand read, void* context) {
    AdcRegisterReport report;
    if (read == nullptr) return report;
    for (unsigned reg = 0; reg < report.values.size(); ++reg) {
        const auto command = static_cast<std::uint8_t>(0x20U | (reg << 2));
        std::uint8_t value = 0;
        if (!read(context, command, value)) return report;
        report.values[reg] = value;
        ++report.read_count;
    }
    report.complete = true;
    return report;
}

}  // namespace nmt_bench_diag
