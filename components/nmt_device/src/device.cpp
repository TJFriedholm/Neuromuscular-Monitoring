#include "nmt_device/device.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <limits>

#include "calib/calib.hpp"
#include "cmap/cmap.hpp"
#include "nmt_device/amplitude.hpp"

namespace device {

namespace {

using safety::Event;
using safety::FaultCause;
using safety::State;

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// Largest record fire_and_measure copies: 20 ms before and after the pulse at
// up to about 6000 SPS. The ADC runs at about 1950.
constexpr std::size_t kMaxRecord = 256;

const char* state_name(State s) {
    switch (s) {
        case State::Idle: return "Idle";
        case State::CheckElectrodes: return "CheckElectrodes";
        case State::Calibrate: return "Calibrate";
        case State::Ready: return "Ready";
        case State::StimT1: return "StimT1";
        case State::StimT2: return "StimT2";
        case State::StimT3: return "StimT3";
        case State::StimT4: return "StimT4";
        case State::WaitForResponses: return "WaitForResponses";
        case State::Calculate: return "Calculate";
        case State::Display: return "Display";
        case State::Fault: return "Fault";
    }
    return "?";
}

const char* cause_name(FaultCause c) {
    switch (c) {
        case FaultCause::None: return "None";
        case FaultCause::Impedance: return "Impedance";
        case FaultCause::Stimulator: return "Stimulator";
        case FaultCause::CalibrationNoResponse: return "CalibrationNoResponse";
        case FaultCause::CalibrationNoPlateau: return "CalibrationNoPlateau";
        case FaultCause::EmgHardware: return "EmgHardware";
        case FaultCause::Internal: return "Internal";
    }
    return "?";
}

const char* calib_name(calib::Status s) {
    switch (s) {
        case calib::Status::Ok: return "Ok";
        case calib::Status::NoResponse: return "NoResponse";
        case calib::Status::NoPlateau: return "NoPlateau";
        case calib::Status::BadImpedance: return "BadImpedance";
        case calib::Status::TargetOutOfRange: return "TargetOutOfRange";
        case calib::Status::InvalidInput: return "InvalidInput";
    }
    return "?";
}

const char* cmap_why(cmap::Status s) {
    switch (s) {
        case cmap::Status::Ok: return "";
        case cmap::Status::InvalidInput: return "EMG window: invalid sample rate or gain";
        case cmap::Status::TooFewSamples: return "EMG window: too few samples";
        case cmap::Status::MissingSample: return "EMG window: missing or clipped sample";
        case cmap::Status::Clipped: return "EMG window: clipped at full scale";
    }
    return "EMG window: invalid";
}

// States inside a train: logged once as a TRAIN line, not one by one.
bool in_train(State s) {
    switch (s) {
        case State::StimT1:
        case State::StimT2:
        case State::StimT3:
        case State::StimT4:
        case State::WaitForResponses:
        case State::Calculate:
        case State::Display:
            return true;
        default:
            return false;
    }
}

}  // namespace

struct Device::CalContext {
    Device* self;
    Failure failure;
};

ui::Settings initial_settings() {
    ui::Settings s;
    s.interval_s = 10;
    s.theta_mv = 0.30f;  // ADR-0023
    s.pulse_us = 250;    // ADR-0023; the table's width
    s.alarm_limit = 0.90f;
    s.volume = ui::Volume::Medium;
    s.brightness_pct = 60;
    return s;
}

Device::Device(hal::IStimulator& stim, IEmgStream& emg, IClock& clock, ILog& log,
               const shield::AmplitudeTable& table, Config cfg)
    : stim_(stim),
      emg_(emg),
      clock_(clock),
      log_(log),
      table_(table),
      cfg_(cfg),
      settings_(initial_settings()),
      shared_settings_(settings_) {
    publish();
}

// ---- ui::Controller (any thread) ---------------------------------------------

void Device::post(unsigned command) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_ |= command;
    }
    clock_.wake();
}

void Device::start() { post(kStart); }
void Device::stop() { post(kStop); }
void Device::recalibrate() { post(kRecalibrate); }
void Device::acknowledge_fault() { post(kAcknowledge); }
void Device::confirm_electrodes() { post(kConfirm); }

