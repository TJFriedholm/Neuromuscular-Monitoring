// Tests for the combined device's controller (ADR-0024): start -> operator
// confirmation -> calibration -> monitoring, every fault cause, output only in
// allowed states, and the code-89 cap. Runs on a simulated clock against
// hal_mock's stimulator and a fake EMG stream with a simulated patient.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "hal_mock/cmap_source.hpp"
#include "hal_mock/mock_stimulator.hpp"
#include "nmt_device/amplitude.hpp"
#include "nmt_device/device.hpp"
#include "nmt_device/trace.hpp"
#include "ui/monitor_model.hpp"
#include "unity.h"

void setUp() {}
void tearDown() {}

namespace {

using safety::FaultCause;
using safety::State;

constexpr float kFs = 1952.0f;
constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
constexpr float kPi = 3.14159265f;

struct FakeClock final : device::IClock {
    std::uint64_t t = 5'000'000;  // 5 s after boot
    std::function<void(std::uint64_t)> on_sleep;
    std::uint64_t now_us() override { return t; }
    void sleep_until_us(std::uint64_t target) override {
        if (on_sleep) on_sleep(target);
        if (target > t) t = target;
    }
    void wake() override {}
};

struct CaptureLog final : device::ILog {
    std::vector<std::string> lines;
    void line(const char* text) override { lines.emplace_back(text); }
    int count(const char* prefix) const {
        return static_cast<int>(std::count_if(lines.begin(), lines.end(), [&](const std::string& l) {
            return l.rfind(prefix, 0) == 0;
        }));
    }
    std::string last(const char* prefix) const {
        for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
            if (it->rfind(prefix, 0) == 0) return *it;
        }
        return "";
    }
};

// The EMG stream: sample index follows the clock at kFs. Each pulse adds a
// stimulus artifact (clipped, so NaN, in the first ms) and a biphasic CMAP of
// the pulse's response amplitude centred 8 ms after it.
struct FakeEmg final : device::IEmgStream {
    explicit FakeEmg(FakeClock& c) : clock(c) {}
    FakeClock& clock;
    bool is_live = true;
    float rate = kFs;
    std::uint32_t missed = 0;
    struct Pulse {
        std::uint32_t index;
        float mv;
    };
    std::vector<Pulse> pulses;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> gaps;  // [first, last]
    std::vector<std::uint32_t> clipped;

    bool live() const override { return is_live; }
    std::uint32_t sample_count() const override {
        return static_cast<std::uint32_t>(static_cast<double>(clock.t) * kFs / 1e6);
    }
    float sample_rate_hz() const override { return is_live ? rate : 0.0f; }
    std::uint32_t missed_total() const override { return missed; }
    int copy(std::uint32_t first, float* out, std::size_t n) override {
        if (!is_live) return -1;
        const std::uint32_t end = sample_count();
        std::size_t got = 0;
        for (; got < n && first + got < end; ++got) out[got] = value(first + static_cast<std::uint32_t>(got));
        return static_cast<int>(got);
    }
    float value(std::uint32_t i) const {
        for (const auto& g : gaps)
            if (i >= g.first && i <= g.second) return kNan;
        for (std::uint32_t c : clipped)
            if (i == c) return 43.1f;
        float v = 0.0f;
        for (const Pulse& p : pulses) {
            if (i < p.index) continue;
            const float t_ms = static_cast<float>(i - p.index) * 1000.0f / kFs;
            if (t_ms < 1.0f) return kNan;  // artifact, clipped by the driver
            const float d = t_ms - 8.0f;
            if (d > -3.0f && d < 3.0f) v += 0.5f * p.mv * std::sin(kPi * d / 3.0f);
        }
        return v;
    }
};

