#include "nmt_device/trace.hpp"

#include <cmath>

namespace device {

void decimate_trace(const float* samples_mv, std::size_t n, std::int32_t* out_uv,
                    std::size_t points) {
    if (out_uv == nullptr) return;
    for (std::size_t p = 0; p < points; ++p) {
        out_uv[p] = 0;
        if (samples_mv == nullptr || n == 0) continue;
        const std::size_t lo = p * n / points;
        std::size_t hi = (p + 1) * n / points;
        if (hi == lo) hi = lo + 1;
        if (hi > n) hi = n;
        float best = 0.0f;
        for (std::size_t i = lo; i < hi; ++i) {
            const float v = samples_mv[i];
            if (std::isfinite(v) && std::fabs(v) > std::fabs(best)) best = v;
        }
        // Bounded well inside int32 for anything the ADC can produce (±43 mV).
        const float uv = best * 1000.0f;
        out_uv[p] = static_cast<std::int32_t>(uv > 1e9f ? 1e9f : (uv < -1e9f ? -1e9f : uv));
    }
}

}  // namespace device