void Device::set(ui::Field f, float value) {
    // The device re-checks every value; the keypad is not the only guard.
    if (!ui::in_range(f, value)) {
        logf("EVENT,%llu,rejected %s = %g (out of range)",
             static_cast<unsigned long long>(now_ms()), ui::spec(f).title,
             static_cast<double>(value));
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ui::Settings& s = shared_settings_;
        switch (f) {
            case ui::Field::Interval: s.interval_s = static_cast<int>(std::lround(value)); break;
            case ui::Field::Theta: s.theta_mv = value; break;
            case ui::Field::PulseWidth: s.pulse_us = static_cast<int>(std::lround(value)); break;
            case ui::Field::AlarmLimit: s.alarm_limit = value; break;
            case ui::Field::Brightness:
                s.brightness_pct = static_cast<int>(std::lround(value));
                return;  // too chatty to log while dragging
        }
    }
    logf("SET,%llu,%s,%g", static_cast<unsigned long long>(now_ms()), ui::spec(f).title,
         static_cast<double>(value));
}

void Device::set_volume(ui::Volume v) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        shared_settings_.volume = v;
    }
    logf("SET,%llu,Alarm volume,%s", static_cast<unsigned long long>(now_ms()), ui::name(v));
}

ui::Snapshot Device::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    ui::Snapshot s = published_;
    s.settings = shared_settings_;  // settings show at once, before the next step
    return s;
}

// ---- Device task ---------------------------------------------------------------

void Device::boot() {
    output_off();
    logf("EVENT,%llu,DEVICE_STIM build: resistive dummy loads on CN1 and a signal generator on "
         "the EMG inputs only. NEVER connect to a person.",
         static_cast<unsigned long long>(now_ms()));
    logf("EVENT,%llu,impedance not measured (ADR-0021); electrodes confirmed by the operator",
         static_cast<unsigned long long>(now_ms()));
    log_.line("CAL_HEADER,t_ms,ma,code,p2p_mv");
    log_.line("CAL_RESULT_HEADER,t_ms,status,i_cal_ma,code");
    log_.line("TRAIN_HEADER,t_ms,train,ma,code,width_us,t1_mv,t2_mv,t3_mv,t4_mv,count,ratio,"
              "missed,sps");
    publish();
}

unsigned Device::take_commands() {
    std::lock_guard<std::mutex> lock(mutex_);
    const unsigned c = pending_;
    pending_ = 0;
    settings_ = shared_settings_;
    return c;
}

bool Device::abort_requested() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return (pending_ & (kStop | kRecalibrate)) != 0;
}

void Device::step() {
    const unsigned c = take_commands();

    if ((c & kAcknowledge) && sm_.state() == State::Fault) {
        handle(Event::FaultAcknowledged);
        has_measurement_ = false;
    }
    if (c & kStop) {
        halt();
    }
    bool start = (c & kStart) != 0;
    if ((c & kRecalibrate) && sm_.state() != State::Fault) {
        halt();
        start = true;
    }
    if (start && sm_.state() == State::Idle) {
        begin();
    }
    if ((c & kConfirm) && sm_.state() == State::CheckElectrodes) {
        logf("EVENT,%llu,electrodes confirmed by the operator (not measured, ADR-0021)",
             static_cast<unsigned long long>(now_ms()));
        handle(Event::ElectrodesOk);
    }

    if (sm_.state() != State::Idle && sm_.state() != State::Fault && !health_ok()) {
        publish();
        return;
    }

    switch (sm_.state()) {
        case State::Calibrate:
            calibrate();
            break;
        case State::Ready:
            // next_train_us_ is when T1 is due; the train starts one lead
            // earlier so the amplitude is set before T1's baseline window.
            if (clock_.now_us() + std::uint64_t{cfg_.lead_ms} * 1000u >= next_train_us_) {
                run_train();
            }
            break;
        default:
            break;
    }
    publish();
}

void Device::handle(Event e, FaultCause cause) {
    const State before = sm_.state();
    const State after = sm_.handle(e, cause);
    if (after != before && !in_train(after)) {
        logf("STATE,%llu,%s", static_cast<unsigned long long>(now_ms()), state_name(after));
    }
}

void Device::begin() {
    if (stim_.faulted()) {
        fault(FaultCause::Stimulator, "stimulator has latched a fault; reboot to clear");
        return;
    }
    if (!emg_.live()) {
        fault(FaultCause::EmgHardware, "EMG is not running");
        return;
    }
    operating_ma_ = 0.0f;
    trains_ = 0;
    has_measurement_ = false;
    handle(Event::Start);  // Idle -> CheckElectrodes: waits for the operator
}

void Device::halt() {
    if (!output_off()) {
        fault(FaultCause::Stimulator, "output disable failed");
        return;
    }
    if (sm_.state() != State::Idle && sm_.state() != State::Fault) {
        handle(Event::Stop);
        has_measurement_ = false;
    }
}

