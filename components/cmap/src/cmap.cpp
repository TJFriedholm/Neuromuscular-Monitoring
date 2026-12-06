#include "cmap/cmap.hpp"

#include <cmath>
#include <limits>

namespace cmap {

namespace {

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

bool rate_ok(float fs) { return std::isfinite(fs) && fs >= kMinSampleRateHz; }

Result failed(Status s) {
    Result r{};
    r.status = s;
    r.valid = false;
    r.p2p_mv = kNan;
    r.baseline_mv = kNan;
    return r;
}

}  // namespace

std::size_t samples_before(float fs) {
    return rate_ok(fs) ? static_cast<std::size_t>(std::lround(kBaselineMs * fs / 1000.0f)) : 0;
}

std::size_t response_first_offset(float fs) {
    return rate_ok(fs) ? static_cast<std::size_t>(std::ceil(kBlankingMs * fs / 1000.0f)) : 0;
}

std::size_t samples_after(float fs) {
    return rate_ok(fs) ? static_cast<std::size_t>(std::floor(kWindowEndMs * fs / 1000.0f)) + 1
                       : 0;
}

Result measure(const float* samples, std::size_t n, std::size_t pulse_index,
               float sample_rate_hz, float front_end_gain) {
    if (samples == nullptr || !rate_ok(sample_rate_hz) || !std::isfinite(front_end_gain) ||
        front_end_gain <= 0.0f) {
        return failed(Status::InvalidInput);
    }
    const std::size_t before = samples_before(sample_rate_hz);
    const std::size_t first = response_first_offset(sample_rate_hz);
    const std::size_t after = samples_after(sample_rate_hz);
    if (before == 0 || first + 2 > after || pulse_index < before || pulse_index > n ||
        n - pulse_index < after) {
        return failed(Status::TooFewSamples);
    }

    const float clip_mv = kClipFraction * kAdcFullScaleMv / front_end_gain;
    // Checks one sample of the baseline or response window.
    Status bad = Status::Ok;
    auto check = [&](float v) {
        if (!std::isfinite(v)) {
            if (bad == Status::Ok) bad = Status::MissingSample;
            return false;
        }
        if (std::fabs(v) >= clip_mv) {
            if (bad == Status::Ok) bad = Status::Clipped;
            return false;
        }
        return true;
    };

    double sum = 0.0;
    for (std::size_t i = pulse_index - before; i < pulse_index; ++i) {
        if (check(samples[i])) sum += samples[i];
    }
    float lo = std::numeric_limits<float>::infinity();
    float hi = -std::numeric_limits<float>::infinity();
    for (std::size_t i = pulse_index + first; i < pulse_index + after; ++i) {
        const float v = samples[i];
        if (!check(v)) continue;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (bad != Status::Ok) {
        return failed(bad);
    }

    Result r{};
    r.status = Status::Ok;
    r.valid = true;
    r.baseline_mv = static_cast<float>(sum / static_cast<double>(before));
    r.p2p_mv = hi - lo;
    r.baseline_samples = before;
    r.window_samples = after - first;
    return r;
}

}  // namespace cmap
