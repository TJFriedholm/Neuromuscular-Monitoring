#include "nmt_device/emg_window.hpp"

namespace device {

EmgWindow emg_window(const EmgCounters& start, const EmgCounters& end) {
    EmgWindow w;
    w.start_us = start.t_us;
    w.end_us = end.t_us >= start.t_us ? end.t_us : start.t_us;
    w.fresh = end.fresh - start.fresh;
    w.missed = end.missed - start.missed;
    w.bus_errors = end.bus_errors - start.bus_errors;
    w.clipped = end.clipped - start.clipped;
    const std::uint64_t dt = w.end_us - w.start_us;
    w.firmware_sps = dt > 0 ? static_cast<double>(w.fresh) * 1e6 / static_cast<double>(dt) : 0.0;
    w.no_drops = w.missed == 0 && w.bus_errors == 0 && w.fresh > 0;
    return w;
}

bool EmgWindowRun::start(const EmgCounters& now, std::uint32_t count, std::uint64_t length_us) {
    if (count == 0 || count > kMaxWindows || length_us == 0) return false;
    active_ = true;
    count_ = count;
    done_ = 0;
    clean_ = 0;
    length_us_ = length_us;
    run_start_us_ = now.t_us;
    window_start_ = now;
    return true;
}

bool EmgWindowRun::poll(const EmgCounters& now, EmgWindow& out, std::uint32_t& index) {
    if (!active_) return false;
    const std::uint64_t nominal_end = run_start_us_ + length_us_ * (done_ + 1);
    if (now.t_us < nominal_end) return false;
    out = emg_window(window_start_, now);
    ++done_;
    index = done_;
    if (out.no_drops) ++clean_;
    window_start_ = now;
    if (done_ >= count_) active_ = false;
    return true;
}

}  // namespace device