bool Device::health_ok() {
    if (stim_.faulted()) {
        fault(FaultCause::Stimulator, "stimulator reported a fault");
        return false;
    }
    if (!emg_.live()) {
        fault(FaultCause::EmgHardware, "EMG stopped or stale");
        return false;
    }
    return true;
}

bool Device::output_off() { return stim_.enable_output(false); }

void Device::fault(FaultCause cause, const char* detail) {
    // Output first: OUTPUT_ENABLE low, then the pot to 0. If that fails the
    // stimulator latches its own fault; the cause recorded stays the first.
    const bool off = output_off();
    handle(Event::FaultRaised, cause);
    logf("FAULT,%llu,%s,%s%s", static_cast<unsigned long long>(now_ms()), cause_name(cause),
         detail, off ? "" : "; output disable FAILED");
    publish();
}

void Device::fail(Failure f) {
    switch (f) {
        case Failure::None: return;
        case Failure::Aborted:
            // Stop or Recalibrate is queued; step() applies it next.
            if (!output_off()) fault(FaultCause::Stimulator, "output disable failed");
            return;
        case Failure::Stimulator: fault(FaultCause::Stimulator, why_); return;
        case Failure::Emg: fault(FaultCause::EmgHardware, why_); return;
        case Failure::Internal: fault(FaultCause::Internal, why_); return;
    }
}

Device::Failure Device::sleep_until(std::uint64_t t_us) {
    const std::uint64_t poll_us = std::uint64_t{cfg_.health_poll_ms > 0 ? cfg_.health_poll_ms : 1} * 1000u;
    for (;;) {
        if (abort_requested()) return Failure::Aborted;
        // Checked inside every wait, not only between steps: calibration and
        // trains block here with the output enabled (Test 26: <= 10 ms).
        if (stim_.faulted()) {
            why_ = "stimulator reported a fault";
            return Failure::Stimulator;
        }
        if (!emg_.live()) {
            why_ = "EMG stopped or stale";
            return Failure::Emg;
        }
        const std::uint64_t now = clock_.now_us();
        if (now >= t_us) return Failure::None;
        clock_.sleep_until_us(t_us - now > poll_us ? now + poll_us : t_us);
    }
}

Device::Failure Device::fire_and_measure(std::uint32_t width_us, float* p2p_mv) {
    const float fs = emg_.sample_rate_hz();
    const std::size_t before = cmap::samples_before(fs);
    const std::size_t after = cmap::samples_after(fs);
    if (before == 0 || after == 0) {
        why_ = "no measured EMG sample rate";
        return Failure::Emg;
    }
    if (before + after > kMaxRecord) {
        why_ = "EMG sample rate too high for the record buffer";
        return Failure::Internal;
    }
    // The pulse's place in the EMG stream: the slot about to be written.
    const std::uint32_t at = emg_.sample_count();
    if (at < before) {
        why_ = "EMG has not yet recorded a baseline";
        return Failure::Emg;
    }
    const std::uint64_t fired_us = clock_.now_us();
    if (!stim_.fire_pulse(width_us)) {
        why_ = "pulse refused";
        return Failure::Stimulator;
    }

    // Read nothing until the response window has closed.
    Failure f = sleep_until(fired_us + std::uint64_t{cfg_.post_pulse_ms} * 1000u);
    if (f != Failure::None) return f;

    std::array<float, kMaxRecord> record{};
    const std::size_t n = before + after;
    const std::uint64_t deadline = clock_.now_us() + std::uint64_t{cfg_.window_grace_ms} * 1000u;
    for (;;) {
        const int got = emg_.copy(at - static_cast<std::uint32_t>(before), record.data(), n);
        if (got < 0) {
            why_ = "EMG stale or overwritten during the response window";
            return Failure::Emg;
        }
        if (static_cast<std::size_t>(got) >= n) break;
        if (clock_.now_us() >= deadline) {
            why_ = "EMG samples did not arrive for the response window";
            return Failure::Emg;
        }
        f = sleep_until(clock_.now_us() + 2000u);
        if (f != Failure::None) return f;
    }

    const cmap::Result r = cmap::measure(record.data(), n, before, fs, cfg_.front_end_gain);
    if (!r.valid) {
        why_ = cmap_why(r.status);
        return Failure::Emg;
    }
    *p2p_mv = r.p2p_mv;
    return Failure::None;
}

