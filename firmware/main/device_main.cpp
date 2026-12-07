// Firmware entry point: DEVICE_STIM build (ADR-0024).
//
//   RESISTIVE DUMMY LOADS ON CN1 AND A SIGNAL GENERATOR ON THE EMG INPUTS
//   ONLY. NEVER CONNECTED TO A PERSON.
//
// The real UI (ui::App) and the real core logic (calib, tof, safety, inside
// device::Device), driving the shield's real stimulator and EMG. This file is
// only glue: it creates the drivers, adapts them to the device's interfaces,
// and runs two tasks.
//
// Who runs what (embedded note):
//   - "emg" task (ShieldEmg, core 0, high priority): polls the ADC every
//     400 us. The only reader of the ADC. Its timer and I2C interrupts are
//     on core 0 too; the LVGL task is pinned to core 1, away from them.
//   - "device" task (core 0): device::Device::step() in a loop. Calibration
//     and trains block inside it. The only writer of the pot and the only
//     caller of the pulse one-shot. Subscribed to the task watchdog.
//   - LVGL task (esp_lvgl_adapter): draws the UI and reads touch. Button
//     presses call the device's ui::Controller methods, which only queue a
//     command; the frame timer reads the device's published snapshot.
//
// Serial keys (idf.py monitor): S status, W arm the watchdog test (Test 28),
// R five 10 s EMG windows and M the conversion marker on GPIO22, both for
// Test 20 (docs/TEST20_SAMPLING_RATE.md); 1, 2, 3 arm a Test 26 fault
// injection (marker on GPIO21) and L toggles the Test 27 UI load
// (docs/DEVICE_STIM.md). Test hooks only: they act at the driver interfaces,
// never on the core logic, and none of them can turn the output on.

#include <atomic>
#include <cinttypes>
#include <cstring>
#include <cstdint>
#include <cstdio>

#include "bsp/display.h"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nmt_board/controls.hpp"
#include "nmt_device/amplitude.hpp"
#include "nmt_device/device.hpp"
#include "nmt_device/emg_window.hpp"
#include "nmt_device/rolling_trace.hpp"
#include "nmt_device/trace.hpp"
#include "shield/ad5241.hpp"
#include "shield/ads122c04.hpp"
#include "shield/board.hpp"
#include "shield/pulse_generator.hpp"
#include "shield/shield_emg.hpp"
#include "shield/shield_stimulator.hpp"
#include "ui/app.hpp"

namespace {

static_assert(CONFIG_BSP_I2C_NUM == shield::kBoardI2cPort,
              "BSP must keep I2C port 1; the shield owns port 0");

const char* const kTag = "nmt_device";

constexpr std::uint32_t kFramePeriodMs = 33;  // the panel's 30 Hz (ADR-0007)
constexpr std::uint32_t kTraceEveryFrames = 3;
constexpr std::uint32_t kStepPeriodUs = 10000;
constexpr uart_port_t kConsoleUart = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);

// ---- Adapters -------------------------------------------------------------------

// ---- Test 26 fault injection ----------------------------------------------------
//
// A key arms one injection; it fires kInjectAfterT1Us after the next T1, so it
// always lands mid-train with the output enabled. GPIO21 goes high at the
// injection instant (scope it against STIM_OUTPUT_ENABLE, header pin 37) and
// low once the device has left Fault. Injections act at the driver interfaces
// the device reads, so the device's own detection and shutdown are what is
// measured:
//   1 stimulator fault   the stimulator reports a latched fault (as its pulse
//                        timeout or pot readback check would); reboot clears
//   2 EMG data missing   the EMG stream reports no data for kEmgGapUs
//                        (150 ms, the plan's > 100 ms), then data returns
//   3 control bus error  the pot's I2C reports an error and the stimulator
//                        latches, as ShieldStimulator does on a failed write;
//                        reboot clears
// The HV fault of the plan cannot be injected: the shield has no HV fault
// signal and the +80 V rail cannot be switched (ADR-0011).
enum Inject : int { kInjectNone = 0, kInjectStim = 1, kInjectEmg = 2, kInjectBus = 3 };
constexpr std::uint64_t kInjectAfterT1Us = 100000;
constexpr std::int64_t kEmgGapUs = 150000;
constexpr gpio_num_t kInjectMarkerGpio = GPIO_NUM_21;
std::atomic<int> g_inject_armed{kInjectNone};
std::atomic<int> g_stim_injected{kInjectNone};  // 1 or 3 once fired; latched
std::atomic<std::int64_t> g_emg_gap_until_us{0};
std::atomic<bool> g_inject_marker_high{false};
std::atomic<std::int64_t> g_injected_at_us{0};
esp_timer_handle_t g_inject_timer = nullptr;
bool g_inject_ready = false;

