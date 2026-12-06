#include "nmt_device/amplitude.hpp"

#include <cmath>
#include <utility>
#include <vector>

namespace device {

namespace {

constexpr const char* k1203 = "LAB_SESSION_2026-12-03 (974 ohm, 250 us)";
constexpr const char* k1204 = "LAB_SESSION_2026-12-04 (973 ohm, 250 us)";

// Code 21 was measured on both days (5.77 then 5.69 mA); the 2026-12-04 value
// is used, with the rest of that day's points.
constexpr TablePoint kPoints[] = {
    {0, 0.00f, false, "pot zero (not measured)"},
    {5, 1.40f, true, k1203},
    {10, 2.69f, true, k1203},
    {15, 4.05f, true, k1203},
    {21, 5.69f, true, k1204},
    {30, 8.46f, true, k1204},
    {37, 10.68f, true, k1204},
    {55, 16.92f, true, k1204},
    {63, 19.79f, true, k1204},
    {75, 24.37f, true, k1204},
    {85, 28.20f, true, k1204},
    {89, 29.86f, true, k1204},
};

static_assert(kPoints[sizeof kPoints / sizeof kPoints[0] - 1].code == kMaxPulseCode,
              "the table must end at the cap");

}  // namespace

const TablePoint* table_points(std::size_t* count) {
    if (count != nullptr) *count = sizeof kPoints / sizeof kPoints[0];
    return kPoints;
}

shield::AmplitudeTable measured_table() {
    std::vector<shield::AmplitudePoint> points;
    for (const TablePoint& p : kPoints) {
        points.push_back(shield::AmplitudePoint{p.ma, p.code});
    }
    return shield::AmplitudeTable(std::move(points));
}

float table_max_ma(const shield::AmplitudeTable& table) {
    // Largest code the table maps, at or below the cap, then its current.
    for (int c = kMaxPulseCode; c >= 0; --c) {
        float ma = 0.0f;
        if (table.ma_for_code(static_cast<std::uint8_t>(c), &ma)) {
            return ma < hal::kCurrentMaxMa ? ma : hal::kCurrentMaxMa;
        }
    }
    return 0.0f;
}

bool code_for_ma(const shield::AmplitudeTable& table, float ma, std::uint8_t* code) {
    std::uint8_t c = 0;
    if (code == nullptr || !hal::current_in_range(ma) || !table.code_for_ma(ma, &c) ||
        c > kMaxPulseCode) {
        return false;
    }
    *code = c;
    return true;
}

CappedStimulator::CappedStimulator(ICodeStimulator& driver, shield::AmplitudeTable table)
    : driver_(driver), table_(std::move(table)) {}

bool CappedStimulator::set_amplitude_ma(float ma) {
    std::uint8_t c = 0;
    if (!code_for_ma(table_, ma, &c)) {
        return false;
    }
    if (!driver_.set_amplitude_code(c)) {
        return false;
    }
    code_ = c;
    return true;
}

bool CappedStimulator::fire_pulse(std::uint32_t width_us) {
    // Belt and braces: never pulse with a code above the cap, however it got
    // there.
    if (code_ > kMaxPulseCode) {
        return false;
    }
    return driver_.fire_pulse(width_us);
}

bool CappedStimulator::enable_output(bool on) {
    const bool ok = driver_.enable_output(on);
    if (!on) {
        code_ = 0;  // disabling zeroes the pot (hal::IStimulator)
    }
    return ok;
}

}  // namespace device