// Records a pot code per write, like ShieldStimulator's code level.
struct RecordingCodeDriver final : device::ICodeStimulator {
    std::uint8_t code = 0;
    bool output = false;
    std::vector<std::uint8_t> written;
    std::vector<std::uint8_t> fired_codes;
    bool set_amplitude_code(std::uint8_t c) override {
        written.push_back(c);
        code = c;
        return true;
    }
    bool fire_pulse(std::uint32_t) override {
        if (!output) return false;
        fired_codes.push_back(code);
        return true;
    }
    bool enable_output(bool on) override {
        output = on;
        if (!on) code = 0;
        return true;
    }
    bool output_enabled() const override { return output; }
    bool faulted() const override { return false; }
};

// Wraps the stimulator under test: records what was asked and in which
// state, and makes the simulated patient respond to each pulse.
struct Observed final : hal::IStimulator {
    Observed(hal::IStimulator& s, FakeEmg& e, FakeClock& c) : inner(s), emg(e), clock(c) {}
    hal::IStimulator& inner;
    FakeEmg& emg;
    FakeClock& clock;
    hal_mock::CmapParams patient;
    std::function<State()> state;
    std::function<void(int)> before_fire;  // fire number, from 0

    struct Fire {
        std::uint64_t t_us;
        float ma;
        std::uint32_t width_us;
        State state;
    };
    std::vector<Fire> fires;
    std::vector<State> enabled_in;
    float ma = 0.0f;
    int in_session = 0;
    int attempts = 0;

    bool set_amplitude_ma(float m) override {
        const bool ok = inner.set_amplitude_ma(m);
        if (ok) ma = m;
        return ok;
    }
    bool fire_pulse(std::uint32_t width_us) override {
        if (before_fire) before_fire(attempts);
        ++attempts;
        const bool ok = inner.fire_pulse(width_us);
        if (ok) {
            fires.push_back(Fire{clock.t, ma, width_us, state()});
            const float t1 = hal_mock::response_at(patient, ma);
            emg.pulses.push_back(
                FakeEmg::Pulse{emg.sample_count(), t1 * std::pow(patient.fade, static_cast<float>(in_session))});
            ++in_session;
        }
        return ok;
    }
    bool enable_output(bool on) override {
        const bool ok = inner.enable_output(on);
        if (on && ok) {
            enabled_in.push_back(state());
            in_session = 0;
        }
        return ok;
    }
    bool output_enabled() const override { return inner.output_enabled(); }
    bool faulted() const override { return inner.faulted(); }
};

// Patient: T1 2 mV at full recruitment from 15 mA, fade 0.9 per twitch.
hal_mock::CmapParams patient() {
    hal_mock::CmapParams p;
    p.t1_amplitude_mv = 2.0f;
    p.supramaximal_ma = 15.0f;
    p.fade = 0.9f;
    return p;
}

struct Rig {
    explicit Rig(hal::IStimulator* inner_override = nullptr,
                 shield::AmplitudeTable t = device::measured_table())
        : table(std::move(t)),
          stim(inner_override ? *inner_override : mock, emg, clock),
          dev(stim, emg, clock, log, table) {
        stim.patient = patient();
        stim.state = [this] { return dev.state(); };
        dev.boot();
    }
    FakeClock clock;
    FakeEmg emg{clock};
    CaptureLog log;
    hal_mock::MockStimulator mock;
    shield::AmplitudeTable table;
    Observed stim;
    device::Device dev;

    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            dev.step();
            clock.t += 10'000;
        }
    }
    void start_and_confirm() {
        dev.start();
        step();
        dev.confirm_electrodes();
        step();
    }
    // Steps until `n` trains have been logged or the device leaves Ready.
    void run_trains(int n) {
        for (int i = 0; i < 100000 && log.count("TRAIN,") < n; ++i) {
            step();
            if (dev.state() == State::Fault || dev.state() == State::Idle) return;
        }
    }
    FaultCause cause() const { return dev.snapshot().fault_cause; }
};

void assert_output_safe(const Rig& r) {
    TEST_ASSERT_FALSE(r.mock.output_enabled());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, r.mock.amplitude_ma());
}

void assert_faulted(const Rig& r, FaultCause cause) {
    TEST_ASSERT_EQUAL(State::Fault, r.dev.state());
    TEST_ASSERT_EQUAL(cause, r.cause());
    assert_output_safe(r);
    TEST_ASSERT_EQUAL_INT(1, r.log.count("FAULT,"));
}

}  // namespace