const char* inject_name(int k) {
    switch (k) {
        case kInjectStim: return "stimulator_fault";
        case kInjectEmg: return "emg_data_missing_150ms";
        case kInjectBus: return "control_bus_error";
        default: return "none";
    }
}

// esp_timer task: the injection instant.
void inject_now(void*) {
    const int k = g_inject_armed.exchange(kInjectNone);
    if (k == kInjectNone) return;
    gpio_set_level(kInjectMarkerGpio, 1);
    const std::int64_t t = esp_timer_get_time();
    if (k == kInjectEmg) {
        g_emg_gap_until_us = t + kEmgGapUs;
    } else {
        g_stim_injected = k;
    }
    g_inject_marker_high = true;
    g_injected_at_us = t;
    std::printf("INJECT,%lld,%s\n", static_cast<long long>(t / 1000), inject_name(k));
}

bool emg_gap_active() { return esp_timer_get_time() < g_emg_gap_until_us.load(); }

// ShieldStimulator at the pot-code level, for device::CappedStimulator, with
// the Test 26 stimulator and bus injections. Turning the output off always
// reaches the real driver.
class ShieldCodeDriver final : public device::ICodeStimulator {
  public:
    explicit ShieldCodeDriver(shield::ShieldStimulator& s) : s_(s) {}
    bool set_amplitude_code(std::uint8_t code) override {
        return injected() ? false : s_.set_amplitude_code(code);
    }
    bool fire_pulse(std::uint32_t width_us) override;
    bool enable_output(bool on) override {
        if (on && injected()) return false;
        return s_.enable_output(on);
    }
    bool output_enabled() const override { return s_.output_enabled(); }
    bool faulted() const override { return injected() || s_.faulted(); }

  private:
    static bool injected() { return g_stim_injected.load() != kInjectNone; }
    shield::ShieldStimulator& s_;
};

// ShieldEmg as a numbered sample stream. copy() is called from the device
// task only, so one buffer serves.
class ShieldEmgStream final : public device::IEmgStream {
  public:
    explicit ShieldEmgStream(shield::ShieldEmg& e) : e_(e) {}
    bool live() const override { return e_.running() && !emg_gap_active(); }
    std::uint32_t sample_count() const override { return e_.sample_count(); }
    float sample_rate_hz() const override { return e_.sample_rate_hz(); }
    std::uint32_t missed_total() const override { return e_.stats().missed; }
    int copy(std::uint32_t first, float* out, std::size_t n) override {
        if (n > kBuffer || emg_gap_active()) return -1;
        std::uint32_t cursor = first;
        std::size_t copied = 0;
        std::int64_t through_us = 0;
        if (!e_.copy_since(cursor, buf_, n, copied, through_us)) return -1;
        for (std::size_t i = 0; i < copied; ++i) out[i] = buf_[i].mv;
        return static_cast<int>(copied);
    }

  private:
    static constexpr std::size_t kBuffer = 256;
    shield::ShieldEmg& e_;
    shield::EmgTimedSample buf_[kBuffer];
};

// Set by the W key: the next time the device task waits with output enabled,
// it spins forever instead, so the task watchdog must reset the chip.
std::atomic<bool> g_hang_armed{false};
hal::IStimulator* g_hal_stim = nullptr;

// esp_timer one-shots wake the device task, so sleeps end on the microsecond
// timer, not the 1 ms scheduler tick. Feeds the task watchdog.
class EspClock final : public device::IClock {
  public:
    bool init(TaskHandle_t task) {
        task_ = task;
        esp_timer_create_args_t a{};
        a.callback = &EspClock::on_timer;
        a.arg = this;
        a.dispatch_method = ESP_TIMER_TASK;
        a.name = "device_sleep";
        return esp_timer_create(&a, &timer_) == ESP_OK;
    }
    std::uint64_t now_us() override { return static_cast<std::uint64_t>(esp_timer_get_time()); }
    void sleep_until_us(std::uint64_t t_us) override {
        esp_task_wdt_reset();
        if (g_hang_armed.load() && g_hal_stim != nullptr && g_hal_stim->output_enabled()) {
            std::printf("WATCHDOG TEST: device task hanging with output enabled\n");
            for (;;) {
                // Deliberately never yields or feeds the watchdog.
            }
        }
        const std::uint64_t now = now_us();
        if (t_us <= now) return;
        const std::uint64_t d = t_us - now;
        esp_timer_stop(timer_);  // ESP_ERR_INVALID_STATE when not running: fine
        if (esp_timer_start_once(timer_, d) != ESP_OK) {
            vTaskDelay(1);
            return;
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(d / 1000u + 20u));
        esp_task_wdt_reset();
    }
    void wake() override {
        if (task_ != nullptr) xTaskNotifyGive(task_);
    }

