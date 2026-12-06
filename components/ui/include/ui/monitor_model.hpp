// What the Monitor screen shows, decided without drawing anything.
//
// present() turns a snapshot of device state into the text, tones and flags the
// Monitor screen displays. Every clinical display decision lives here -- which
// ratio is shown, when it is withheld, what colour it takes -- so it can be
// unit-tested on the host. monitor_screen.cpp only lays the result out.
//
// Pure (ADR-0002): no LVGL, no ESP-IDF, no globals.

#ifndef NMT_UI_MONITOR_MODEL_HPP
#define NMT_UI_MONITOR_MODEL_HPP

#include "ui_presentation/tone.hpp"
#include "safety/tof_state_machine.hpp"
#include "tof/tof_compute.hpp"

namespace ui {

// Twitch amplitude that fills a bar to the top. A display scale, taken from the
// UI mockup; it does not affect detection.
inline constexpr float kBarFullScaleMv = 2.2f;

// Snapshot of the device state the Monitor screen needs. Copied from the
// device state under a brief lock, never referenced (ADR-0002).
struct MonitorInput {
    safety::State state = safety::State::Idle;
    bool impedance_ok = true;
    // False in a build with no impedance measurement (ADR-0021): the header
    // then says so, neutrally, and impedance_ok is not used.
    bool impedance_measured = true;
    // True while CheckElectrodes waits for the operator to confirm the
    // electrodes on screen instead of a measurement (ADR-0021, ADR-0024).
    bool electrodes_need_confirmation = false;

    // False until the first Train-of-Four since START has been computed.
    bool has_measurement = false;
    float amps_mv[tof::kTwitchCount] = {};
    tof::Result tof{};

    float alarm_limit = 0.90f;
    // Seconds until the next Train-of-Four; shown in Ready and Display.
    int next_in_s = 0;
};

struct MonitorView {
    char state[16];
    Tone state_tone;

    char electrodes[32];
    Tone electrodes_tone;

    // Show the "Electrodes placed and checked" confirmation in place of the
    // Monitor page's measurements.
    bool show_confirm_electrodes;

    // Empty while calibrating, when nothing useful can be said. Sized for any
    // int, so GCC can prove "Next %d s" never truncates.
    char next[20];

    // Facial TOF Ratio, the primary number on the screen. Shown as measured:
    // there is no peripheral-equivalent correction (ADR-0016).
    char ratio[8];
    Tone ratio_tone;
    bool show_chip;
    char chip[20];

    // The line under the ratio: that no peripheral equivalent is available,
    // or why there is no ratio at all.
    char ratio_note[40];

    char count[4];
    Tone count_tone;

    struct Bar {
        char name[4];
        char value[8];  // amplitude in mV, or a dash
        float fill;     // 0..1 of the bar height
        bool detected;
    } bars[tof::kTwitchCount];

    bool start_enabled;
    char start_label[8];
    bool stop_enabled;
};

MonitorView present(const MonitorInput& in);

}  // namespace ui

#endif  // NMT_UI_MONITOR_MODEL_HPP