// --- amplitude table and the code-89 cap (ADR-0022, ADR-0024) ---

static void test_table_reproduces_the_lab_codes() {
    const shield::AmplitudeTable t = device::measured_table();
    TEST_ASSERT_TRUE(t.valid());
    std::uint8_t c = 0;
    // Test 12 used codes 35, 64, 89 for 10, 20, 30 mA from this table.
    TEST_ASSERT_TRUE(device::code_for_ma(t, 10.0f, &c));
    TEST_ASSERT_EQUAL_UINT8(35, c);
    TEST_ASSERT_TRUE(device::code_for_ma(t, 20.0f, &c));
    TEST_ASSERT_EQUAL_UINT8(64, c);
    TEST_ASSERT_TRUE(device::code_for_ma(t, 29.86f, &c));
    TEST_ASSERT_EQUAL_UINT8(89, c);
    TEST_ASSERT_TRUE(device::code_for_ma(t, 0.0f, &c));
    TEST_ASSERT_EQUAL_UINT8(0, c);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 29.86f, device::table_max_ma(t));
}

static void test_table_never_extrapolates_or_exceeds_code_89() {
    const shield::AmplitudeTable t = device::measured_table();
    std::uint8_t c = 0;
    TEST_ASSERT_FALSE(device::code_for_ma(t, 29.87f, &c));  // above the top point
    TEST_ASSERT_FALSE(device::code_for_ma(t, 30.0f, &c));
    TEST_ASSERT_FALSE(device::code_for_ma(t, -0.1f, &c));
    TEST_ASSERT_FALSE(device::code_for_ma(t, kNan, &c));
    for (int i = 0; i <= 3000; ++i) {
        const float ma = static_cast<float>(i) / 100.0f;
        if (device::code_for_ma(t, ma, &c)) TEST_ASSERT_TRUE(c <= device::kMaxPulseCode);
    }
}

static void test_only_code_zero_is_unmeasured() {
    std::size_t n = 0;
    const device::TablePoint* p = device::table_points(&n);
    TEST_ASSERT_EQUAL_size_t(12, n);
    TEST_ASSERT_EQUAL_UINT8(0, p[0].code);
    TEST_ASSERT_FALSE(p[0].measured);
    for (std::size_t i = 1; i < n; ++i) TEST_ASSERT_TRUE(p[i].measured);
    TEST_ASSERT_EQUAL_UINT8(device::kMaxPulseCode, p[n - 1].code);
}

static void test_cap_holds_even_with_a_table_that_goes_higher() {
    // A table reaching code 120 must still never put more than 89 on the pot.
    const shield::AmplitudeTable high({{0.0f, 0}, {40.0f, 120}});
    std::uint8_t c = 0;
    TEST_ASSERT_TRUE(device::code_for_ma(high, 25.0f, &c));
    TEST_ASSERT_EQUAL_UINT8(75, c);
    TEST_ASSERT_FALSE(device::code_for_ma(high, 30.0f, &c));  // code 90

    RecordingCodeDriver drv;
    device::CappedStimulator s(drv, high);
    TEST_ASSERT_FALSE(s.set_amplitude_ma(30.0f));
    TEST_ASSERT_TRUE(drv.written.empty());
    TEST_ASSERT_TRUE(s.set_amplitude_ma(25.0f));
    TEST_ASSERT_EQUAL_UINT8(75, drv.written.back());
    TEST_ASSERT_TRUE(s.enable_output(false));
    TEST_ASSERT_EQUAL_UINT8(0, s.code());
}