  private:
    static void on_timer(void* arg) {
        auto* self = static_cast<EspClock*>(arg);
        if (self->task_ != nullptr) xTaskNotifyGive(self->task_);
    }
    TaskHandle_t task_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
};

class SerialLog final : public device::ILog {
  public:
    void line(const char* text) override { std::printf("%s\n", text); }
};

// ---- Globals (created once in app_main, never destroyed) ----------------------

shield::PulseGenerator* g_pulse = nullptr;
shield::Ads122c04* g_adc = nullptr;
shield::Ad5241* g_pot = nullptr;
shield::ShieldStimulator* g_stim = nullptr;
shield::ShieldEmg* g_emg = nullptr;
ShieldCodeDriver* g_code_driver = nullptr;
device::CappedStimulator* g_capped = nullptr;
ShieldEmgStream* g_stream = nullptr;
shield::AmplitudeTable* g_table = nullptr;
EspClock g_clock;
SerialLog g_log;
device::Device* g_device = nullptr;
ui::App g_app;
int g_brightness_pct = -1;
char g_firmware[48] = "device-stim";

bool ShieldCodeDriver::fire_pulse(std::uint32_t width_us) {
    if (injected()) return false;
    const bool ok = s_.fire_pulse(width_us);
    // T1 of a train: the snapshot is published in StimT1 before T1 fires.
    if (ok && g_inject_armed.load() != kInjectNone && g_device != nullptr &&
        g_device->snapshot().monitor.state == safety::State::StimT1) {
        esp_timer_stop(g_inject_timer);
        esp_timer_start_once(g_inject_timer, kInjectAfterT1Us);
    }
    return ok;
}

const char* reset_reason_name(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "power-on";
        case ESP_RST_EXT: return "external pin";
        case ESP_RST_SW: return "software";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INTERRUPT WATCHDOG";
        case ESP_RST_TASK_WDT: return "TASK WATCHDOG";
        case ESP_RST_WDT: return "WATCHDOG";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_USB: return "USB";
        default: return "other";
    }
}

void print_status() {
    const shield::EmgStats s = g_emg->stats();
    std::printf("STATUS,state=%d,stim_faulted=%d,output=%d,code=%u,emg_live=%d,sps=%.1f,"
                "fresh=%" PRIu32 ",missed=%" PRIu32 ",clipped=%" PRIu32 ",bus_errors=%" PRIu32
                ",avdd=%.3f\n",
                static_cast<int>(g_device->snapshot().monitor.state), g_stim->faulted() ? 1 : 0,
                g_stim->output_enabled() ? 1 : 0, static_cast<unsigned>(g_stim->amplitude_code()),
                g_emg->running() ? 1 : 0, static_cast<double>(s.measured_sps), s.fresh, s.missed,
                s.clipped, s.bus_errors, static_cast<double>(s.avdd_v));
}

// Test 20: back-to-back EMG windows, checked once per frame (33 ms), so a
// window closes up to one frame after its nominal 10 s; its real length is
// printed. Only the LVGL task touches g_emg_run.
constexpr std::uint32_t kTest20Windows = 5;
constexpr std::uint64_t kTest20WindowUs = 10000000;
device::EmgWindowRun g_emg_run;

device::EmgCounters emg_counters() {
    const shield::EmgStats s = g_emg->stats();
    device::EmgCounters c;
    c.t_us = static_cast<std::uint64_t>(esp_timer_get_time());
    c.fresh = s.fresh;
    c.missed = s.missed;
    c.bus_errors = s.bus_errors;
    c.clipped = s.clipped;
    return c;
}

void start_test20() {
    const device::EmgCounters now = emg_counters();
    g_emg_run.start(now, kTest20Windows, kTest20WindowUs);
    std::printf("EMGWIN_START,t_ms=%" PRIu64 ",windows=%" PRIu32 ",length_ms=%" PRIu64
                ",state=%d,emg_live=%d\n",
                now.t_us / 1000, kTest20Windows, kTest20WindowUs / 1000,
                static_cast<int>(g_device->snapshot().monitor.state), g_emg->running() ? 1 : 0);
}

