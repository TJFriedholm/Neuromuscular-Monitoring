#include "shield/shield_emg.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <exception>
#include <cstdlib>

#include "esp_timer.h"
#include "shield/sample_math.hpp"
#if defined(ESP_PLATFORM) && NMT_EMG_INTERNAL_RAM
#include "esp_heap_caps.h"
#endif
#if NMT_EMG_TIMING
#include <new>
#ifdef ESP_PLATFORM
#include "esp_memory_utils.h"
#endif
#endif

namespace shield {

using namespace ads122c04;

// Out of memory aborts, as operator new does with exceptions off.
void* emg_ring_alloc(std::size_t bytes) {
    void* p = nullptr;
#if defined(ESP_PLATFORM) && NMT_EMG_INTERNAL_RAM
    p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!p) std::abort();  // no PSRAM fallback: that is the fault being fixed
#else
    p = std::malloc(bytes);
    if (!p && bytes) std::abort();
#endif
    return p;
}

void emg_ring_free(void* p) {
#if defined(ESP_PLATFORM) && NMT_EMG_INTERNAL_RAM
    heap_caps_free(p);
#else
    std::free(p);
#endif
}

namespace {
constexpr std::size_t kRingSamples = 8192;  // ~4 s at 2000 SPS
constexpr std::uint32_t kTimerHz = 1000000;
constexpr std::uint32_t kPollPeriodUs = 400;  // 2500 Hz, above the ADC's 2000
// 40 nominal conversion periods; below the 128 ms counter-alias interval.
constexpr std::int64_t kFreshTimeoutUs = 20000;
// AVDD is ISO_5V. Outside this, the reference (and every mV value) is wrong.
constexpr float kAvddMinV = 4.5f;
constexpr float kAvddMaxV = 5.5f;
#if NMT_EMG_TIMING
int core_id(){
#ifdef ESP_PLATFORM
    return xPortGetCoreID();
#else
    return -1; // host mocks do not establish hardware placement
#endif
}
bool external(const void* p){
#ifdef ESP_PLATFORM
    return esp_ptr_external_ram(p);
#else
    (void)p;return false;
#endif
}
struct TimingHold {
    timing::Data* data; timing::Metric metric;
    std::int64_t begin=esp_timer_get_time();
    ~TimingHold(){if(data)data->observe(metric,esp_timer_get_time()-begin);}
};
static_assert(std::atomic<std::uint32_t>::is_always_lock_free&&std::atomic<int>::is_always_lock_free,
              "ISR diagnostics require lock-free atomics");
#endif
}  // namespace

ShieldEmg::ShieldEmg(Ads122c04& adc, i2c_master_bus_handle_t bus, Mux mux, float front_end_gain,
                     int worker_core)
    : adc_(adc), bus_(bus), mux_(mux), gain_(front_end_gain), worker_core_(worker_core), ring_(kRingSamples, 0.0f),
      times_(kRingSamples, 0) {
    exited_ = xSemaphoreCreateBinary();
#if NMT_EMG_TIMING
    timing_.reset(new(std::nothrow) timing::Data);
#endif
}

ShieldEmg::~ShieldEmg() {
    // Destroying an object still referenced by a worker/ISR is never safe.
    if (!stop()) std::terminate();
    if (exited_ != nullptr) {
        vSemaphoreDelete(exited_);
    }
}

bool ShieldEmg::on_alarm(gptimer_handle_t, const gptimer_alarm_event_data_t*, void* arg) {
    auto* self = static_cast<ShieldEmg*>(arg);
    BaseType_t woken = pdFALSE;
    if (self->task_ != nullptr) {
#if NMT_EMG_TIMING
        // 32-bit modular microseconds: lock-free on P4, no allocation/locks/I/O.
        self->alarm_us_.store(static_cast<std::uint32_t>(esp_timer_get_time()),std::memory_order_relaxed);
        self->alarm_core_.store(core_id(),std::memory_order_relaxed);
        self->alarm_seen_.store(true,std::memory_order_release);
#endif
        vTaskNotifyGiveFromISR(self->task_, &woken);
    }
    return woken == pdTRUE;
}