static void test_full_run_never_writes_a_code_above_89() {
    RecordingCodeDriver drv;
    device::CappedStimulator capped(drv, device::measured_table());
    Rig r(&capped);
    r.stim.patient.supramaximal_ma = 16.0f;  // plateau at 20 mA: 26 mA, code 79
    r.stim.patient.t1_amplitude_mv = 2.0f;
    r.start_and_confirm();
    r.run_trains(3);
    TEST_ASSERT_FALSE(drv.written.empty());
    TEST_ASSERT_FALSE(drv.fired_codes.empty());
    for (std::uint8_t c : drv.written) TEST_ASSERT_TRUE(c <= device::kMaxPulseCode);
    for (std::uint8_t c : drv.fired_codes) TEST_ASSERT_TRUE(c <= device::kMaxPulseCode);
    TEST_ASSERT_EQUAL_INT(3, r.log.count("TRAIN,"));
    TEST_ASSERT_EQUAL_UINT8(79, drv.fired_codes.back());
    TEST_ASSERT_FALSE(drv.output);
}

// --- start, operator confirmation, calibration, monitoring ---

static void test_boot_is_idle_with_output_disabled_and_logs_the_warning() {
    Rig r;
    TEST_ASSERT_EQUAL(State::Idle, r.dev.state());
    assert_output_safe(r);
    bool warned = false;
    for (const auto& l : r.log.lines) warned |= l.find("NEVER connect to a person") != std::string::npos;
    TEST_ASSERT_TRUE(warned);
    TEST_ASSERT_EQUAL_INT(1, r.log.count("TRAIN_HEADER,"));
}

static void test_snapshot_says_impedance_is_not_measured() {
    Rig r;
    const ui::Snapshot s = r.dev.snapshot();
    TEST_ASSERT_FALSE(s.monitor.impedance_measured);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, s.impedance_ohm);
    TEST_ASSERT_EQUAL_STRING("Electrodes: not measured", ui::present(s.monitor).electrodes);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.30f, s.settings.theta_mv);  // ADR-0023
    TEST_ASSERT_EQUAL_INT(250, s.settings.pulse_us);
}

static void test_check_electrodes_waits_for_the_operator() {
    Rig r;
    r.dev.start();
    r.step(500);  // 5 s
    TEST_ASSERT_EQUAL(State::CheckElectrodes, r.dev.state());
    TEST_ASSERT_TRUE(ui::present(r.dev.snapshot().monitor).show_confirm_electrodes);
    TEST_ASSERT_TRUE(r.stim.fires.empty());
    assert_output_safe(r);
    r.dev.confirm_electrodes();
    r.step();
    TEST_ASSERT_EQUAL(State::Ready, r.dev.state());
}

static void test_confirmation_outside_check_electrodes_is_ignored() {
    Rig r;
    r.dev.confirm_electrodes();
    r.step(10);
    TEST_ASSERT_EQUAL(State::Idle, r.dev.state());
    TEST_ASSERT_TRUE(r.stim.fires.empty());
}

static void test_calibration_finds_the_plateau_with_one_pulse_per_level() {
    Rig r;
    r.start_and_confirm();
    TEST_ASSERT_EQUAL(State::Ready, r.dev.state());
    // Ramp 8, 11, 14, 17 mA; the response stops growing at 17 (full from 15).
    TEST_ASSERT_EQUAL_size_t(4, r.stim.fires.size());
    const float expected[] = {8.0f, 11.0f, 14.0f, 17.0f};
    for (int i = 0; i < 4; ++i) {
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, expected[i], r.stim.fires[i].ma);
        TEST_ASSERT_EQUAL_UINT32(250, r.stim.fires[i].width_us);
        TEST_ASSERT_EQUAL(State::Calibrate, r.stim.fires[i].state);
    }
    TEST_ASSERT_EQUAL_size_t(4, r.stim.enabled_in.size());  // enabled per pulse
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.3f * 17.0f, r.dev.operating_current_ma());
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.3f * 17.0f, r.dev.snapshot().operating_current_ma);
    TEST_ASSERT_EQUAL_INT(4, r.log.count("CAL,"));
    TEST_ASSERT_TRUE(r.log.last("CAL_RESULT,").find(",Ok,") != std::string::npos);
    assert_output_safe(r);
}

