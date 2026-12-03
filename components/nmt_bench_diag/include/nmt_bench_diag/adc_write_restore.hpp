// ADC register-interface check only; not a chip-ID or analog-performance test.
#pragma once

#include "adc_registers.hpp"

namespace nmt_bench_diag {

inline bool adc_write_baseline_ok(const AdcRegisterReport& baseline) {
    if (!baseline.complete || baseline.read_count != 4) return false;
    for (const auto value : baseline.values) if (value != 0) return false;
    return true;
}

struct AdcWriteRestoreReport {
    bool attempted = false;
    bool test_write_ok = false;
    bool test_read_ok = false;
    std::uint8_t test_value = 0;
    bool restore_write_ok = false;
    bool restore_read_ok = false;
    std::uint8_t restored_value = 0;

    bool restoration_observed() const {
        return attempted && restore_read_ok && restored_value == 0;
    }
    bool passed() const {
        return test_write_ok && test_read_ok && test_value == 0x01 &&
            restore_write_ok && restoration_observed();
    }
};

// The adapter sends exactly WREG R0 (0x40), followed by this value.
using WriteAdcR0 = bool (*)(void*, std::uint8_t value);

// Caller must have completed the PCB census, accepted an all-zero baseline,
// and successfully requested POWERDOWN with a bounded settling wait.
inline AdcWriteRestoreReport adc_write_restore(const AdcRegisterReport& baseline,
        ReadAdcCommand read, WriteAdcR0 write, void* context) {
    AdcWriteRestoreReport report;
    if (!adc_write_baseline_ok(baseline) || read == nullptr || write == nullptr)
        return report;
    report.attempted = true;
    report.test_write_ok = write(context, 0x01);  // R0 PGA_BYPASS only; gain 1.
    if (report.test_write_ok)
        report.test_read_ok = read(context, 0x20, report.test_value);
    // Even a failed write may have reached the chip. Always attempt recovery.
    report.restore_write_ok = write(context, 0x00);
    // Observe the final value even if the restoration write reported an error.
    report.restore_read_ok = read(context, 0x20, report.restored_value);
    return report;
}

}  // namespace nmt_bench_diag