void ShieldEmg::task_entry(void* arg) {
    static_cast<ShieldEmg*>(arg)->run();
    // Retain a valid RTOS task handle even if the controller's join timed out.
    // The controller deletes this task after consuming its exit acknowledgment.
    vTaskSuspend(nullptr);
    vTaskDelete(nullptr); // only reached if someone unexpectedly resumes us
}

void ShieldEmg::push(float mv) {
    // Caller holds mutex_.
    const std::uint32_t t = total_;
    ring_[t % kRingSamples] = mv;
    times_[t % kRingSamples] = esp_timer_get_time();
    total_ = t + 1;
}

void ShieldEmg::run() {
    std::uint8_t last = startup_counter_;
    int consecutive_errors = 0;
    std::int64_t window_start = esp_timer_get_time();
    std::uint32_t window_fresh = 0;

    while (!stop_requested_) {
#if NMT_EMG_TIMING
        const auto notifications=ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
        const auto wake_us=esp_timer_get_time();
        const bool alarm_seen=alarm_seen_.load(std::memory_order_acquire);
        const auto alarm=alarm_us_.load(std::memory_order_relaxed);
        const auto alarm_delay=static_cast<std::uint32_t>(esp_timer_get_time())-alarm;
#else
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
#endif
        if (stop_requested_) {
            break;
        }
        {
#if NMT_EMG_TIMING
            const auto lock_begin=esp_timer_get_time();
#endif
            std::lock_guard<std::mutex> lock(mutex_);
#if NMT_EMG_TIMING
            const auto locked_us=esp_timer_get_time();
            TimingHold hold{timing_.get(),timing::HoldBefore};
            timing_->worker_core=core_id();timing_->wake(wake_us,notifications);
            if(timing_->worker_core>=0)timing_->worker_core_mask|=1u<<timing_->worker_core;
            timing_->worker_stack_address=reinterpret_cast<std::uintptr_t>(&last);
            timing_->worker_stack_external=external(&last);
            timing_->observe(timing::LockBefore,locked_us-lock_begin);
            if(alarm_seen)timing_->observe(timing::AlarmToWake,alarm_delay);
#endif
            if (stop_requested_) break;
            if (!live_locked()) { error_ = true; stats_.measured_sps = 0.0f; }
        }
        if (error_) {
            continue;  // stay alive until stop(); the timer still points here
        }

        std::int32_t code = 0;
        std::uint8_t counter = 0;
#if NMT_EMG_TIMING
        const auto read_begin=esp_timer_get_time();
#endif
        const esp_err_t err = adc_.read_data(&code, &counter);
#if NMT_EMG_TIMING
        const auto read_end=esp_timer_get_time();
#endif

        std::lock_guard<std::mutex> lock(mutex_);
#if NMT_EMG_TIMING
        const auto locked_us=esp_timer_get_time();
        TimingHold hold{timing_.get(),timing::HoldAfter};
        timing_->observe(timing::LockAfter,locked_us-read_end);
        timing_->observe(timing::WakeToRead,read_begin-wake_us);
        timing_->observe(timing::Read,read_end-read_begin);
        if(!timing_->first_read_us)timing_->first_read_us=read_begin;
#endif
        if (stop_requested_) break;
        // Detect long scheduling/read stalls before accepting a counter that
        // may have wrapped. Readers independently enforce the same deadline.
        if (!live_locked()) { error_ = true; stats_.measured_sps = 0.0f; continue; }
        ++stats_.polls;
        if (err != ESP_OK) {
            ++stats_.bus_errors;
            if (++consecutive_errors >= 2) {
                error_ = true;
            } else {
                i2c_master_bus_reset(bus_);
            }
            continue;
        }
        consecutive_errors = 0;

        const int advance = counter_advance(last, counter);
        last = counter;
#if NMT_EMG_TIMING
        timing_->advance(static_cast<unsigned>(advance));
#endif

        if (advance == 0) {
            ++stats_.duplicates;
            continue;
        }
        for (int i = 1; i < advance; ++i) {
            push(std::numeric_limits<float>::quiet_NaN());
        }
        stats_.missed += static_cast<std::uint32_t>(advance - 1);
        if (is_clipped(code)) {
            ++stats_.clipped;
        }
        push(is_clipped(code) ? std::numeric_limits<float>::quiet_NaN()
                              : electrode_mv(code, vref_v_, gain_));
        last_fresh_us_ = esp_timer_get_time();
        ++stats_.fresh;
        ++window_fresh;

        const std::int64_t now = esp_timer_get_time();
        if (now - window_start >= 1000000) {
            stats_.measured_sps =
                static_cast<float>(window_fresh) * 1e6f / static_cast<float>(now - window_start);
            window_start = now;
            window_fresh = 0;
#if NMT_EMG_TIMING
            timing_->checkpoint(now,timing_counts());
#endif
        }
    }
    xSemaphoreGive(exited_);
}