// Test 20 conversion marker. While on, GPIO22 gives one kMarkerHighUs pulse
// per ADC conversion, as counted by the ADC's own conversion counter (DCNT):
// fresh + missed, so a skipped conversion still gets its pulse. The scope
// counts the pulses over 10 s on its own clock. The task polls every 1 ms, so
// pulses come in small bursts (usually 1-2); count them, do not measure their
// frequency. The pin is driven low at boot and whenever the marker is off;
// nothing else uses it (BSP: I2C 7/8, I2S 9-13, LCD 26/27, SD 39-44, PA 53).
constexpr gpio_num_t kMarkerGpio = GPIO_NUM_22;
constexpr std::uint32_t kMarkerHighUs = 10;
constexpr std::uint32_t kMarkerLowUs = 10;
constexpr std::uint32_t kMarkerMaxPerPoll = 20;  // the rest carry to the next poll
std::atomic<bool> g_marker_on{false};
bool g_marker_ready = false;

std::uint32_t conversions_total() {
    const shield::EmgStats s = g_emg->stats();
    return s.fresh + s.missed;  // unsigned: wraps consistently
}

void marker_task(void*) {
    bool was_on = false;
    std::uint32_t last = 0;
    std::uint32_t owed = 0;
    for (;;) {
        vTaskDelay(1);
        const bool on = g_marker_on.load();
        if (!on) {
            if (was_on) gpio_set_level(kMarkerGpio, 0);
            was_on = false;
            continue;
        }
        const std::uint32_t now = conversions_total();
        if (!was_on) {
            last = now;
            owed = 0;
            was_on = true;
            continue;
        }
        owed += now - last;
        last = now;
        std::uint32_t n = owed < kMarkerMaxPerPoll ? owed : kMarkerMaxPerPoll;
        owed -= n;
        while (n-- > 0) {
            gpio_set_level(kMarkerGpio, 1);
            esp_rom_delay_us(kMarkerHighUs);
            gpio_set_level(kMarkerGpio, 0);
            esp_rom_delay_us(kMarkerLowUs);
        }
    }
}

// ---- Test 24: result-shown marker (GPIO22, shared with Test 20) -------------
// While on, the frame that first shows a new Train-of-Four result is rendered
// at once (lv_refr_now) and GPIO22 goes high as it is handed to the panel, for
// one frame (about 33 ms). The scope measures T4 (on the load) to this edge.
// The panel shows the frame at its next refresh, up to one 33 ms period later.
// Only one of the two GPIO22 markers can be on at a time.
std::atomic<bool> g_result_marker_on{false};

void toggle_result_marker() {
    if (!g_marker_ready) {
        std::printf("RESULT_MARKER unavailable (GPIO22 setup failed at boot)\n");
        return;
    }
    if (g_marker_on.load()) {
        std::printf("RESULT_MARKER refused: the Test 20 marker (M) is on\n");
        return;
    }
    const bool on = !g_result_marker_on.load();
    if (!on) gpio_set_level(kMarkerGpio, 0);
    g_result_marker_on = on;
    std::printf("RESULT_MARKER,%s,t_ms=%" PRIu64 ",gpio=22\n", on ? "on" : "off",
                static_cast<std::uint64_t>(esp_timer_get_time()) / 1000);
}

void toggle_marker() {
    if (!g_marker_ready) {
        std::printf("MARKER unavailable (GPIO22 setup failed at boot)\n");
        return;
    }
    if (g_result_marker_on.load()) {
        std::printf("MARKER refused: the Test 24 result marker (D) is on\n");
        return;
    }
    const bool on = !g_marker_on.load();
    g_marker_on = on;
    std::printf("MARKER,%s,t_ms=%" PRIu64 ",gpio=22\n", on ? "on" : "off",
                static_cast<std::uint64_t>(esp_timer_get_time()) / 1000);
}

bool start_marker() {
    gpio_config_t io = {};
    io.pin_bit_mask = 1ULL << kMarkerGpio;
    io.mode = GPIO_MODE_OUTPUT;
    io.pull_up_en = GPIO_PULLUP_DISABLE;
    io.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io.intr_type = GPIO_INTR_DISABLE;
    if (gpio_set_level(kMarkerGpio, 0) != ESP_OK || gpio_config(&io) != ESP_OK ||
        gpio_set_level(kMarkerGpio, 0) != ESP_OK) {
        return false;
    }
    // Core 0, below the device task (20): the marker must never delay a train.
    return xTaskCreatePinnedToCore(marker_task, "t20mark", 3072, nullptr, 2, nullptr, 0) ==
           pdPASS;
}