static void test_monitoring_runs_trains_at_2_hz_and_computes_tof() {
    Rig r;
    r.start_and_confirm();
    const std::size_t cal = r.stim.fires.size();
    r.run_trains(2);
    TEST_ASSERT_EQUAL_INT(2, r.log.count("TRAIN,"));
    TEST_ASSERT_EQUAL_size_t(cal + 8, r.stim.fires.size());
    for (int k = 1; k < 4; ++k) {
        TEST_ASSERT_EQUAL_UINT64(500'000, r.stim.fires[cal + k].t_us - r.stim.fires[cal + k - 1].t_us);
    }
    // Interval 10 s, start to start.
    TEST_ASSERT_EQUAL_UINT64(10'000'000, r.stim.fires[cal + 4].t_us - r.stim.fires[cal].t_us);
    for (std::size_t i = cal; i < r.stim.fires.size(); ++i) {
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 22.1f, r.stim.fires[i].ma);
    }
    const ui::Snapshot s = r.dev.snapshot();
    TEST_ASSERT_TRUE(s.monitor.has_measurement);
    TEST_ASSERT_EQUAL_UINT8(4, s.monitor.tof.count);
    TEST_ASSERT_TRUE(s.monitor.tof.ratio_valid);
    TEST_ASSERT_FLOAT_WITHIN(0.03f, 0.729f, s.monitor.tof.ratio);  // 0.9^3
    TEST_ASSERT_FLOAT_WITHIN(0.06f, 2.0f, s.monitor.amps_mv[0]);
    TEST_ASSERT_EQUAL(State::Ready, r.dev.state());
    assert_output_safe(r);
}

static void test_train_log_line_has_time_code_amplitudes_count_ratio_missed() {
    Rig r;
    r.start_and_confirm();
    r.emg.missed = 7;
    r.run_trains(1);
    const std::string l = r.log.last("TRAIN,");
    // TRAIN,t_ms,train,ma,code,width_us,t1..t4,count,ratio,missed,sps
    std::vector<std::string> f;
    std::size_t at = 0;
    for (std::size_t c; (c = l.find(',', at)) != std::string::npos; at = c + 1) f.push_back(l.substr(at, c - at));
    f.push_back(l.substr(at));
    TEST_ASSERT_EQUAL_size_t(14, f.size());
    TEST_ASSERT_EQUAL_STRING("1", f[2].c_str());
    TEST_ASSERT_EQUAL_STRING("22.10", f[3].c_str());
    std::uint8_t code = 0;
    device::code_for_ma(device::measured_table(), 22.1f, &code);
    TEST_ASSERT_EQUAL_STRING(std::to_string(code).c_str(), f[4].c_str());
    TEST_ASSERT_EQUAL_STRING("250", f[5].c_str());
    TEST_ASSERT_EQUAL_STRING("4", f[10].c_str());
    TEST_ASSERT_EQUAL_STRING("0", f[12].c_str());  // no new misses during the train
}

static void test_output_is_enabled_only_in_allowed_states() {
    Rig r;
    r.start_and_confirm();
    for (int i = 0; i < 3000 && r.log.count("TRAIN,") < 3; ++i) {
        r.step();
        // Between steps, the device is never stimulating.
        TEST_ASSERT_FALSE(r.mock.output_enabled());
    }
    TEST_ASSERT_EQUAL_INT(3, r.log.count("TRAIN,"));
    for (const auto& f : r.stim.fires) TEST_ASSERT_TRUE(safety::output_allowed(f.state));
    for (State s : r.stim.enabled_in) TEST_ASSERT_TRUE(safety::output_allowed(s));
}

static void test_stop_during_a_train_disables_output_and_returns_to_idle() {
    Rig r;
    r.start_and_confirm();
    const std::size_t cal = r.stim.fires.size();
    r.stim.before_fire = [&](int n) {
        if (n == static_cast<int>(cal) + 1) r.dev.stop();  // as T2 fires
    };
    r.run_trains(1);
    r.step();
    TEST_ASSERT_EQUAL(State::Idle, r.dev.state());
    TEST_ASSERT_EQUAL_size_t(cal + 2, r.stim.fires.size());
    assert_output_safe(r);
    TEST_ASSERT_EQUAL_INT(0, r.log.count("FAULT,"));
}