bool ShieldEmg::start() {
    std::lock_guard<std::mutex> control(control_mutex_);
    if (running_ && !error()) return true;
    if (task_ || timer_ || adc_dirty_) {
        start_error_ = EmgStartError::CleanupRequired;
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        total_ = 0; stats_ = EmgStats{}; last_fresh_us_ = 0;
#if NMT_EMG_TIMING
        if(!timing_){start_error_=EmgStartError::NoResources;return false;}
        // Construct directly in retained storage: no 12 KiB stack temporary.
        timing_->~Data();new(timing_.get()) timing::Data;alarm_us_=0;alarm_core_=-1;alarm_seen_=false;
        timing_->start_core=core_id();
        timing_->ring_address=reinterpret_cast<std::uintptr_t>(ring_.data());
        timing_->times_address=reinterpret_cast<std::uintptr_t>(times_.data());
        timing_->diagnostics_address=reinterpret_cast<std::uintptr_t>(timing_.get());
        timing_->worker_code_address=reinterpret_cast<std::uintptr_t>(&ShieldEmg::task_entry);
        timing_->alarm_code_address=reinterpret_cast<std::uintptr_t>(&ShieldEmg::on_alarm);
        timing_->ring_external=external(ring_.data());timing_->times_external=external(times_.data());
        timing_->diagnostics_external=external(timing_.get());
#endif
    }
    if (!exited_) { start_error_ = EmgStartError::NoResources; return false; }
    stop_requested_ = false;
    error_ = false;
    start_error_ = EmgStartError::None;

    if (!polling_fits(adc_.scl_hz(), kPollPeriodUs)) {
        start_error_ = EmgStartError::BusTooSlow;
        return false;
    }

    // AVDD (ISO_5V) powers the front end and sets ISO_VCM. Out of range means
    // the analog side is not working, whatever the ADC reads.
    auto fail = [this](EmgStartError reason) {
        stop_locked();
        error_ = true; start_error_ = reason;
        return false;
    };
    adc_dirty_ = true;
    std::int32_t monitor = 0;
    if (adc_.read_single(Mux::AvddMonitor, Vref::Internal2048, &monitor) != ESP_OK) {
        return fail(EmgStartError::AdcNoAnswer);
    }
    const float avdd = avdd_from_monitor(monitor);
    if (!(avdd >= kAvddMinV && avdd <= kAvddMaxV)) {
        return fail(EmgStartError::AvddOutOfRange);
    }

    Config c;  // defaults are the EMG configuration
    c.mux = mux_;
    vref_v_ = kInternalRefV;
    if (adc_.configure(c) != ESP_OK || adc_.start() != ESP_OK) {
        return fail(EmgStartError::ConfigFailed);
    }

    // Discard the first RDATA after START: it can still contain the monitor
    // result. Require DRDY and a subsequent counter transition under this
    // selected configuration. No old/monitor sample is ever published.
    std::int32_t first = 0;
    std::uint8_t baseline = 0;
    if (adc_.read_data(&first, &baseline) != ESP_OK) return fail(EmgStartError::ConfigFailed);
    const auto deadline = esp_timer_get_time() + kFreshTimeoutUs;
    bool fresh = false;
    while (esp_timer_get_time() < deadline) {
        vTaskDelay(1); // one scheduler tick (not a truncated millisecond)
        std::uint8_t ready = 0;
        if (adc_.read_register(2, &ready) != ESP_OK) return fail(EmgStartError::ConfigFailed);
        if (!(ready & kReg2DrdyBit)) continue;
        if (adc_.read_data(&first, &startup_counter_) != ESP_OK) return fail(EmgStartError::ConfigFailed);
        if (esp_timer_get_time() >= deadline) break;
        if (counter_advance(baseline, startup_counter_) != 0) { fresh = true; break; }
    }
    if (!fresh) return fail(EmgStartError::FreshTimeout);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        total_ = 0;
        stats_ = EmgStats{};
        stats_.avdd_v = avdd;
        stats_.vref_v = vref_v_;
        stats_.fresh = 1;
        stats_.clipped = is_clipped(first) ? 1 : 0;
        push(is_clipped(first) ? std::numeric_limits<float>::quiet_NaN()
                              : electrode_mv(first, vref_v_, gain_));
        last_fresh_us_ = esp_timer_get_time();
#if NMT_EMG_TIMING
        timing_->startup_us=last_fresh_us_;
        timing_->checkpoint(last_fresh_us_,timing_counts());
#endif
    }

    running_ = true;
    if (xTaskCreatePinnedToCore(task_entry, "emg", 4096, this, configMAX_PRIORITIES - 2, &task_,
                                worker_core_) != pdPASS) {
        running_ = false;
        task_ = nullptr;
        return fail(EmgStartError::NoResources);
    }

    gptimer_config_t tc{};
    tc.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    tc.direction = GPTIMER_COUNT_UP;
    tc.resolution_hz = kTimerHz;
    gptimer_event_callbacks_t cbs{};
    cbs.on_alarm = on_alarm;
    gptimer_alarm_config_t ac{};
    ac.alarm_count = kPollPeriodUs;
    ac.reload_count = 0;
    ac.flags.auto_reload_on_alarm = true;
    if (gptimer_new_timer(&tc, &timer_) != ESP_OK ||
        gptimer_register_event_callbacks(timer_, &cbs, this) != ESP_OK ||
        gptimer_set_alarm_action(timer_, &ac) != ESP_OK) return fail(EmgStartError::NoResources);
    if (gptimer_enable(timer_) != ESP_OK) return fail(EmgStartError::NoResources);
    timer_enabled_ = true;
    if (gptimer_start(timer_) != ESP_OK) return fail(EmgStartError::NoResources);
    timer_started_ = true;