void poll_test20() {
    if (!g_emg_run.active()) return;
    device::EmgWindow w;
    std::uint32_t idx = 0;
    if (!g_emg_run.poll(emg_counters(), w, idx)) return;
    std::printf("EMGWIN,%" PRIu32 ",%" PRIu64 ",%" PRIu64 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32
                ",%" PRIu32 ",%.2f,%d,%d\n",
                idx, w.start_us / 1000, w.end_us / 1000, w.fresh, w.missed, w.bus_errors,
                w.clipped, w.firmware_sps, w.no_drops ? 1 : 0,
                static_cast<int>(g_device->snapshot().monitor.state));
    if (!g_emg_run.active()) {
        std::printf("EMGWIN_END,windows=%" PRIu32 ",without_drops=%" PRIu32 "\n",
                    g_emg_run.count(), g_emg_run.windows_without_drops());
    }
}

void arm_injection(int k) {
    if (!g_inject_ready) {
        std::printf("INJECT unavailable (GPIO21 or timer setup failed at boot)\n");
        return;
    }
    if (g_inject_marker_high.load()) {
        std::printf("INJECT refused: acknowledge the last fault first\n");
        return;
    }
    g_inject_armed = k;
    std::printf("INJECT_ARMED,%s: fires %llu ms after the next T1\n", inject_name(k),
                static_cast<unsigned long long>(kInjectAfterT1Us / 1000));
}

// ---- Test 27 UI load -------------------------------------------------------------
//
// L toggles: the whole screen is invalidated every frame (a full redraw at the
// panel's 30 Hz) and a second pointer input device clicks 20 times a second
// at kLoadTouch, on the Monitor page's result tiles, where there is no
// control. The load switches itself off on any fault, so a simulated touch
// can never press Acknowledge.
constexpr lv_point_t kLoadTouch = {640, 250};
constexpr std::uint32_t kLoadReadMs = 10;  // 3 reads pressed, 2 released: 20 /s
std::atomic<bool> g_load{false};
lv_indev_t* g_load_indev = nullptr;
std::uint32_t g_load_frames = 0;
std::uint32_t g_load_clicks = 0;

void load_read(lv_indev_t*, lv_indev_data_t* d) {
    static std::uint32_t phase = 0;
    d->point = kLoadTouch;
    if (!g_load.load()) {
        d->state = LV_INDEV_STATE_RELEASED;
        phase = 0;
        return;
    }
    const std::uint32_t p = phase++ % 5;
    d->state = p < 3 ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (p == 0) ++g_load_clicks;
}

void toggle_load() {
    const bool on = !g_load.load();
    if (on && g_device->snapshot().monitor.state == safety::State::Fault) {
        std::printf("LOAD refused in Fault\n");
        return;
    }
    if (on) {
        g_load_frames = 0;
        g_load_clicks = 0;
    }
    g_load = on;
    std::printf("LOAD,%s,t_ms=%llu,frames=%lu,clicks=%lu\n", on ? "on" : "off",
                static_cast<unsigned long long>(esp_timer_get_time() / 1000),
                static_cast<unsigned long>(g_load_frames),
                static_cast<unsigned long>(g_load_clicks));
}

void on_key(char key) {
    switch (key) {
        case 's':
        case 'S':
            print_status();
            break;
        case 'w':
        case 'W':
            g_hang_armed = true;
            std::printf("WATCHDOG TEST ARMED: the device task will hang the next time it waits "
                        "with output enabled (calibration or a train). Expect a TASK WATCHDOG "
                        "reset; scope STIM_PULSE and STIM_OUTPUT_ENABLE.\n");
            break;
        case 'r':
        case 'R':
            start_test20();
            break;
        case 'm':
        case 'M':
            toggle_marker();
            break;
        case 'd':
        case 'D':
            toggle_result_marker();
            break;
        case '1':
        case '2':
        case '3':
            arm_injection(key - '0');
            break;
        case 'l':
        case 'L':
            toggle_load();
            break;
#if NMT_EMG_TIMING
        case 't':
        case 'T':
            // Diagnostic build only (-DNMT_EMG_TIMING=ON): stop the EMG and
            // print the acquisition timing report. The EMG stays stopped
            // (reboot to continue); in a stimulating state the device faults.
            if (g_emg->stop()) {
                if (!g_emg->export_timing(stdout, g_firmware, "device_stim")) {
                    std::printf("TIMING,no complete report\n");
                }
            } else {
                std::printf("TIMING,EMG stop failed\n");
            }
            break;
#endif
        default:
            break;
    }
}

