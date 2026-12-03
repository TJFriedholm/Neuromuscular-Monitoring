// Address-only bus census. An ACK establishes an address response, not identity.
#pragma once

#include <array>
#include <cstdint>

namespace nmt_bench_diag {

enum class ProbeResult { Ack, Nack, TransportError };
enum class AddressState { NotProbed, Nack, Ack };

struct ScanReport {
    std::array<AddressState, 128> addresses{};
    unsigned attempted = 0;
    unsigned acknowledged = 0;
    bool complete = false;
    std::uint8_t error_address = 0;
};

using Probe = ProbeResult (*)(void* context, std::uint8_t address);

inline ScanReport scan(Probe probe, void* context) {
    ScanReport report;
    if (probe == nullptr) return report;
    // Exclude general call and all reserved 7-bit addresses.
    for (unsigned address = 0x08; address <= 0x77; ++address) {
        const auto result = probe(context, static_cast<std::uint8_t>(address));
        ++report.attempted;
        if (result == ProbeResult::TransportError) {
            report.error_address = static_cast<std::uint8_t>(address);
            return report;  // An incomplete scan must never look like absence.
        }
        report.addresses[address] = result == ProbeResult::Ack
            ? AddressState::Ack : AddressState::Nack;
        if (result == ProbeResult::Ack) ++report.acknowledged;
    }
    report.complete = true;
    return report;
}

}  // namespace nmt_bench_diag
