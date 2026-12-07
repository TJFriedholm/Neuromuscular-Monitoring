// hal::IEmg on shield V1.0 (ESP-IDF only). ADR-0014.
//
// Embedded note: the ADC converts on its own clock at ~2000 SPS, but has no
// "data ready" wire to the ESP32. So a hardware timer interrupts every 400 us
// (2500 Hz, deliberately faster than the ADC) and wakes a high-priority task,
// which reads the latest result. Each result carries the ADC's 8-bit
// conversion counter: if it hasn't moved, the read was a duplicate and is
// dropped; if it moved by more than one, conversions were missed and NaN
// placeholders keep the timeline aligned. Sample spacing therefore follows the
// ADC's clock, not the ESP32's.
//
// The input is differential, AIN0 (ADC_SIGNAL) - AIN1 (ISO_VCM), against the
// ADC's internal 2.048 V reference (ADR-0014).
//
// A failed read gets one bus recovery attempt; a second consecutive failure
// stops sampling and sets error() (ADR-0015).

#ifndef NMT_SHIELD_SHIELD_EMG_HPP
#define NMT_SHIELD_SHIELD_EMG_HPP

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>
#ifndef NMT_EMG_TIMING
#define NMT_EMG_TIMING 0
#endif
#if NMT_EMG_TIMING
#include <cstdio>
#include <memory>
#include "shield/emg_timing.hpp"
#endif

#include "driver/gptimer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal/emg.hpp"
#include "shield/ads122c04.hpp"

namespace shield {

// The sample ring's storage. In the DEVICE_STIM build (NMT_EMG_INTERNAL_RAM)
// it comes from internal RAM: 96 KB would otherwise go to PSRAM, which the
// display and the executing code share, and heavy redraws then stall the
// worker long enough to lose conversions (LAB_SESSION_2026-12-07). Other
// builds and the host tests use plain malloc. The member types are the same
// in every build; only the out-of-line functions differ.
void* emg_ring_alloc(std::size_t bytes);
void emg_ring_free(void* p);

template <class T>
struct EmgRingAllocator {
    using value_type = T;
    EmgRingAllocator() = default;
    template <class U>
    EmgRingAllocator(const EmgRingAllocator<U>&) {}
    T* allocate(std::size_t n) { return static_cast<T*>(emg_ring_alloc(n * sizeof(T))); }
    void deallocate(T* p, std::size_t) { emg_ring_free(p); }
    template <class U>
    bool operator==(const EmgRingAllocator<U>&) const { return true; }
    template <class U>
    bool operator!=(const EmgRingAllocator<U>&) const { return false; }
};

struct EmgTimedSample { std::int64_t us; std::uint32_t index; float mv; };

struct EmgStats {
    std::uint32_t polls = 0;
    std::uint32_t fresh = 0;       // new conversions read
    std::uint32_t duplicates = 0;  // polls with no new conversion
    std::uint32_t missed = 0;      // conversions skipped over
    std::uint32_t bus_errors = 0;
    std::uint32_t clipped = 0;     // fresh conversions at full scale
    float measured_sps = 0.0f;     // fresh conversions per second, last second
    float avdd_v = 0.0f;           // ISO_5V measured at start(), a health check
    float vref_v = 0.0f;           // reference used for scaling
};

// Why start() returned false.
enum class EmgStartError {
    None,
    BusTooSlow,    // the ADC's SCL speed cannot keep up (polling_fits)
    AdcNoAnswer,   // AVDD monitor read failed
    AvddOutOfRange,
    ConfigFailed,  // configure/readback or START failed
    NoResources,   // task or timer
    FreshTimeout,  // no changed conversion counter after selected configuration
    CleanupRequired, // stop() has not released all acquisition ownership
};

class ShieldEmg final : public hal::IEmg {
  public:
    // `mux` selects the EMG input (normally board.hpp's kEmgMux).
    // `worker_core` pins the polling task. Its timer and I2C interrupts run on
    // the core that calls start() and creates the bus; the combined device
    // puts all three on core 0 and the display on core 1, because the display
    // adapter's cache maintenance disables interrupts and task switches on its
    // own core for up to about 2 ms (LAB_SESSION_2026-12-07).
    ShieldEmg(Ads122c04& adc, i2c_master_bus_handle_t bus, ads122c04::Mux mux,
              float front_end_gain, int worker_core = 1);
    ~ShieldEmg() override;

