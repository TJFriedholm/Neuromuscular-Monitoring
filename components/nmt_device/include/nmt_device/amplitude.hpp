// Stimulation current -> AD5241 code for the combined device (ADR-0024).
//
// Pure. The table is the one measured on this shield into a ~1 kOhm resistor
// at 250 us; the cap is ADR-0022's code 89. Two independent guards keep the
// pot at or below code 89:
//   1. the table's highest point is code 89, and AmplitudeTable never
//      extrapolates;
//   2. CappedStimulator, the only path from mA to the pot in the device build,
//      refuses any code above kMaxPulseCode whatever the table says.

#ifndef NMT_DEVICE_AMPLITUDE_HPP
#define NMT_DEVICE_AMPLITUDE_HPP

#include <cstddef>
#include <cstdint>

#include "hal/stimulator.hpp"
#include "shield/amplitude_table.hpp"
#include "shield/board.hpp"

namespace device {

// ADR-0022: code 89 = 29.86 mA measured; code 90 would exceed 30 mA.
inline constexpr std::uint8_t kMaxPulseCode = 89;
static_assert(kMaxPulseCode == shield::kBenchMaxPulseCode,
              "the device cap and the bench cap are the same measured limit (ADR-0022)");

// The width the table was measured at.
inline constexpr std::uint32_t kTableWidthUs = 250;

struct TablePoint {
    std::uint8_t code;
    float ma;
    // False only for code 0: the pot's zero, not a measurement.
    bool measured;
    const char* source;
};

// The points behind measured_table(), lowest first.
const TablePoint* table_points(std::size_t* count);

// The measured table (LAB_SESSION_2026-12-03.md, LAB_SESSION_2026-12-04.md).
// Valid for a load of about 1 kOhm only (Test 13: code 89 into 514 ohm gave
// about 24.2 mA). Not compensated per load.
shield::AmplitudeTable measured_table();

// Highest current the table can command. calib's i_max is set to this, so a
// ×1.3 target above it fails (TargetOutOfRange) instead of extrapolating.
float table_max_ma(const shield::AmplitudeTable& table);

// The code for `ma`: inside 0-30 mA (hal::current_in_range), inside the
// table (no extrapolation) and at or below kMaxPulseCode. False otherwise.
bool code_for_ma(const shield::AmplitudeTable& table, float ma, std::uint8_t* code);

// The stimulator seen at the pot-code level. ShieldStimulator has this shape
// (set_amplitude_code); the firmware adapts it, host tests fake it.
class ICodeStimulator {
  public:
    virtual ~ICodeStimulator() = default;
    virtual bool set_amplitude_code(std::uint8_t code) = 0;
    virtual bool fire_pulse(std::uint32_t width_us) = 0;
    virtual bool enable_output(bool on) = 0;
    virtual bool output_enabled() const = 0;
    virtual bool faulted() const = 0;
};

// hal::IStimulator over a code-level driver: mA -> code through code_for_ma.
class CappedStimulator final : public hal::IStimulator {
  public:
    CappedStimulator(ICodeStimulator& driver, shield::AmplitudeTable table);

    bool set_amplitude_ma(float ma) override;
    bool fire_pulse(std::uint32_t width_us) override;
    bool enable_output(bool on) override;
    bool output_enabled() const override { return driver_.output_enabled(); }
    bool faulted() const override { return driver_.faulted(); }

    // The code last written for a current; 0 after output is disabled.
    std::uint8_t code() const { return code_; }

  private:
    ICodeStimulator& driver_;
    shield::AmplitudeTable table_;
    std::uint8_t code_ = 0;
};

}  // namespace device

#endif  // NMT_DEVICE_AMPLITUDE_HPP