#if NMT_EMG_TIMING
    {std::lock_guard<std::mutex> lock(mutex_);timing_->timer_started_us=esp_timer_get_time();}
#endif
    return true;
}

bool ShieldEmg::stop() {
    std::lock_guard<std::mutex> control(control_mutex_);
    return stop_locked();
}

bool ShieldEmg::stop_locked() {
    stop_requested_ = true;
    running_ = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stats_.measured_sps = 0.0f;
    }
    auto failed = [this]() { error_ = true; return false; };
    // Retain every handle/phase on failure, so stop() can be retried and
    // start() cannot create a second owner. Never POWERDOWN beside a worker.
    if (timer_) {
        if (timer_started_) {
            if (gptimer_stop(timer_) != ESP_OK) return failed();
            timer_started_ = false;
        }
        if (timer_enabled_) {
            if (gptimer_disable(timer_) != ESP_OK) return failed();
            timer_enabled_ = false;
        }
        if (gptimer_del_timer(timer_) != ESP_OK) return failed();
        timer_ = nullptr;
    }
    if (task_) {
        xTaskNotifyGive(task_);
        if (xSemaphoreTake(exited_, pdMS_TO_TICKS(100)) != pdTRUE) return failed();
        vTaskDelete(task_);
        task_ = nullptr; // worker has promised no further access to this object
    }
    if (adc_dirty_) {
        if (adc_.powerdown() != ESP_OK) return failed();
        adc_dirty_ = false;
    }
