// EMG samples -> the points of the on-screen strip. Pure; display only.

#ifndef NMT_DEVICE_TRACE_HPP
#define NMT_DEVICE_TRACE_HPP

#include <cstddef>
#include <cstdint>

namespace device {

// Splits `n` samples (mV, oldest first, NaN for a missed or clipped slot)
// into `points` equal buckets and writes, for each, the sample furthest from
// zero, in microvolts, so a short response stays visible after decimation. A
// bucket with no valid sample is drawn at 0. With n == 0 every point is 0.
void decimate_trace(const float* samples_mv, std::size_t n, std::int32_t* out_uv,
                    std::size_t points);

}  // namespace device

#endif  // NMT_DEVICE_TRACE_HPP