void device_task(void*) {
    if (esp_task_wdt_add(nullptr) != ESP_OK) {
        ESP_LOGE(kTag, "could not subscribe the device task to the task watchdog");
    }
    if (!g_clock.init(xTaskGetCurrentTaskHandle())) {
        ESP_LOGE(kTag, "device sleep timer failed; device task stopped, output disabled");
        g_capped->enable_output(false);
        esp_task_wdt_delete(nullptr);
        vTaskDelete(nullptr);
        return;
    }
    g_device->boot();
    for (;;) {
        g_device->step();
        g_clock.sleep_until_us(g_clock.now_us() + kStepPeriodUs);
    }
}

// Runs in the LVGL task every kFramePeriodMs.
void on_frame(lv_timer_t*) {
    std::uint8_t keys[16];
    const int n = uart_read_bytes(kConsoleUart, keys, sizeof keys, 0);
    for (int i = 0; i < n; ++i) on_key(static_cast<char>(keys[i]));
    poll_test20();

    const ui::Snapshot s = g_device->snapshot();
    g_app.show(s);
    const bool in_fault = s.monitor.state == safety::State::Fault;

    // Test 24: a new result is a change in the four twitch amplitudes.
    {
        static float last_amps[tof::kTwitchCount] = {};
        static bool last_has = false;
        static bool result_high = false;
        if (result_high) {
            gpio_set_level(kMarkerGpio, 0);
            result_high = false;
        }
        const bool fresh = s.monitor.has_measurement &&
                           (!last_has || std::memcmp(last_amps, s.monitor.amps_mv,
                                                     sizeof last_amps) != 0);
        last_has = s.monitor.has_measurement;
        std::memcpy(last_amps, s.monitor.amps_mv, sizeof last_amps);
        if (fresh && g_result_marker_on.load()) {
            lv_refr_now(nullptr);
            gpio_set_level(kMarkerGpio, 1);
            result_high = true;
            std::printf("RESULT_SHOWN,%lld,count=%u (frame handed to the panel)\n",
                        static_cast<long long>(esp_timer_get_time() / 1000),
                        static_cast<unsigned>(s.monitor.tof.count));
        }
    }

    // Test 26: when the fault first reaches the screen, and the marker reset.
    static bool fault_shown = false;
    if (in_fault && !fault_shown && g_inject_marker_high.load()) {
        const std::int64_t t = esp_timer_get_time();
        std::printf("ALARM_SHOWN,%lld,%lld ms after injection (frame queued; panel refresh follows)\n",
                    static_cast<long long>(t / 1000),
                    static_cast<long long>((t - g_injected_at_us.load()) / 1000));
    }
    fault_shown = in_fault;
    if (!in_fault && g_inject_marker_high.load() && g_stim_injected.load() == kInjectNone &&
        !emg_gap_active() && g_injected_at_us.load() != 0 &&
        s.monitor.state == safety::State::Idle) {
        gpio_set_level(kInjectMarkerGpio, 0);
        g_inject_marker_high = false;
    }

    // Test 27 load: a full redraw every frame; off on any fault.
    if (g_load.load()) {
        if (in_fault) {
            toggle_load();
        } else {
            lv_obj_invalidate(lv_screen_active());
            ++g_load_frames;
        }
    }

    // The last 3 s of real EMG for the strip, built from only the samples
    // that arrived since the last refresh, so the acquisition lock is held
    // briefly (RollingTrace).
    static std::uint32_t frame = 0;
    if (++frame % kTraceEveryFrames == 0) {
        static device::RollingTrace strip(ui::kTracePoints);
        static std::uint32_t cursor = 0;
        static shield::EmgTimedSample buf[512];
        static float mv[512];
        static std::int32_t trace[ui::kTracePoints];
        const std::size_t per =
            device::RollingTrace::samples_per_point(g_emg->sample_rate_hz(), 3.0f, ui::kTracePoints);
        if (per != strip.bucket()) {
            strip.reset(per);
            cursor = g_emg->sample_count();
        }
        if (per != 0) {
            for (int chunk = 0; chunk < 16; ++chunk) {
                std::size_t got = 0;
                std::int64_t through = 0;
                if (!g_emg->copy_since(cursor, buf, 512, got, through)) {
                    cursor = g_emg->sample_count();  // stale or overwritten: resync
                    break;
                }
                for (std::size_t i = 0; i < got; ++i) mv[i] = buf[i].mv;
                strip.add(mv, got);
                if (got < 512) break;
            }
        }
        strip.render(trace, ui::kTracePoints);
        g_app.set_trace(trace, ui::kTracePoints);
    }

    if (s.settings.brightness_pct != g_brightness_pct) {
        g_brightness_pct = s.settings.brightness_pct;
        bsp_display_brightness_set(g_brightness_pct);
    }
}

