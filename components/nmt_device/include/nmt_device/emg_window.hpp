// Test 20 (sampling rate) support: the EMG driver's counters over consecutive
// windows. Pure; the firmware takes the counter snapshots.
//
// What this does and does not show. `missed` comes from the ADC's own 8-bit
// conversion counter (DCNT): a skipped conversion is counted however the
// firmware polls, so it is the dropped-sample evidence. The rate printed here
// is the firmware's count over the firmware's clock and is NOT Test 20's rate:
// the plan's rate is DRDY# falling edges (U7 pin 14) counted by an external
// instrument over 10 s (docs/TEST20_SAMPLING_RATE.md).

#ifndef NMT_DEVICE_EMG_WINDOW_HPP
#define NMT_DEVICE_EMG_WINDOW_HPP

#include <cstdint>

namespace device {

// One snapshot of shield::EmgStats plus the time it was taken.
struct EmgCounters {
    std::uint64_t t_us = 0;
    std::uint32_t fresh = 0;       // new conversions read
    std::uint32_t missed = 0;      // conversions skipped (from DCNT)
    std::uint32_t bus_errors = 0;
    std::uint32_t clipped = 0;     // fresh conversions at full scale
};

struct EmgWindow {
    std::uint64_t start_us = 0;
    std::uint64_t end_us = 0;
    std::uint32_t fresh = 0;
    std::uint32_t missed = 0;
    std::uint32_t bus_errors = 0;
    std::uint32_t clipped = 0;
    double firmware_sps = 0.0;  // fresh / duration; 0 if the duration is 0
    bool no_drops = false;      // missed == 0 and bus_errors == 0 and fresh > 0
};

// Differences between two snapshots. Counters are unsigned, so a wrap between
// them still gives the right difference. `end.t_us` before `start.t_us` gives
// a zero-length window.
EmgWindow emg_window(const EmgCounters& start, const EmgCounters& end);

// A run of `count` back-to-back windows of `length_us` each. Each window
// closes at the first snapshot at or after its nominal end and the next one
// starts at that same snapshot, so no conversion falls between windows.
class EmgWindowRun {
  public:
    static constexpr std::uint32_t kMaxWindows = 100;

    // Returns false (and does nothing) for count 0, count > kMaxWindows or
    // length 0. Restarting an active run starts over.
    bool start(const EmgCounters& now, std::uint32_t count, std::uint64_t length_us);
    void cancel() { active_ = false; }
    bool active() const { return active_; }

    // Feed a snapshot. Returns true when it closes a window, written to `out`
    // with its 1-based number in `index`. The run ends after the last one.
    bool poll(const EmgCounters& now, EmgWindow& out, std::uint32_t& index);

    std::uint32_t count() const { return count_; }
    std::uint32_t windows_without_drops() const { return clean_; }

  private:
    bool active_ = false;
    std::uint32_t count_ = 0;
    std::uint32_t done_ = 0;
    std::uint32_t clean_ = 0;
    std::uint64_t length_us_ = 0;
    std::uint64_t run_start_us_ = 0;
    EmgCounters window_start_{};
};

}  // namespace device

#endif  // NMT_DEVICE_EMG_WINDOW_HPP