static void test_recalibrate_needs_the_operator_again() {
    Rig r;
    r.start_and_confirm();
    r.dev.recalibrate();
    r.step();
    TEST_ASSERT_EQUAL(State::CheckElectrodes, r.dev.state());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, r.dev.operating_current_ma());
}

static void test_settings_are_rechecked_by_the_device() {
    Rig r;
    r.dev.set(ui::Field::Theta, 0.45f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.45f, r.dev.snapshot().settings.theta_mv);
    r.dev.set(ui::Field::Theta, 5.0f);  // outside 0.02-0.60
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.45f, r.dev.snapshot().settings.theta_mv);
    r.dev.set(ui::Field::PulseWidth, 350.0f);
    TEST_ASSERT_EQUAL_INT(250, r.dev.snapshot().settings.pulse_us);
}

// --- faults: each latches, output disabled, pot at 0 ---

static void test_stimulator_fault_while_monitoring() {
    Rig r;
    r.start_and_confirm();
    r.mock.set_faulted(true);
    r.step();
    assert_faulted(r, FaultCause::Stimulator);
}

static void test_pulse_refused_mid_train_is_a_stimulator_fault() {
    Rig r;
    r.start_and_confirm();
    const int cal = static_cast<int>(r.stim.fires.size());
    r.stim.before_fire = [&](int n) {
        if (n == cal + 2) r.mock.set_faulted(true);
    };
    r.run_trains(1);
    assert_faulted(r, FaultCause::Stimulator);
}

// Test 26: a fault arriving between T1 and T2 must disable the output within
// 10 ms, not at the next pulse 500 ms later (Config::health_poll_ms).
static std::uint64_t fault_ms(const Rig& r) {
    const std::string l = r.log.last("FAULT,");
    return std::stoull(l.substr(6, l.find(',', 6) - 6));
}

template <typename Inject>
static void inject_100_ms_after_t1(Rig& r, Inject inject, std::uint64_t& injected_us) {
    r.start_and_confirm();
    const int cal = static_cast<int>(r.stim.fires.size());
    std::uint64_t t1 = 0;
    r.stim.before_fire = [&](int n) {
        if (n == cal) t1 = r.clock.t;
    };
    r.clock.on_sleep = [&](std::uint64_t) {
        if (t1 != 0 && injected_us == 0 && r.clock.t >= t1 + 100'000) {
            injected_us = r.clock.t;
            inject();
        }
    };
    r.run_trains(1);
    r.clock.on_sleep = nullptr;
}

static void test_stimulator_fault_between_pulses_disables_output_within_10_ms() {
    Rig r;
    std::uint64_t injected = 0;
    inject_100_ms_after_t1(r, [&] { r.mock.set_faulted(true); }, injected);
    TEST_ASSERT_NOT_EQUAL(0, injected);
    assert_faulted(r, FaultCause::Stimulator);
    TEST_ASSERT_LESS_OR_EQUAL_UINT64(injected / 1000 + 10, fault_ms(r));
    for (const auto& f : r.stim.fires) TEST_ASSERT_TRUE(f.t_us < injected);  // no T2
}

static void test_emg_loss_between_pulses_disables_output_within_10_ms() {
    Rig r;
    std::uint64_t injected = 0;
    inject_100_ms_after_t1(r, [&] { r.emg.is_live = false; }, injected);
    TEST_ASSERT_NOT_EQUAL(0, injected);
    assert_faulted(r, FaultCause::EmgHardware);
    TEST_ASSERT_LESS_OR_EQUAL_UINT64(injected / 1000 + 10, fault_ms(r));
}

static void test_stimulator_latched_before_start() {
    Rig r;
    r.mock.set_faulted(true);
    r.dev.start();
    r.step();
    assert_faulted(r, FaultCause::Stimulator);
    TEST_ASSERT_TRUE(r.stim.fires.empty());
}

static void test_emg_not_running_at_start() {
    Rig r;
    r.emg.is_live = false;
    r.dev.start();
    r.step();
    assert_faulted(r, FaultCause::EmgHardware);
}