    // hal::IEmg
    bool start() override;
    bool stop() override;
    // Most recent max_samples, in mV at the electrodes. -1 if not running, on
    // a latched bus/staleness error, or if the window contains a missed or
    // clipped sample. No nominal rate is substituted before a measured rate.
    int read_window(float* out, std::size_t max_samples) override;
    float sample_rate_hz() const override;

    // Like read_window, but missed AND clipped samples come through as NaN.
    // Returns zero when stopped, stale, or faulted; never exposes old data as
    // live. For bench dumps. stats() retains historical counters, with rate 0
    // whenever acquisition is not live. sample_rate_hz() also returns 0 then.
    std::size_t copy_recent(float* out, std::size_t max_samples);
    // Incremental recording only: preserves invalid slots and RDATA read-time
    // timestamps. False on stale/faulted data or overwritten cursor. through_us
    // is a safe drained watermark only when the cursor reaches the live end.
    bool copy_since(std::uint32_t& cursor, EmgTimedSample* out, std::size_t capacity,
                    std::size_t& copied, std::int64_t& through_us);

    // Total sample slots so far (fresh + missed). A marker for "now" in the
    // sample stream, e.g. at the moment a pulse is fired.
    std::uint32_t sample_count() const { return total_; }

    bool running() const;
    bool error() const;
    EmgStats stats() const;
    EmgStartError last_start_error() const { return start_error_; }
#if NMT_EMG_TIMING
    // No output until timer/worker/ADC ownership is completely released.
    bool export_timing(FILE* output, const char* identity, const char* comparison);
    void record_refresh(std::int64_t elapsed_us);
#endif

  private:
    static bool on_alarm(gptimer_handle_t, const gptimer_alarm_event_data_t*, void* arg);
    static void task_entry(void* arg);
    void run();
    void push(float mv);
    bool live_locked() const;
    bool stop_locked(); // caller holds control_mutex_
    std::size_t copy_locked(float* out, std::size_t max_samples);

    Ads122c04& adc_;
    i2c_master_bus_handle_t bus_;
    ads122c04::Mux mux_;
    float gain_;
    int worker_core_;
    float vref_v_ = ads122c04::kInternalRefV;
    std::atomic<EmgStartError> start_error_{EmgStartError::None};

    gptimer_handle_t timer_ = nullptr;
    TaskHandle_t task_ = nullptr;
    SemaphoreHandle_t exited_ = nullptr;
    std::atomic<bool> running_{false};
    std::atomic<bool> error_{false};
    std::atomic<bool> stop_requested_{false};
    bool timer_enabled_ = false;
    bool timer_started_ = false;
    bool adc_dirty_ = false; // remains true until POWERDOWN succeeds
    std::uint8_t startup_counter_ = 0;
    std::int64_t last_fresh_us_ = 0;
    mutable std::mutex control_mutex_; // serializes start/stop; never taken by worker

    mutable std::mutex mutex_;  // guards ring_, total_ and stats_
    std::vector<float, EmgRingAllocator<float>> ring_;
    std::vector<std::int64_t, EmgRingAllocator<std::int64_t>> times_;
    std::atomic<std::uint32_t> total_{0};
    EmgStats stats_;
#if NMT_EMG_TIMING
    std::unique_ptr<timing::Data> timing_;
    std::atomic<std::uint32_t> alarm_us_{0};
    std::atomic<int> alarm_core_{-1};
    std::atomic<bool> alarm_seen_{false};
    timing::Counts timing_counts() const;
#endif
};

}  // namespace shield

#endif  // NMT_SHIELD_SHIELD_EMG_HPP
