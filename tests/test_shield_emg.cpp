#include <cmath>
#include <cstdint>
#include <functional>
#include <cstdio>
#include <string>
#include "unity.h"
#include "shield/shield_emg.hpp"
#include "shield/sample_math.hpp"

using namespace shield;
using namespace shield::ads122c04;
namespace {
struct Pause {};
struct Suspended {};
bool task_alive;
std::int64_t now;
int timer_failure, creates, powerdowns, reads, register_reads, polls_left, poll_us;
unsigned notifications=1;
int read_delay_us=0;
bool join_timeout, powerdown_fail, freeze_counter, ready, read_fail, task_fail, monitor_fail;
bool configure_fail, start_fail, semaphore_fail, semaphore_token;
std::uint8_t counter;
std::int32_t code;
void (*worker)(void*);
void* worker_arg;
std::function<void()> notification_hook;
gptimer_event_callbacks_t alarm_callbacks{};
void* alarm_arg=nullptr;
void reset() {
    now=1000;timer_failure=creates=powerdowns=reads=register_reads=polls_left=0;poll_us=400;
    join_timeout=powerdown_fail=freeze_counter=read_fail=task_fail=monitor_fail=false;
    configure_fail=start_fail=semaphore_fail=semaphore_token=false;ready=true;
    counter=254;code=12345;worker=nullptr;worker_arg=nullptr;
    task_alive=false;notification_hook={};
    notifications=1;read_delay_us=0;
    alarm_callbacks={};alarm_arg=nullptr;
}
void pump(int n,int interval=400) {
    polls_left=n;poll_us=interval;
    try {worker(worker_arg);} catch (const Pause&) {} catch (const Suspended&) {}
}
void test_clipping_survives_both_window_interfaces() {
    for (auto rail : {0x7fffff,-0x800000}) {
        reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
        code=rail;TEST_ASSERT_TRUE(emg.start());
        float out[4];TEST_ASSERT_EQUAL(1,emg.copy_recent(out,4));TEST_ASSERT_TRUE(std::isnan(out[0]));
        TEST_ASSERT_EQUAL(-1,emg.read_window(out,4));TEST_ASSERT_EQUAL(1,emg.stats().clipped);
        code=123; pump(1);
        TEST_ASSERT_EQUAL(-1,emg.read_window(out,4));
        TEST_ASSERT_TRUE(emg.stop());
    }
}
void test_start_discards_old_result_and_counter_wrap_is_fresh() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain2Ain3,97.5f);
    TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_EQUAL(2,reads);TEST_ASSERT_TRUE(register_reads>0);
    TEST_ASSERT_EQUAL(static_cast<int>(Mux::Ain2Ain3),static_cast<int>(adc.config().mux));
    float value;TEST_ASSERT_EQUAL(1,emg.read_window(&value,1));
    TEST_ASSERT_FLOAT_WITHIN(0.00001f,electrode_mv(code,2.048f,97.5f),value);
    TEST_ASSERT_EQUAL(0,emg.sample_rate_hz()); // never invent a nominal live rate
    pump(1);TEST_ASSERT_EQUAL(2,emg.stats().fresh);TEST_ASSERT_EQUAL(0,emg.stats().missed);
    TEST_ASSERT_TRUE(emg.stop());
}
void test_start_rejects_unchanged_counter_or_missing_drdy() {
    for (int mode=0;mode<2;++mode) {
        reset();freeze_counter=mode==0;ready=mode==0;
        Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
        TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_EQUAL(static_cast<int>(EmgStartError::FreshTimeout),static_cast<int>(emg.last_start_error()));
        TEST_ASSERT_EQUAL(0,creates);TEST_ASSERT_EQUAL(1,powerdowns);TEST_ASSERT_EQUAL(0,emg.sample_count());
        float value;TEST_ASSERT_EQUAL(0,emg.copy_recent(&value,1));TEST_ASSERT_TRUE(emg.stop());
    }
}
void test_stalled_worker_cannot_publish_old_rate_or_samples() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());pump(2600);
    TEST_ASSERT_TRUE(emg.sample_rate_hz()>0);
    now+=20000;
    TEST_ASSERT_FALSE(emg.running());TEST_ASSERT_TRUE(emg.error());
    TEST_ASSERT_EQUAL(0,emg.sample_rate_hz());TEST_ASSERT_EQUAL(0,emg.stats().measured_sps);
    float value;TEST_ASSERT_EQUAL(-1,emg.read_window(&value,1));TEST_ASSERT_EQUAL(0,emg.copy_recent(&value,1));
    auto fresh=emg.stats().fresh; pump(1,128000);TEST_ASSERT_EQUAL(fresh,emg.stats().fresh);
    TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_TRUE(emg.stop());
    TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_EQUAL(1,emg.sample_count());TEST_ASSERT_EQUAL(0,emg.sample_rate_hz());
    TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_FALSE(emg.running());TEST_ASSERT_EQUAL(0,emg.copy_recent(&value,1));
}
void test_frozen_adc_counter_is_stale_even_when_bus_responds() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());freeze_counter=true;pump(60);
    TEST_ASSERT_TRUE(emg.error());TEST_ASSERT_FALSE(emg.running());TEST_ASSERT_EQUAL(1,emg.stats().fresh);
    TEST_ASSERT_TRUE(emg.stop());
}
void test_worker_exit_timeout_retains_owner_and_defers_powerdown() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());join_timeout=true;
    TEST_ASSERT_FALSE(emg.stop());TEST_ASSERT_EQUAL(0,powerdowns);
    TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_EQUAL(1,creates);
    // Worker exits after the first join deadline. It must remain a valid task
    // until a later stop consumes the acknowledgment and deletes it.
    pump(0);TEST_ASSERT_TRUE(task_alive);
    join_timeout=false;TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_EQUAL(1,powerdowns);
    TEST_ASSERT_FALSE(task_alive);
    TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_EQUAL(2,creates);TEST_ASSERT_TRUE(emg.stop());
}
void test_powerdown_failure_blocks_restart_until_explicit_cleanup() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());powerdown_fail=true;TEST_ASSERT_FALSE(emg.stop());
    TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_TRUE(emg.error());TEST_ASSERT_EQUAL(1,creates);
    powerdown_fail=false;TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_TRUE(emg.stop());
}
void test_partial_timer_failures_and_cleanup_retries() {
    for (int phase=1;phase<=8;++phase) {
        reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
        if (phase<=5) {timer_failure=phase;TEST_ASSERT_FALSE(emg.start());}
        else {TEST_ASSERT_TRUE(emg.start());timer_failure=phase;TEST_ASSERT_FALSE(emg.stop());TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_EQUAL(0,powerdowns);}
        timer_failure=0;TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_TRUE(emg.stop());
    }
}
void test_start_failures_power_down_and_no_resources_never_publish() {
    for (int phase=0;phase<6;++phase) {
        reset();monitor_fail=phase==0;configure_fail=phase==1;start_fail=phase==2;
        read_fail=phase==3;task_fail=phase==4;semaphore_fail=phase==5;
        Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
        TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_FALSE(emg.running());TEST_ASSERT_EQUAL(0,emg.sample_rate_hz());
        float value;TEST_ASSERT_EQUAL(0,emg.copy_recent(&value,1));
        TEST_ASSERT_EQUAL(phase==5?0:1,powerdowns);TEST_ASSERT_TRUE(emg.stop());
    }
}
void test_two_read_errors_latch_and_invalidate_windows() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());read_fail=true;pump(2);
    TEST_ASSERT_EQUAL(2,emg.stats().bus_errors);TEST_ASSERT_TRUE(emg.error());
    float value;TEST_ASSERT_EQUAL(-1,emg.read_window(&value,1));TEST_ASSERT_TRUE(emg.stop());
}
void test_worker_clipping_and_missed_slots_stay_invalid() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());counter+=2;code=0x7fffff;pump(1);
    float values[8];TEST_ASSERT_EQUAL(4,emg.copy_recent(values,8));
    TEST_ASSERT_FALSE(std::isnan(values[0]));
    for(int i=1;i<4;++i)TEST_ASSERT_TRUE(std::isnan(values[i]));
    TEST_ASSERT_EQUAL(2,emg.stats().missed);TEST_ASSERT_EQUAL(1,emg.stats().clipped);
    TEST_ASSERT_EQUAL(-1,emg.read_window(values,8));
    code=42;pump(1);
    TEST_ASSERT_EQUAL(-1,emg.read_window(values,8)); // later good data cannot erase validity
    TEST_ASSERT_EQUAL(1,emg.read_window(values,1));
    TEST_ASSERT_TRUE(emg.stop());
}
void test_failed_start_with_failed_powerdown_keeps_adc_ownership() {
    reset();monitor_fail=true;powerdown_fail=true;
    Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_FALSE(emg.start());monitor_fail=false;
    TEST_ASSERT_FALSE(emg.start());TEST_ASSERT_EQUAL(0,creates);
    TEST_ASSERT_FALSE(emg.stop());powerdown_fail=false;TEST_ASSERT_TRUE(emg.stop());
    TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_TRUE(emg.stop());
}
void test_incremental_recording_preserves_invalid_slots_and_detects_overwrite() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());std::uint32_t cursor=0;EmgTimedSample out[4];std::size_t n=0;std::int64_t through=0;
    TEST_ASSERT_TRUE(emg.copy_since(cursor,out,4,n,through));TEST_ASSERT_EQUAL(1,n);
    TEST_ASSERT_EQUAL(0,out[0].index);TEST_ASSERT_EQUAL(now,out[0].us);TEST_ASSERT_EQUAL(now,through);
    code=0x7fffff;pump(1);TEST_ASSERT_TRUE(emg.copy_since(cursor,out,4,n,through));
    TEST_ASSERT_TRUE(std::isnan(out[0].mv));TEST_ASSERT_EQUAL(1,out[0].index);
    pump(8300);cursor=0;TEST_ASSERT_FALSE(emg.copy_since(cursor,out,4,n,through));
    TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_FALSE(emg.copy_since(cursor,out,4,n,through));
}
void test_recording_watermark_waits_until_cursor_is_drained() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());pump(3);std::uint32_t cursor=0;EmgTimedSample out[1];std::size_t n=0;std::int64_t through=0;
    for(unsigned i=0;i<4;++i){TEST_ASSERT_TRUE(emg.copy_since(cursor,out,1,n,through));
        TEST_ASSERT_EQUAL(1,n);TEST_ASSERT_EQUAL(i,out[0].index);
        if(i<3)TEST_ASSERT_EQUAL(0,through);else TEST_ASSERT_EQUAL(now,through);}
    TEST_ASSERT_TRUE(emg.stop());
}
void test_cumulative_misses_can_coexist_with_normal_recent_rate_and_reset_on_restart() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());
    // Synthetic ADC: two conversions per 1 ms gap, but only the latest read.
    // Each read_data stub advances once; inject the other conversion explicitly.
    int step=0;notification_hook=[&]{if(step++<163){++counter;poll_us=1000;}else poll_us=500;};
    // More than two clean reporting windows: recent SPS recovers, lifetime
    // misses must remain visible. This is not a measured hardware sample rate.
    // One continuous run(): repeated pump() calls unwind the worker's local
    // counter/window state and are not a simulation of coroutine resumption.
    pump(163+4200,500);notification_hook={};auto live=emg.stats();
    TEST_ASSERT_EQUAL(163,live.missed);TEST_ASSERT_FLOAT_WITHIN(.01f,2000.0f,live.measured_sps);
    TEST_ASSERT_EQUAL(0,live.bus_errors);TEST_ASSERT_EQUAL(0,live.clipped);
    TEST_ASSERT_EQUAL(live.fresh+live.missed,emg.sample_count());
    TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_EQUAL(163,emg.stats().missed);TEST_ASSERT_EQUAL_FLOAT(0,emg.stats().measured_sps);
    TEST_ASSERT_TRUE(emg.start());auto restarted=emg.stats();
    TEST_ASSERT_EQUAL(0,restarted.missed);TEST_ASSERT_EQUAL(0,restarted.duplicates);TEST_ASSERT_EQUAL(1,restarted.fresh);
    TEST_ASSERT_EQUAL_FLOAT(0,restarted.measured_sps);TEST_ASSERT_EQUAL(1,emg.sample_count());TEST_ASSERT_TRUE(emg.stop());
}
void test_short_scheduling_gap_inserts_invalid_slots_without_transport_error() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());int step=0;
    // Eight conversions in a 4 ms interval: seven unavailable results plus
    // the fresh result. The scheduler delay is injected, not attributed to UI.
    notification_hook=[&]{poll_us=500;if(step++==4){counter+=7;poll_us=4000;}};
    pump(5,500);notification_hook={};auto s=emg.stats();
    TEST_ASSERT_EQUAL(7,s.missed);TEST_ASSERT_EQUAL(0,s.bus_errors);TEST_ASSERT_EQUAL(0,s.clipped);TEST_ASSERT_TRUE(emg.running());
    float values[20];TEST_ASSERT_EQUAL(13,emg.copy_recent(values,20));
    for(int i=5;i<12;++i)TEST_ASSERT_TRUE(std::isnan(values[i]));
    TEST_ASSERT_FALSE(std::isnan(values[12]));TEST_ASSERT_EQUAL(-1,emg.read_window(values,20));
    // Beyond freshness limit, fail closed before accepting a wrapped/jumped
    // counter. The missed counter is not a complete count of a terminal stall.
    counter+=41;pump(1,21000);TEST_ASSERT_TRUE(emg.error());TEST_ASSERT_FALSE(emg.running());
    TEST_ASSERT_EQUAL(7,emg.stats().missed);TEST_ASSERT_EQUAL(0,emg.stats().bus_errors);
    TEST_ASSERT_EQUAL(0,emg.copy_recent(values,20));TEST_ASSERT_EQUAL_FLOAT(0,emg.sample_rate_hz());TEST_ASSERT_TRUE(emg.stop());
}
void test_display_snapshot_does_not_read_adc_consume_samples_or_reset_counters() {
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    TEST_ASSERT_TRUE(emg.start());pump(600,500);auto before=emg.stats();auto slots=emg.sample_count();int adc_reads=reads;
    float frame[512];
    for(int i=0;i<100;++i){TEST_ASSERT_EQUAL(512,emg.copy_recent(frame,512));(void)emg.stats();TEST_ASSERT_TRUE(emg.running());TEST_ASSERT_FALSE(emg.error());}
    auto after=emg.stats();TEST_ASSERT_EQUAL(adc_reads,reads);TEST_ASSERT_EQUAL(slots,emg.sample_count());
    TEST_ASSERT_EQUAL(before.fresh,after.fresh);TEST_ASSERT_EQUAL(before.missed,after.missed);
    TEST_ASSERT_TRUE(emg.stop());
}
#if NMT_EMG_TIMING
std::string contents(FILE* f){std::fflush(f);std::rewind(f);std::string s;char b[512];while(auto n=std::fread(b,1,sizeof(b),f))s.append(b,n);return s;}
void test_timing_storage_is_bounded_and_keeps_final_aligned_counts(){
    timing::Data d;
    for(unsigned i=0;i<timing::Data::capacity+10;++i){
        d.wake(1000+i*500,3);d.advance(2);d.observe(timing::Read,125);
        d.checkpoint(i*1000000LL,{i,2*i,3*i,4*i,0,0});
    }
    TEST_ASSERT_EQUAL(timing::Data::capacity,d.size);TEST_ASSERT_EQUAL(10,d.omitted);
    d.checkpoint(999999999,{999,8,7,6,5,4},true);
    TEST_ASSERT_TRUE(d.finished);TEST_ASSERT_EQUAL(999,d.final.counts.fresh);TEST_ASSERT_EQUAL(8,d.final.counts.missed);
    TEST_ASSERT_EQUAL(390,d.final.notifications);TEST_ASSERT_EQUAL(260,d.final.coalesced);
    TEST_ASSERT_EQUAL(130,d.hist[timing::Read].count);TEST_ASSERT_EQUAL(130,d.hist[timing::Read].buckets[2]);
    TEST_ASSERT_EQUAL(130,d.advances[2]);TEST_ASSERT_EQUAL(125,d.hist[timing::Read].max_us);
    std::uint32_t saturated=UINT32_MAX-1;timing::add(saturated,3);TEST_ASSERT_EQUAL(UINT32_MAX,saturated);
}
void test_timing_export_waits_for_complete_cleanup_and_resets_on_restart(){
    reset();Ads122c04 adc(nullptr,0x40,400000);ShieldEmg emg(adc,nullptr,Mux::Ain0Ain1,97.5f);
    FILE* f=std::tmpfile();TEST_ASSERT_NOT_NULL(f);TEST_ASSERT_TRUE(emg.start());
    int step=0;notifications=3;read_delay_us=125;
    notification_hook=[&]{if(step++<3)++counter;else freeze_counter=true;alarm_callbacks.on_alarm(nullptr,nullptr,alarm_arg);};
    pump(4,500);notification_hook={};freeze_counter=false;
    emg.record_refresh(1200);TEST_ASSERT_FALSE(emg.export_timing(f,"identity","test"));TEST_ASSERT_EQUAL(0,std::ftell(f));
    join_timeout=true;TEST_ASSERT_FALSE(emg.stop());TEST_ASSERT_FALSE(emg.export_timing(f,"identity","test"));
    join_timeout=false;powerdown_fail=true;TEST_ASSERT_FALSE(emg.stop());TEST_ASSERT_FALSE(emg.export_timing(f,"identity","test"));
    powerdown_fail=false;TEST_ASSERT_TRUE(emg.stop());TEST_ASSERT_TRUE(emg.export_timing(f,"identity","test"));
    auto text=contents(f);TEST_ASSERT_TRUE(text.find(",4,3,1,4,0,0,12,8,3,")!=std::string::npos);
    TEST_ASSERT_TRUE(text.find("histogram,read,4,500,125,")!=std::string::npos);
    TEST_ASSERT_TRUE(text.find("histogram,latest_alarm_to_wake_observation,4,2000,500,")!=std::string::npos);
    TEST_ASSERT_TRUE(text.find("histogram,gui_refresh,1,1200,1200,")!=std::string::npos);
    TEST_ASSERT_TRUE(text.find("counter_advance,2,3")!=std::string::npos);
    TEST_ASSERT_TRUE(text.find("counter_advance,0,1")!=std::string::npos);
    TEST_ASSERT_TRUE(text.find("NMT_TIMING_END,1")!=std::string::npos);std::fclose(f);
    read_delay_us=0;TEST_ASSERT_TRUE(emg.start());TEST_ASSERT_TRUE(emg.stop());
    f=std::tmpfile();TEST_ASSERT_NOT_NULL(f);TEST_ASSERT_TRUE(emg.export_timing(f,"identity","restart"));
    text=contents(f);TEST_ASSERT_TRUE(text.find("histogram,read,0,0,0,")!=std::string::npos);std::fclose(f);
    f=std::fopen(__FILE__,"r");TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_FALSE(emg.export_timing(f,"identity","write_failure"));std::fclose(f);
}
#endif
}

