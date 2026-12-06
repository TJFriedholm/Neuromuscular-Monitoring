// The evoked response to one stimulus: peak-to-peak amplitude in a window
// after the pulse (ADR-0024).
//
// Pure: arguments in, result out (ADR-0002). No filtering in this version:
// any notch or bandpass is designed in MATLAB first and arrives with golden
// test vectors (CLAUDE.md, "Signal processing workflow").
//
// Timeline, relative to the first sample taken at or after the pulse:
//
//   [-20 ms, 0)    baseline: mean, reported; also proves the stream was live
//   [0, 3 ms)      blanked: the stimulus artifact, which may clip
//   [3 ms, 20 ms]  response window: peak-to-peak is measured here
//
// All three lengths are PROVISIONAL: chosen from the expected latency of a
// facial CMAP and the artifact seen on the bench, not from patient data.

#ifndef NMT_CMAP_HPP
#define NMT_CMAP_HPP

#include <cstddef>

namespace cmap {

inline constexpr float kBaselineMs = 20.0f;
inline constexpr float kBlankingMs = 3.0f;
inline constexpr float kWindowEndMs = 20.0f;

// §5.1.2 asks for at least 1000 Hz. Below it the window is too coarse to
// trust, so measure() refuses.
inline constexpr float kMinSampleRateHz = 1000.0f;

// ADS122C04 full scale against its internal 2.048 V reference (ADR-0014).
// A sample at or beyond this fraction of it, referred to the electrodes, is
// treated as clipped.
inline constexpr float kAdcFullScaleMv = 2048.0f;
inline constexpr float kClipFraction = 0.999f;

enum class Status {
    Ok,
    // Null samples, a sample rate that is not finite or below 1000 Hz, or a
    // gain that is not finite and positive.
    InvalidInput,
    // The record does not reach 20 ms before or 20 ms after the pulse.
    TooFewSamples,
    // A missed slot in the baseline or response window. The EMG driver also
    // delivers its clipped samples this way (NaN), so they land here too.
    MissingSample,
    // A sample at full scale in the baseline or response window.
    Clipped,
};

struct Result {
    Status status;
    // True only when status is Ok. An invalid result must never be read as
    // "no response": p2p_mv and baseline_mv are NaN, never 0.
    bool valid;
    // Peak-to-peak in the response window, mV at the electrodes. The baseline
    // does not change it; it is reported separately.
    float p2p_mv;
    float baseline_mv;
    std::size_t baseline_samples;
    std::size_t window_samples;
};

// Number of samples measure() needs before the pulse index.
std::size_t samples_before(float sample_rate_hz);
// Offset from the pulse index of the first response-window sample.
std::size_t response_first_offset(float sample_rate_hz);
// Number of samples measure() needs from the pulse index on (through the end
// of the response window).
std::size_t samples_after(float sample_rate_hz);

// samples: n contiguous EMG samples, oldest first, in mV at the electrodes
//          (the driver has already divided by the front-end gain). NaN or
//          infinity marks a missed or clipped slot.
// pulse_index: index into samples of the first sample taken at or after the
//          pulse (the EMG sample counter when the pulse was fired).
// front_end_gain: used only to find full scale at the electrodes.
Result measure(const float* samples, std::size_t n, std::size_t pulse_index,
               float sample_rate_hz, float front_end_gain);

}  // namespace cmap

#endif  // NMT_CMAP_HPP