Device::Failure Device::pulse_once(float ma, float* p2p_mv) {
    std::uint8_t code = 0;
    if (!code_for_ma(table_, ma, &code)) {
        why_ = "current outside the measured table or above code 89";
        return Failure::Internal;
    }
    if (!safety::output_allowed(sm_.state())) {
        why_ = "output not allowed in this state";
        return Failure::Internal;
    }
    // Pot first, then output; then wait past the baseline window so the pot
    // write is not in it.
    if (!stim_.set_amplitude_ma(ma)) {
        why_ = "amplitude refused";
        return Failure::Stimulator;
    }
    if (!stim_.enable_output(true)) {
        why_ = "output enable refused";
        return Failure::Stimulator;
    }
    Failure f = sleep_until(clock_.now_us() + std::uint64_t{cfg_.lead_ms} * 1000u);
    if (f != Failure::None) return f;
    f = fire_and_measure(static_cast<std::uint32_t>(settings_.pulse_us), p2p_mv);
    if (f != Failure::None) return f;
    if (!output_off()) {
        why_ = "output disable failed";
        return Failure::Stimulator;
    }
    logf("CAL,%llu,%.2f,%u,%.4f", static_cast<unsigned long long>(now_ms()),
         static_cast<double>(ma), static_cast<unsigned>(code), static_cast<double>(*p2p_mv));
    return Failure::None;
}

float Device::calib_measure(float current_ma, void* ctx) {
    auto* c = static_cast<CalContext*>(ctx);
    if (c->failure != Failure::None) return kNan;
    float p2p = kNan;
    const Failure f = c->self->pulse_once(current_ma, &p2p);
    if (f != Failure::None) {
        c->failure = f;
        return kNan;  // calib::run stops at once with InvalidInput
    }
    return p2p;
}

void Device::calibrate() {
    publish();
    // cmap needs the measured sample rate, available a second after EMG start.
    const std::uint64_t deadline = clock_.now_us() + std::uint64_t{cfg_.rate_wait_ms} * 1000u;
    while (!(emg_.sample_rate_hz() > 0.0f)) {
        if (clock_.now_us() >= deadline) {
            fault(FaultCause::EmgHardware, "no measured EMG sample rate");
            return;
        }
        if (sleep_until(clock_.now_us() + 50000u) == Failure::Aborted) {
            fail(Failure::Aborted);
            return;
        }
    }

    calib::Config cc;
    cc.theta_mv = settings_.theta_mv;
    cc.delta_mv = cfg_.delta_mv;
    cc.i_start_ma = cfg_.ramp_start_ma;
    cc.i_step_ma = cfg_.ramp_step_ma;
    // The highest measured point, so a ×1.3 target above it fails rather
    // than being extrapolated (ADR-0024).
    cc.i_max_ma = table_max_ma(table_);
    cc.margin = cfg_.margin;
    cc.impedance_checked_by_operator = true;  // ADR-0021, ADR-0024

    CalContext ctx{this, Failure::None};
    const calib::Result r = calib::run(cc, kNan, nullptr, 0, &Device::calib_measure, &ctx);
    if (ctx.failure != Failure::None) {
        fail(ctx.failure);
        return;
    }
    if (!output_off()) {
        fault(FaultCause::Stimulator, "output disable failed");
        return;
    }
    std::uint8_t code = 0;
    const bool mapped = r.status == calib::Status::Ok && code_for_ma(table_, r.i_cal_ma, &code);
    logf("CAL_RESULT,%llu,%s,%.2f,%u", static_cast<unsigned long long>(now_ms()),
         calib_name(r.status), static_cast<double>(r.i_cal_ma), static_cast<unsigned>(code));

    switch (r.status) {
        case calib::Status::Ok:
            if (!mapped) {
                fault(FaultCause::Internal, "operating current outside the measured table");
                return;
            }
            operating_ma_ = r.i_cal_ma;
            handle(Event::CalibrationOk);
            next_train_us_ = clock_.now_us() + std::uint64_t{cfg_.first_train_ms} * 1000u;
            return;
        case calib::Status::NoResponse:
            fault(FaultCause::CalibrationNoResponse, "no response above theta up to the top of the ramp");
            return;
        case calib::Status::NoPlateau:
            fault(FaultCause::CalibrationNoPlateau, "responses never stopped growing");
            return;
        case calib::Status::TargetOutOfRange:
            fault(FaultCause::CalibrationNoPlateau,
                  "plateau found, but x1.3 is above the highest measured current (ADR-0019)");
            return;
        case calib::Status::InvalidInput:
            fault(FaultCause::Internal, "calibration configuration rejected");
            return;
        case calib::Status::BadImpedance:
            fault(FaultCause::Internal, "impedance gate reached despite operator check");
            return;
    }
}