// A deterministic scheduler: pump() executes production worker polling until
// its next suspended notification. Join executes its stop/acknowledgment path.
// This tests driver behavior, not FreeRTOS scheduling or peripheral timing.
std::int64_t esp_timer_get_time(){return now;}
SemaphoreHandle_t xSemaphoreCreateBinary(){return semaphore_fail?nullptr:reinterpret_cast<void*>(1);}
void vSemaphoreDelete(SemaphoreHandle_t){}
void xSemaphoreGive(SemaphoreHandle_t){semaphore_token=true;}
BaseType_t xSemaphoreTake(SemaphoreHandle_t,TickType_t){
    if(join_timeout)return pdFALSE;
    if(!semaphore_token && worker) {try {worker(worker_arg);} catch(const Suspended&) {}}
    bool got=semaphore_token;semaphore_token=false;return got?pdTRUE:pdFALSE;
}
BaseType_t xTaskCreatePinnedToCore(void(*fn)(void*),const char*,unsigned,void* arg,int,TaskHandle_t* out,int){
    if(task_fail)return 0;
    TEST_ASSERT_FALSE(task_alive);task_alive=true;
    ++creates;worker=fn;worker_arg=arg;*out=reinterpret_cast<void*>(1);return pdPASS;
}
unsigned ulTaskNotifyTake(BaseType_t,TickType_t){if(polls_left--<=0)throw Pause{};if(notification_hook)notification_hook();now+=poll_us;return notifications;}
void xTaskNotifyGive(TaskHandle_t){TEST_ASSERT_TRUE(task_alive);}
void vTaskNotifyGiveFromISR(TaskHandle_t,BaseType_t*){}
void vTaskDelete(TaskHandle_t){TEST_ASSERT_TRUE(task_alive);task_alive=false;}
void vTaskSuspend(TaskHandle_t){throw Suspended{};}
void vTaskDelay(TickType_t ticks){now+=ticks*1000;}
esp_err_t i2c_master_bus_reset(i2c_master_bus_handle_t){return ESP_OK;}
esp_err_t gptimer_new_timer(const gptimer_config_t*,gptimer_handle_t* out){if(timer_failure==1)return ESP_FAIL;*out=reinterpret_cast<void*>(1);return ESP_OK;}
esp_err_t gptimer_register_event_callbacks(gptimer_handle_t,const gptimer_event_callbacks_t* cb,void* arg){alarm_callbacks=*cb;alarm_arg=arg;return timer_failure==2?ESP_FAIL:ESP_OK;}
esp_err_t gptimer_set_alarm_action(gptimer_handle_t,const gptimer_alarm_config_t*){return timer_failure==3?ESP_FAIL:ESP_OK;}
esp_err_t gptimer_enable(gptimer_handle_t){return timer_failure==4?ESP_FAIL:ESP_OK;}
esp_err_t gptimer_start(gptimer_handle_t){return timer_failure==5?ESP_FAIL:ESP_OK;}
esp_err_t gptimer_stop(gptimer_handle_t){return timer_failure==6?ESP_FAIL:ESP_OK;}
esp_err_t gptimer_disable(gptimer_handle_t){return timer_failure==7?ESP_FAIL:ESP_OK;}
esp_err_t gptimer_del_timer(gptimer_handle_t){return timer_failure==8?ESP_FAIL:ESP_OK;}
namespace shield {
Ads122c04::Ads122c04(i2c_master_bus_handle_t bus,std::uint8_t address,std::uint32_t hz):bus_(bus),address_(address),scl_hz_(hz){}
Ads122c04::~Ads122c04()=default;
esp_err_t Ads122c04::read_single(Mux,Vref,std::int32_t* out){*out=5120000;return monitor_fail?ESP_FAIL:ESP_OK;}
esp_err_t Ads122c04::configure(const Config& cfg){cfg_=cfg;return configure_fail?ESP_FAIL:ESP_OK;}
esp_err_t Ads122c04::start(){return start_fail?ESP_FAIL:ESP_OK;}
esp_err_t Ads122c04::powerdown(){++powerdowns;return powerdown_fail?ESP_FAIL:ESP_OK;}
esp_err_t Ads122c04::read_register(std::uint8_t,std::uint8_t* out){++register_reads;*out=ready?kReg2DrdyBit:0;return ESP_OK;}
esp_err_t Ads122c04::read_data(std::int32_t* out,std::uint8_t* count){
    ++reads;if(!freeze_counter)++counter;*count=counter;
    now+=read_delay_us;
    *out=reads==1?4000000:code;return read_fail?ESP_FAIL:ESP_OK;
}
}
void setUp(){}
void tearDown(){}
int main(){UNITY_BEGIN();
    RUN_TEST(test_clipping_survives_both_window_interfaces);
    RUN_TEST(test_start_discards_old_result_and_counter_wrap_is_fresh);
    RUN_TEST(test_start_rejects_unchanged_counter_or_missing_drdy);
    RUN_TEST(test_stalled_worker_cannot_publish_old_rate_or_samples);
    RUN_TEST(test_frozen_adc_counter_is_stale_even_when_bus_responds);
    RUN_TEST(test_worker_exit_timeout_retains_owner_and_defers_powerdown);
    RUN_TEST(test_powerdown_failure_blocks_restart_until_explicit_cleanup);
    RUN_TEST(test_partial_timer_failures_and_cleanup_retries);
    RUN_TEST(test_start_failures_power_down_and_no_resources_never_publish);
    RUN_TEST(test_two_read_errors_latch_and_invalidate_windows);
    RUN_TEST(test_worker_clipping_and_missed_slots_stay_invalid);
    RUN_TEST(test_failed_start_with_failed_powerdown_keeps_adc_ownership);
    RUN_TEST(test_incremental_recording_preserves_invalid_slots_and_detects_overwrite);
    RUN_TEST(test_recording_watermark_waits_until_cursor_is_drained);
    RUN_TEST(test_cumulative_misses_can_coexist_with_normal_recent_rate_and_reset_on_restart);
    RUN_TEST(test_short_scheduling_gap_inserts_invalid_slots_without_transport_error);
    RUN_TEST(test_display_snapshot_does_not_read_adc_consume_samples_or_reset_counters);
#if NMT_EMG_TIMING
    RUN_TEST(test_timing_storage_is_bounded_and_keeps_final_aligned_counts);
    RUN_TEST(test_timing_export_waits_for_complete_cleanup_and_resets_on_restart);
#endif
    return UNITY_END();}