#if NMT_EMG_TIMING
    {std::lock_guard<std::mutex> lock(mutex_);
     if(timing_&&!timing_->finished&&timing_->startup_us){
         timing_->alarm_core=alarm_core_.load(std::memory_order_relaxed);
         timing_->checkpoint(esp_timer_get_time(),timing_counts(),true);
     }}
#endif
    return true;
}

bool ShieldEmg::live_locked() const {
    return running_ && !error_ && esp_timer_get_time() - last_fresh_us_ < kFreshTimeoutUs;
}

bool ShieldEmg::running() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return live_locked();
}

bool ShieldEmg::error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return error_ || (running_ && !live_locked());
}

std::size_t ShieldEmg::copy_recent(float* out, std::size_t max_samples) {
#if NMT_EMG_TIMING
    const auto begin=esp_timer_get_time();
#endif
    std::lock_guard<std::mutex> lock(mutex_);
#if NMT_EMG_TIMING
    const auto locked_us=esp_timer_get_time();
    const bool capture=timing_&&running_&&!timing_->finished;
    TimingHold hold{capture?timing_.get():nullptr,timing::SnapshotHold};
    if(capture)timing_->observe(timing::SnapshotWait,locked_us-begin);
#endif
    if (!live_locked()) return 0;
    return copy_locked(out, max_samples);
}

std::size_t ShieldEmg::copy_locked(float* out, std::size_t max_samples) {
    const std::uint32_t total = total_;
    const std::size_t n =
        std::min<std::size_t>({max_samples, static_cast<std::size_t>(total), kRingSamples});
    const std::uint32_t first = total - static_cast<std::uint32_t>(n);
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = ring_[(first + i) % kRingSamples];
    }
    return n;
}

bool ShieldEmg::copy_since(std::uint32_t& cursor, EmgTimedSample* out, std::size_t capacity,
                          std::size_t& copied, std::int64_t& through_us) {
    std::lock_guard<std::mutex> lock(mutex_);
    copied=0;through_us=0;
    const std::uint32_t end=total_;
    const std::uint32_t available=end-cursor;
    if(!live_locked() || available>kRingSamples || (!out && capacity))return false;
    copied=std::min<std::size_t>(capacity,available);
    for(std::size_t i=0;i<copied;++i){const auto index=cursor+static_cast<std::uint32_t>(i);
        out[i]={times_[index%kRingSamples],index,ring_[index%kRingSamples]};}
    cursor+=static_cast<std::uint32_t>(copied);
    if(cursor==end)through_us=esp_timer_get_time();
    return true;
}

int ShieldEmg::read_window(float* out, std::size_t max_samples) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!live_locked()) {
        return -1;
    }
    const std::size_t n = copy_locked(out, max_samples);
    for (std::size_t i = 0; i < n; ++i) {
        if (std::isnan(out[i])) {
            return -1;
        }
    }
    return static_cast<int>(n);
}

float ShieldEmg::sample_rate_hz() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return live_locked() ? stats_.measured_sps : 0.0f;
}

EmgStats ShieldEmg::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto snapshot = stats_;
    if (!live_locked()) snapshot.measured_sps = 0.0f;
    return snapshot;
}