void banner() {
    std::printf("\n==================================================================\n"
                " NMT DEVICE_STIM build (ADR-0024): STIMULATES.\n"
                " Resistive dummy loads on CN1 and a signal generator on the EMG\n"
                " inputs ONLY. NEVER connect this device to a person.\n"
                " Impedance not measured (ADR-0021). +80 V rail always on.\n"
                "==================================================================\n");
    std::printf("firmware %s; reset reason: %s\n", g_firmware,
                reset_reason_name(esp_reset_reason()));
    std::printf("EMGWIN_HEADER,window,start_ms,end_ms,fresh,missed,bus_errors,clipped,"
                "firmware_sps,no_drops,state\n");
}

}  // namespace

extern "C" void app_main(void) {
    // 1. Stimulator lines low, then VO4 for their I/O bank. Nothing else first.
    if (board_controls::initialize_inactive() != ESP_OK) {
        ESP_LOGE(kTag, "GPIO46/47 / VO4 initialization failed; stopping with output disabled");
        return;
    }
    const esp_app_desc_t* desc = esp_app_get_description();
    std::snprintf(g_firmware, sizeof g_firmware, "device-stim %s", desc->version);
    banner();

    // 2. STIM_PULSE to the RMT one-shot (idle low).
    g_pulse = new shield::PulseGenerator(shield::kStimPulseGpio);
    if (g_pulse->init() != ESP_OK) {
        ESP_LOGE(kTag, "pulse generator init failed; stopping with output disabled");
        return;
    }

    // 3. The shield's own I2C bus (ADR-0015): pot 0x2C and ADC 0x40.
    i2c_master_bus_config_t bc{};
    bc.i2c_port = shield::kShieldI2cPort;
    bc.sda_io_num = static_cast<gpio_num_t>(shield::kShieldI2cSdaGpio);
    bc.scl_io_num = static_cast<gpio_num_t>(shield::kShieldI2cSclGpio);
    bc.clk_source = I2C_CLK_SRC_DEFAULT;
    bc.glitch_ignore_cnt = 7;
    bc.flags.enable_internal_pullup = 1;
    i2c_master_bus_handle_t bus = nullptr;
    if (i2c_new_master_bus(&bc, &bus) != ESP_OK) {
        ESP_LOGE(kTag, "shield I2C bus failed; stopping with output disabled");
        return;
    }
    g_adc = new shield::Ads122c04(bus, shield::kAdcAddress, shield::kI2cBringupHz);
    g_pot = new shield::Ad5241(bus, shield::kPotAddress, shield::kI2cBringupHz);
    if (g_adc->init() != ESP_OK || g_pot->init() != ESP_OK) {
        ESP_LOGE(kTag, "shield I2C device handles failed; stopping with output disabled");
        return;
    }

    // 4. Stimulator: OUTPUT_ENABLE low, pot to 0 with readback. Its own table is
    //    empty, so only the capped code path below can set a current.
    g_stim = new shield::ShieldStimulator(*g_pot, *g_pulse, shield::kStimOutputEnableGpio,
                                          shield::AmplitudeTable{});
    if (g_stim->init() != ESP_OK) {
        ESP_LOGE(kTag, "stimulator init failed (pot did not read back 0); stopping. Check the "
                       "shield power and wiring.");
        return;
    }
    g_table = new shield::AmplitudeTable(device::measured_table());
    g_code_driver = new ShieldCodeDriver(*g_stim);
    g_capped = new device::CappedStimulator(*g_code_driver, *g_table);
    g_hal_stim = g_capped;
    std::printf("amplitude table: %s, max %.2f mA at code %u (ADR-0022, ADR-0024)\n",
                g_table->valid() ? "measured, 973-974 ohm, 250 us" : "INVALID",
                static_cast<double>(device::table_max_ma(*g_table)),
                static_cast<unsigned>(device::kMaxPulseCode));

    // 5. EMG: identity check, 400 kHz, start. A failure here is not fatal: the
    //    device raises EmgHardware at START.
    // Core 0, with its timer and I2C interrupts (created here, on core 0);
    // the display task is pinned to core 1 below (LAB_SESSION_2026-12-07).
    g_emg = new shield::ShieldEmg(*g_adc, bus, shield::kEmgMux, shield::kFrontEndGain, 0);
    if (g_adc->reset() != ESP_OK) {
        ESP_LOGE(kTag, "ADC reset/identity failed; EMG not started");
    } else if (g_adc->set_scl_hz(shield::kI2cStreamHz) != ESP_OK) {
        ESP_LOGE(kTag, "ADC bus speed change failed; EMG not started");
    } else if (!g_emg->start()) {
        ESP_LOGE(kTag, "EMG start failed (%d); START will fault",
                 static_cast<int>(g_emg->last_start_error()));
    } else {
        std::printf("EMG running: AIN0-AIN1, gain %.1f\n",
                    static_cast<double>(shield::kFrontEndGain));
    }
    g_stream = new ShieldEmgStream(*g_emg);
    g_marker_ready = start_marker();
    if (!g_marker_ready) ESP_LOGE(kTag, "Test 20 marker (GPIO22) setup failed; M unavailable");
    {
        gpio_config_t io = {};
        io.pin_bit_mask = 1ULL << kInjectMarkerGpio;
        io.mode = GPIO_MODE_OUTPUT;
        esp_timer_create_args_t a{};
        a.callback = &inject_now;
        a.dispatch_method = ESP_TIMER_TASK;
        a.name = "t26_inject";
        g_inject_ready = gpio_set_level(kInjectMarkerGpio, 0) == ESP_OK &&
                         gpio_config(&io) == ESP_OK &&
                         gpio_set_level(kInjectMarkerGpio, 0) == ESP_OK &&
                         esp_timer_create(&a, &g_inject_timer) == ESP_OK;
        if (!g_inject_ready) ESP_LOGE(kTag, "Test 26 injection (GPIO21) setup failed; 1/2/3 unavailable");
    }

    device::Config cfg;
    cfg.front_end_gain = shield::kFrontEndGain;
    cfg.firmware = g_firmware;
    g_device = new device::Device(*g_capped, *g_stream, g_clock, g_log, *g_table, cfg);

    // 6. Console input through the UART driver, with a TX buffer so log lines
    //    do not busy-wait the FIFO and starve the idle task (task watchdog).
    if (uart_driver_install(kConsoleUart, 256, 4096, 0, nullptr, 0) == ESP_OK) {
        uart_vfs_dev_use_driver(kConsoleUart);
    } else {
        ESP_LOGE(kTag, "console UART driver failed; serial keys unavailable");
    }

    // 7. Display and touch, as the demo build (ADR-0007). Without touch there
    //    is no STOP, so the device does not run.
    bsp_display_cfg_t dc = {};
    dc.lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    // Core 1 only. Each rotated flush invalidates the 1.8 MB frame buffer's
    // cache with interrupts off on the calling core; the EMG task and its
    // interrupts are on core 0 so that cannot delay a conversion read.
    dc.lv_adapter_cfg.task_core_id = 1;
    dc.rotation = ESP_LV_ADAPTER_ROTATE_90;
    dc.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;
    dc.touch_flags.swap_xy = 1;
    dc.touch_flags.mirror_x = 1;
    dc.touch_flags.mirror_y = 0;
    if (bsp_display_start_with_config(&dc) == nullptr) {
        ESP_LOGE(kTag, "display or touch did not start; not running (output disabled)");
        return;
    }

    // 8. The device task, then the UI.
    if (xTaskCreatePinnedToCore(device_task, "device", 8192, nullptr, 20, nullptr, 0) != pdPASS) {
        ESP_LOGE(kTag, "device task creation failed; not running (output disabled)");
        return;
    }
    bsp_display_lock(static_cast<std::uint32_t>(-1));
    g_app.create(lv_screen_active(), *g_device);
    g_app.show_notice(
        "DUMMY LOAD ONLY \xE2\x80\x93 NOT FOR USE ON A PERSON",
        "This build stimulates (up to 30 mA, 200\xE2\x80\x93" "300 \xC2\xB5s). Connect only "
        "resistive dummy loads to CN1 and a signal generator to the EMG inputs. "
        "Electrode impedance is not measured.",
        "Dummy load connected");
    lv_timer_create(on_frame, kFramePeriodMs, nullptr);
    g_load_indev = lv_indev_create();
    lv_indev_set_type(g_load_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(g_load_indev, load_read);
    lv_timer_set_period(lv_indev_get_read_timer(g_load_indev), kLoadReadMs);
    bsp_display_unlock();
    bsp_display_backlight_on();
    ESP_LOGI(kTag, "DEVICE_STIM running. Keys: S status, W watchdog test, R Test 20 windows, M Test 20 marker, "
             "1/2/3 Test 26 injection, L Test 27 load, D Test 24 result marker.");
}
