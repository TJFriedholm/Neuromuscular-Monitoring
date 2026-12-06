// The on-screen EMG strip, built incrementally. Pure; display only.
//
// Why: decimate_trace() needs the last 3 s of samples every refresh (about
// 5,850), and copying them holds the acquisition's lock long enough to cost
// conversions (2026-12-04 smoke test: about 19 % missed). RollingTrace takes
// only the samples that arrived since the last refresh (about 200 per 100 ms)
// and keeps the strip's points itself.
//
// Each point is the sample furthest from zero over `samples_per_point`
// consecutive samples, as decimate_trace() does; a point with no valid sample
// (all NaN) is 0. Only completed points are shown, so the newest point lags by
// at most one point (about 9 ms at 1950 SPS).

#ifndef NMT_DEVICE_ROLLING_TRACE_HPP
#define NMT_DEVICE_ROLLING_TRACE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace device {

class RollingTrace {
  public:
    explicit RollingTrace(std::size_t points);

    // Samples per point for a strip `seconds` long at `fs` samples/s: at
    // least 1. 0 for a non-finite or non-positive rate.
    static std::size_t samples_per_point(float fs, float seconds, std::size_t points);

    // Clears the strip (all points 0) and sets the bucket size. A size of 0
    // leaves the strip cleared and ignores add() until set again.
    void reset(std::size_t samples_per_point);
    std::size_t bucket() const { return per_point_; }

    // Samples in mV, oldest first, NaN for a missed or clipped slot.
    void add(const float* samples_mv, std::size_t n);

    // Writes the strip, oldest point first, in µV. `n` must equal points().
    void render(std::int32_t* out_uv, std::size_t n) const;
    std::size_t points() const { return ring_.size(); }

  private:
    std::vector<std::int32_t> ring_;
    std::size_t head_ = 0;  // next point to write = oldest point
    std::size_t per_point_ = 0;
    std::size_t in_bucket_ = 0;
    float best_ = 0.0f;
};

}  // namespace device

#endif  // NMT_DEVICE_ROLLING_TRACE_HPP