#if NMT_EMG_TIMING
timing::Counts ShieldEmg::timing_counts() const {
    return {stats_.fresh,stats_.missed,stats_.duplicates,stats_.polls,stats_.bus_errors,stats_.clipped};
}
void ShieldEmg::record_refresh(std::int64_t elapsed_us){
    std::lock_guard<std::mutex> lock(mutex_);
    if(timing_&&running_&&!timing_->finished){timing_->gui_core=core_id();
        if(timing_->gui_core>=0)timing_->gui_core_mask|=1u<<timing_->gui_core;
        timing_->observe(timing::Refresh,elapsed_us);}
}
bool ShieldEmg::export_timing(FILE* output,const char* identity,const char* comparison){
    std::lock_guard<std::mutex> control(control_mutex_);
    std::unique_lock<std::mutex> lock(mutex_);
    // Check ownership, not running(): stale/faulted workers still own resources.
    if(!output||!identity||!comparison||!timing_||task_||timer_||adc_dirty_||running_||!timing_->finished)return false;
    const auto& d=*timing_;
    // Finished data is immutable. Keep start/stop serialized, but let GUI
    // snapshot/health queries proceed during slow post-stop serial output.
    lock.unlock();
    bool ok=true;
    auto print=[&](auto... args){if(std::fprintf(output,args...)<0)ok=false;};
    print("NMT_TIMING_BEGIN,1,%s,%s\n",identity,comparison);
    print("placement,start_core,worker_core,alarm_core,gui_core,ring_address,ring_external,times_address,times_external,diagnostics_address,diagnostics_external,diagnostics_bytes\n");
    print("placement,%d,%d,%d,%d,%llu,%d,%llu,%d,%llu,%d,%u\n",d.start_core,d.worker_core,d.alarm_core,d.gui_core,
        static_cast<unsigned long long>(d.ring_address),d.ring_external,static_cast<unsigned long long>(d.times_address),d.times_external,
        static_cast<unsigned long long>(d.diagnostics_address),d.diagnostics_external,static_cast<unsigned>(sizeof(d)));
    print("execution,worker_core_mask,gui_core_mask,worker_stack_address,worker_stack_external,worker_code_address,alarm_code_address\n");
    print("execution,%lu,%lu,%llu,%d,%llu,%llu\n",static_cast<unsigned long>(d.worker_core_mask),static_cast<unsigned long>(d.gui_core_mask),
        static_cast<unsigned long long>(d.worker_stack_address),d.worker_stack_external,
        static_cast<unsigned long long>(d.worker_code_address),static_cast<unsigned long long>(d.alarm_code_address));
    print("startup,startup_fresh_us,timer_started_us,first_wake_us,first_read_begin_us\n");
    print("startup,%lld,%lld,%lld,%lld\n",static_cast<long long>(d.startup_us),static_cast<long long>(d.timer_started_us),static_cast<long long>(d.first_wake_us),static_cast<long long>(d.first_read_us));
    print("summary,omitted_checkpoints,notification_timeouts\nsummary,%lu,%lu\n",static_cast<unsigned long>(d.omitted),static_cast<unsigned long>(d.timeouts));
    print("checkpoint,us,fresh,missed,duplicates,polls,bus,clipped,notifications,coalesced,jumps");
    for(unsigned i=0;i<timing::Count;++i){print(",max_%s_us",timing::names[i]);}
    print("\n");
    auto row=[&](const char* type,const timing::Checkpoint& r){
        const auto& c=r.counts;print("%s,%lld,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu",type,static_cast<long long>(r.us),
            static_cast<unsigned long>(c.fresh),static_cast<unsigned long>(c.missed),static_cast<unsigned long>(c.duplicates),
            static_cast<unsigned long>(c.polls),static_cast<unsigned long>(c.bus),static_cast<unsigned long>(c.clipped),
            static_cast<unsigned long>(r.notifications),static_cast<unsigned long>(r.coalesced),static_cast<unsigned long>(r.jumps));
        for(auto v:r.interval_max_us){print(",%lu",static_cast<unsigned long>(v));}
        print("\n");
    };
    for(std::size_t i=0;i<d.size;++i){row("checkpoint",d.rows[i]);}
    row("final",d.final);
    print("histogram,metric,count,sum_us,max_us,le31,le63,le127,le255,le511,le1023,le4095,gt4095\n");
    for(unsigned i=0;i<timing::Count;++i){const auto& h=d.hist[i];print("histogram,%s,%lu,%llu,%lu",timing::names[i],static_cast<unsigned long>(h.count),static_cast<unsigned long long>(h.sum_us),static_cast<unsigned long>(h.max_us));
        for(auto b:h.buckets){print(",%lu",static_cast<unsigned long>(b));}
        print("\n");}
    print("counter_advance,advance,count\n");
    for(unsigned i=0;i<256;++i)if(d.advances[i])print("counter_advance,%u,%lu\n",i,static_cast<unsigned long>(d.advances[i]));
    if(ok)print("NMT_TIMING_END,1\n");
    return std::fflush(output)==0&&!std::ferror(output)&&ok;
}
#endif

}  // namespace shield
