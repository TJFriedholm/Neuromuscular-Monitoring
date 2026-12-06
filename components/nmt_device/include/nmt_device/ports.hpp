// What the device controller needs from the platform, besides the stimulator
// (hal::IStimulator). The firmware implements these over ESP-IDF; host tests
// fake them on a simulated clock.

#ifndef NMT_DEVICE_PORTS_HPP
#define NMT_DEVICE_PORTS_HPP

#include <cstddef>
#include <cstdint>

namespace device {

// EMG as a numbered sample stream. Each sample slot has an index; the index
// at the moment a pulse is fired is the pulse's position in the stream.
class IEmgStream {
  public:
    virtual ~IEmgStream() = default;

    // True when acquisition is running and fresh: no latched error, no
    // staleness.
    virtual bool live() const = 0;
    // Index of the next sample slot to be written.
    virtual std::uint32_t sample_count() const = 0;
    // Measured rate; 0 when not live or not yet measured.
    virtual float sample_rate_hz() const = 0;
    // Missed conversions since acquisition started.
    virtual std::uint32_t missed_total() const = 0;
    // Copies slots [first, first + n) in mV at the electrodes, NaN for a
    // missed or clipped slot. Returns how many leading slots were copied (fewer
    // than n if the rest have not been acquired yet), or -1 if the stream is
    // not live or `first` has already been overwritten.
    virtual int copy(std::uint32_t first, float* out, std::size_t n) = 0;
};

class IClock {
  public:
    virtual ~IClock() = default;
    virtual std::uint64_t now_us() = 0;
    // Sleeps until `t_us`. May return early when wake() is called (a command
    // arrived); callers re-check the time.
    virtual void sleep_until_us(std::uint64_t t_us) = 0;
    // Interrupts a sleep_until_us in progress. Callable from any thread.
    virtual void wake() = 0;
};

// One line per event for the serial log: TRAIN, CAL, CAL_RESULT, FAULT,
// STATE, EVENT (docs/DEVICE_STIM.md). Called from the device task and, for
// settings, from the UI task.
class ILog {
  public:
    virtual ~ILog() = default;
    virtual void line(const char* text) = 0;
};

}  // namespace device

#endif  // NMT_DEVICE_PORTS_HPP