void Device::run_train() {
    const float ma = operating_ma_;
    std::uint8_t code = 0;
    if (!code_for_ma(table_, ma, &code)) {
        fault(FaultCause::Internal, "operating current outside the measured table");
        return;
    }
    const std::uint32_t width = static_cast<std::uint32_t>(settings_.pulse_us);
    const float theta = settings_.theta_mv;
    const std::uint32_t missed_before = emg_.missed_total();

    handle(Event::Start);  // Ready -> StimT1
    publish();

    // Amplitude once, before the train; output only for the train.
    if (!safety::output_allowed(sm_.state())) {
        why_ = "output not allowed in this state";
        fail(Failure::Internal);
        return;
    }
    if (!stim_.set_amplitude_ma(ma)) {
        why_ = "amplitude refused";
        fail(Failure::Stimulator);
        return;
    }
    if (!stim_.enable_output(true)) {
        why_ = "output enable refused";
        fail(Failure::Stimulator);
        return;
    }
    // T1 on schedule, unless that leaves less than the lead after the pot write.
    const std::uint64_t t0 =
        std::max(next_train_us_, clock_.now_us() + std::uint64_t{cfg_.lead_ms} * 1000u);
    next_train_us_ = t0 + static_cast<std::uint64_t>(settings_.interval_s) * 1000000u;
    ++trains_;

    float amps[tof::kTwitchCount] = {};
    for (int k = 0; k < tof::kTwitchCount; ++k) {
        Failure f = sleep_until(t0 + static_cast<std::uint64_t>(k) * cfg_.stimulus_spacing_ms * 1000u);
        if (f == Failure::None && !safety::output_allowed(sm_.state())) {
            why_ = "output not allowed in this state";
            f = Failure::Internal;
        }
        if (f == Failure::None) f = fire_and_measure(width, &amps[k]);
        if (f == Failure::None && k == tof::kTwitchCount - 1 && !output_off()) {
            // Off before leaving StimT4: WaitForResponses does not allow output.
            why_ = "output disable failed";
            f = Failure::Stimulator;
        }
        if (f != Failure::None) {
            fail(f);
            return;
        }
        handle(Event::PulseComplete);
        publish();
    }

    handle(Event::ResponsesReady);
    tof_ = tof::compute(amps, theta);
    for (int i = 0; i < tof::kTwitchCount; ++i) amps_mv_[i] = amps[i];
    has_measurement_ = true;
    handle(Event::ComputeDone);
    publish();
    handle(Event::DisplayDone);

    char ratio[16];
    if (tof_.ratio_valid) {
        std::snprintf(ratio, sizeof ratio, "%.3f", static_cast<double>(tof_.ratio));
    } else {
        std::snprintf(ratio, sizeof ratio, "NA");
    }
    logf("TRAIN,%llu,%u,%.2f,%u,%u,%.4f,%.4f,%.4f,%.4f,%u,%s,%u,%.1f",
         static_cast<unsigned long long>(t0 / 1000u), static_cast<unsigned>(trains_),
         static_cast<double>(ma), static_cast<unsigned>(code), static_cast<unsigned>(width),
         static_cast<double>(amps[0]), static_cast<double>(amps[1]),
         static_cast<double>(amps[2]), static_cast<double>(amps[3]),
         static_cast<unsigned>(tof_.count), ratio,
         static_cast<unsigned>(emg_.missed_total() - missed_before),
         static_cast<double>(emg_.sample_rate_hz()));
}

// ---- Publishing ----------------------------------------------------------------

void Device::publish() {
    ui::Snapshot s;
    ui::MonitorInput& in = s.monitor;
    in.state = sm_.state();
    in.impedance_measured = false;           // ADR-0021
    in.electrodes_need_confirmation = true;  // shown in CheckElectrodes only
    in.has_measurement = has_measurement_;
    for (int i = 0; i < tof::kTwitchCount; ++i) in.amps_mv[i] = amps_mv_[i];
    in.tof = tof_;
    in.alarm_limit = settings_.alarm_limit;
    const std::uint64_t now = clock_.now_us();
    in.next_in_s = next_train_us_ > now
                       ? static_cast<int>((next_train_us_ - now + 999999u) / 1000000u)
                       : 0;
    s.impedance_ohm = 0.0f;  // never shown: nothing was measured
    s.operating_current_ma = operating_ma_;
    s.fault_cause = sm_.fault().cause();
    s.serial = cfg_.serial;
    s.firmware = cfg_.firmware;

    std::lock_guard<std::mutex> lock(mutex_);
    s.settings = shared_settings_;
    in.alarm_limit = shared_settings_.alarm_limit;
    published_ = s;
}

void Device::logf(const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    log_.line(buf);
}

}  // namespace device
