// Bounded bench sequencing. No hardware dependency; exercised with injected
// failures on the host. A failed cleanup always makes the operation fail.
#pragma once
#include <cstdint>
#include <cmath>
#include "shield/amplitude_table.hpp"
#include "shield/board.hpp"
#include "hal/stimulator.hpp"

namespace bench_diag {
struct PulseResult { unsigned fired = 0; bool cleanup = false; bool ok = false; };

template<class Driver, class Wait>
PulseResult sequence(Driver& driver, unsigned count, std::uint8_t code,
                     std::uint32_t width, Wait wait) {
    PulseResult result;
    // Even rejected requests attempt disable; never enable or write a target.
    bool ok = (count == 1 || count == 4) && code <= shield::kBenchMaxPulseCode &&
              width >= hal::kPulseWidthMinUs && width <= hal::kPulseWidthMaxUs &&
              !driver.faulted();
    if (ok) ok = driver.set_amplitude_code(code) && driver.enable_output(true);
    for (unsigned k = 0; ok && k < count; ++k) {
        if (k) wait();
        ok = driver.fire_pulse(width);
        if (ok) ++result.fired;
    }
    result.cleanup = driver.enable_output(false);
    result.ok = ok && result.cleanup && result.fired == count && !driver.faulted();
    return result;
}

inline bool calibrated_code(const shield::AmplitudeTable& table, float ma,
                            unsigned width, unsigned calibrated_width,
                            std::uint8_t* code) {
    std::uint8_t selected = 0;
    if (!code || width != calibrated_width || !std::isfinite(ma) ||
        ma < hal::kCurrentMinMa || ma > hal::kCurrentMaxMa ||
        !table.code_for_ma(ma, &selected) || selected > shield::kBenchMaxPulseCode) return false;
    *code = selected;
    return true;
}
} // namespace bench_diag
