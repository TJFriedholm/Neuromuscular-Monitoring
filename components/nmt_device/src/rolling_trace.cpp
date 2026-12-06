#include "nmt_device/rolling_trace.hpp"

#include <cmath>

namespace device {

namespace {

std::int32_t to_uv(float mv) {
    // Bounded well inside int32 for anything the ADC can produce (±43 mV).
    const float uv = mv * 1000.0f;
    return static_cast<std::int32_t>(uv > 1e9f ? 1e9f : (uv < -1e9f ? -1e9f : uv));
}

}  // namespace

RollingTrace::RollingTrace(std::size_t points) : ring_(points, 0) {}

std::size_t RollingTrace::samples_per_point(float fs, float seconds, std::size_t points) {
    if (!(std::isfinite(fs) && fs > 0.0f) || !(std::isfinite(seconds) && seconds > 0.0f) ||
        points == 0) {
        return 0;
    }
    const float per = std::round(fs * seconds / static_cast<float>(points));
    return per < 1.0f ? 1 : static_cast<std::size_t>(per);
}

void RollingTrace::reset(std::size_t samples_per_point) {
    for (auto& p : ring_) p = 0;
    head_ = 0;
    per_point_ = samples_per_point;
    in_bucket_ = 0;
    best_ = 0.0f;
}

void RollingTrace::add(const float* samples_mv, std::size_t n) {
    if (samples_mv == nullptr || per_point_ == 0 || ring_.empty()) return;
    for (std::size_t i = 0; i < n; ++i) {
        const float v = samples_mv[i];
        if (std::isfinite(v) && std::fabs(v) > std::fabs(best_)) best_ = v;
        if (++in_bucket_ == per_point_) {
            ring_[head_] = to_uv(best_);
            head_ = (head_ + 1) % ring_.size();
            in_bucket_ = 0;
            best_ = 0.0f;
        }
    }
}

void RollingTrace::render(std::int32_t* out_uv, std::size_t n) const {
    if (out_uv == nullptr || n != ring_.size()) return;
    for (std::size_t i = 0; i < n; ++i) out_uv[i] = ring_[(head_ + i) % n];
}

}  // namespace device
