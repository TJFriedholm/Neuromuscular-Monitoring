// The hardware-backed device: the real stimulator and EMG driving the pure
// core (calib, tof, safety), behind the same ui::Controller and Snapshot as
// sim_device (ADR-0024).
//
// Pure C++17: no ESP-IDF. The platform comes in through hal::IStimulator and
// the ports in ports.hpp, so host tests run every path on a simulated clock.
//
// Threads. step() runs on one device task and may block for the length of a
// calibration or a train. The ui::Controller methods and snapshot() may be
// called from any other thread: commands are queued under a lock and the
// device task applies them; the UI reads a published copy (ADR-0002).
//
// Safety rules carried here:
//   - output is enabled only while safety::output_allowed(state): one
//     calibration pulse at a time, or a train from StimT1 to the close of T4's
//     response window (ADR-0011);
//   - every fault disables output (OUTPUT_ENABLE low, then pot to 0) and
//     latches until acknowledged (ADR-0005);
//   - the pot is written only outside response windows (ADR-0024 §7);
//   - CheckElectrodes waits for the operator, never a measurement (ADR-0021).

#ifndef NMT_DEVICE_DEVICE_HPP
#define NMT_DEVICE_DEVICE_HPP

#include <cstdint>
#include <mutex>

#include "hal/stimulator.hpp"
#include "nmt_device/ports.hpp"
#include "safety/tof_state_machine.hpp"
#include "shield/amplitude_table.hpp"
#include "tof/tof_compute.hpp"
#include "ui/controller.hpp"
#include "ui/menu_model.hpp"

namespace device {

struct Config {
    // ADR-0023. Δ is fixed; θ is a setting (initial_settings()).
    float delta_mv = 0.20f;
    float ramp_start_ma = 8.0f;
    float ramp_step_ma = 3.0f;
    float margin = 1.3f;

    // Front-end gain, for the clipping check in cmap (ADR-0020).
    float front_end_gain = 47.5f;

    // From setting the amplitude to the first pulse. Longer than the 20 ms
    // baseline, so the pot write is never inside it.
    std::uint32_t lead_ms = 25;
    // From a pulse to reading its window: the 20 ms window plus margin.
    std::uint32_t post_pulse_ms = 25;
    // Extra time allowed for the window's last samples to arrive.
    std::uint32_t window_grace_ms = 50;
    // Spacing of the four stimuli (2 Hz, §5.7.11).
    std::uint32_t stimulus_spacing_ms = 500;
    // Delay from calibration to the first train.
    std::uint32_t first_train_ms = 1000;
    // How long calibration waits for the EMG's first measured sample rate.
    std::uint32_t rate_wait_ms = 2000;
    // Longest wait between health checks (stimulator fault, EMG live) while
    // calibration or a train is waiting, so a fault mid-train disables the
    // output within the 10 ms of Test 26 rather than at the next pulse.
    std::uint32_t health_poll_ms = 2;

    const char* serial = "DEV-0001";
    const char* firmware = "device-stim";
};

// θ 0.30 mV (ADR-0023), 250 us, alarm 0.90, repeat 10 s as in sim_device.
ui::Settings initial_settings();

class Device final : public ui::Controller {
  public:
    Device(hal::IStimulator& stim, IEmgStream& emg, IClock& clock, ILog& log,
           const shield::AmplitudeTable& table, Config cfg = Config{});

    // ---- ui::Controller: any thread ----------------------------------------
    void start() override;
    void stop() override;
    void recalibrate() override;
    void acknowledge_fault() override;
    void confirm_electrodes() override;
    void set(ui::Field f, float value) override;
    void set_volume(ui::Volume v) override;

    // Any thread: the last published state.
    ui::Snapshot snapshot() const;

    // ---- Device task only --------------------------------------------------
    // Disables output and logs the build's line headers. Call once, first.
    void boot();
    // Applies queued commands and does what the state calls for; returns
    // after at most one calibration or one train.
    void step();
    safety::State state() const { return sm_.state(); }
    float operating_current_ma() const { return operating_ma_; }

  private:
    enum Command : unsigned {
        kStart = 1u << 0,
        kStop = 1u << 1,
        kRecalibrate = 1u << 2,
        kAcknowledge = 1u << 3,
        kConfirm = 1u << 4,
    };

    // What went wrong inside a stimulating sequence.
    enum class Failure { None, Aborted, Stimulator, Emg, Internal };

    struct CalContext;
    static float calib_measure(float current_ma, void* ctx);

    void post(unsigned command);
    unsigned take_commands();
    bool abort_requested() const;

    void begin();
    void halt();
    void calibrate();
    void run_train();
    Failure pulse_once(float ma, float* p2p_mv);
    Failure fire_and_measure(std::uint32_t width_us, float* p2p_mv);
    Failure sleep_until(std::uint64_t t_us);
    bool output_off();
    void handle(safety::Event e, safety::FaultCause cause = safety::FaultCause::None);
    void fault(safety::FaultCause cause, const char* detail);
    void fail(Failure f);
    bool health_ok();

    void publish();
    void logf(const char* fmt, ...);
    std::uint64_t now_ms() { return clock_.now_us() / 1000u; }

    hal::IStimulator& stim_;
    IEmgStream& emg_;
    IClock& clock_;
    ILog& log_;
    const shield::AmplitudeTable& table_;
    const Config cfg_;

    // Device task state.
    safety::TofStateMachine sm_;
    ui::Settings settings_;  // device task's copy, refreshed from shared_
    float operating_ma_ = 0.0f;
    // When the next train's T1 is due.
    std::uint64_t next_train_us_ = 0;
    std::uint32_t trains_ = 0;
    bool has_measurement_ = false;
    float amps_mv_[tof::kTwitchCount] = {};
    tof::Result tof_{};
    // Why the last stimulating sequence failed; a string literal.
    const char* why_ = "";

    // Shared with other threads, under mutex_.
    mutable std::mutex mutex_;
    unsigned pending_ = 0;
    ui::Settings shared_settings_;
    ui::Snapshot published_;
};

}  // namespace device

#endif  // NMT_DEVICE_DEVICE_HPP