static void test_emg_stops_while_waiting_between_trains() {
    Rig r;
    r.start_and_confirm();
    r.emg.is_live = false;
    r.step();
    assert_faulted(r, FaultCause::EmgHardware);
}

static void test_missing_sample_in_a_response_window() {
    Rig r;
    r.start_and_confirm();
    const int cal = static_cast<int>(r.stim.fires.size());
    r.stim.before_fire = [&](int n) {
        if (n == cal + 1) {
            const std::uint32_t i = r.emg.sample_count() + 15;  // about 7.7 ms after T2
            r.emg.gaps.push_back({i, i});
        }
    };
    r.run_trains(1);
    assert_faulted(r, FaultCause::EmgHardware);
    TEST_ASSERT_TRUE(r.log.last("FAULT,").find("missing") != std::string::npos);
}

static void test_emg_goes_stale_during_a_train() {
    Rig r;
    r.start_and_confirm();
    const int cal = static_cast<int>(r.stim.fires.size());
    r.stim.before_fire = [&](int n) {
        if (n == cal + 3) r.emg.is_live = false;
    };
    r.run_trains(1);
    assert_faulted(r, FaultCause::EmgHardware);
}

static void test_clipped_response_window() {
    Rig r;
    r.start_and_confirm();
    const int cal = static_cast<int>(r.stim.fires.size());
    r.stim.before_fire = [&](int n) {
        if (n == cal) r.emg.clipped.push_back(r.emg.sample_count() + 20);
    };
    r.run_trains(1);
    assert_faulted(r, FaultCause::EmgHardware);
}

static void test_missing_sample_during_calibration_is_emg_not_internal() {
    Rig r;
    r.stim.before_fire = [&](int n) {
        if (n == 1) r.emg.gaps.push_back({r.emg.sample_count() + 10, r.emg.sample_count() + 12});
    };
    r.start_and_confirm();
    assert_faulted(r, FaultCause::EmgHardware);
    TEST_ASSERT_EQUAL_size_t(2, r.stim.fires.size());
}

static void test_no_measured_sample_rate() {
    Rig r;
    r.emg.rate = 0.0f;
    r.dev.start();
    r.step();
    r.dev.confirm_electrodes();
    r.step();
    assert_faulted(r, FaultCause::EmgHardware);
    TEST_ASSERT_TRUE(r.stim.fires.empty());
}

static void test_calibration_no_response() {
    Rig r;
    r.stim.patient.t1_amplitude_mv = 0.0f;  // dummy load, no generator
    r.start_and_confirm();
    assert_faulted(r, FaultCause::CalibrationNoResponse);
    // Every ramp point, 8 to 29 mA, one pulse each.
    TEST_ASSERT_EQUAL_size_t(8, r.stim.fires.size());
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 29.0f, r.stim.fires.back().ma);
}

static void test_calibration_no_plateau() {
    Rig r;
    r.stim.patient.t1_amplitude_mv = 10.0f;
    r.stim.patient.supramaximal_ma = 60.0f;  // still growing at 29 mA
    r.start_and_confirm();
    assert_faulted(r, FaultCause::CalibrationNoPlateau);
}

static void test_calibration_target_above_the_table_is_no_plateau() {
    // Plateau at 29 mA: x1.3 is far above 29.86 mA. ADR-0019: fail, never
    // clamp.
    Rig r;
    r.stim.patient.t1_amplitude_mv = 4.0f;
    r.stim.patient.supramaximal_ma = 25.0f;
    r.start_and_confirm();
    assert_faulted(r, FaultCause::CalibrationNoPlateau);
    TEST_ASSERT_TRUE(r.log.last("CAL_RESULT,").find("TargetOutOfRange") != std::string::npos);
    for (const auto& f : r.stim.fires) TEST_ASSERT_TRUE(f.ma <= 29.86f);
}

static void test_no_usable_table_is_internal_and_never_pulses() {
    Rig r(nullptr, shield::AmplitudeTable{});
    r.start_and_confirm();
    assert_faulted(r, FaultCause::Internal);
    TEST_ASSERT_TRUE(r.stim.fires.empty());
}

static void test_fault_latches_until_acknowledged() {
    Rig r;
    r.emg.is_live = false;
    r.dev.start();
    r.step();
    r.emg.is_live = true;
    r.dev.stop();
    r.dev.start();
    r.step(5);
    TEST_ASSERT_EQUAL(State::Fault, r.dev.state());
    r.dev.acknowledge_fault();
    r.step();
    TEST_ASSERT_EQUAL(State::Idle, r.dev.state());
    TEST_ASSERT_EQUAL(FaultCause::None, r.cause());
    assert_output_safe(r);
    r.start_and_confirm();
    TEST_ASSERT_EQUAL(State::Ready, r.dev.state());
}

// --- trace ---

static void test_trace_keeps_peaks_and_drops_gaps() {
    std::vector<float> mv(640, 0.0f);
    mv[5] = -1.5f;
    mv[6] = 0.7f;
    mv[100] = kNan;
    std::int32_t out[320];
    device::decimate_trace(mv.data(), mv.size(), out, 320);
    TEST_ASSERT_EQUAL_INT32(-1500, out[2]);
    TEST_ASSERT_EQUAL_INT32(700, out[3]);
    TEST_ASSERT_EQUAL_INT32(0, out[50]);
    device::decimate_trace(nullptr, 0, out, 320);
    TEST_ASSERT_EQUAL_INT32(0, out[0]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_table_reproduces_the_lab_codes);
    RUN_TEST(test_table_never_extrapolates_or_exceeds_code_89);
    RUN_TEST(test_only_code_zero_is_unmeasured);
    RUN_TEST(test_cap_holds_even_with_a_table_that_goes_higher);
    RUN_TEST(test_full_run_never_writes_a_code_above_89);
    RUN_TEST(test_boot_is_idle_with_output_disabled_and_logs_the_warning);
    RUN_TEST(test_snapshot_says_impedance_is_not_measured);
    RUN_TEST(test_check_electrodes_waits_for_the_operator);
    RUN_TEST(test_confirmation_outside_check_electrodes_is_ignored);
    RUN_TEST(test_calibration_finds_the_plateau_with_one_pulse_per_level);
    RUN_TEST(test_monitoring_runs_trains_at_2_hz_and_computes_tof);
    RUN_TEST(test_train_log_line_has_time_code_amplitudes_count_ratio_missed);
    RUN_TEST(test_output_is_enabled_only_in_allowed_states);
    RUN_TEST(test_stop_during_a_train_disables_output_and_returns_to_idle);
    RUN_TEST(test_recalibrate_needs_the_operator_again);
    RUN_TEST(test_settings_are_rechecked_by_the_device);
    RUN_TEST(test_stimulator_fault_while_monitoring);
    RUN_TEST(test_pulse_refused_mid_train_is_a_stimulator_fault);
    RUN_TEST(test_stimulator_fault_between_pulses_disables_output_within_10_ms);
    RUN_TEST(test_emg_loss_between_pulses_disables_output_within_10_ms);
    RUN_TEST(test_stimulator_latched_before_start);
    RUN_TEST(test_emg_not_running_at_start);
    RUN_TEST(test_emg_stops_while_waiting_between_trains);
    RUN_TEST(test_missing_sample_in_a_response_window);
    RUN_TEST(test_emg_goes_stale_during_a_train);
    RUN_TEST(test_clipped_response_window);
    RUN_TEST(test_missing_sample_during_calibration_is_emg_not_internal);
    RUN_TEST(test_no_measured_sample_rate);
    RUN_TEST(test_calibration_no_response);
    RUN_TEST(test_calibration_no_plateau);
    RUN_TEST(test_calibration_target_above_the_table_is_no_plateau);
    RUN_TEST(test_no_usable_table_is_internal_and_never_pulses);
    RUN_TEST(test_fault_latches_until_acknowledged);
    RUN_TEST(test_trace_keeps_peaks_and_drops_gaps);
    return UNITY_END();
}
