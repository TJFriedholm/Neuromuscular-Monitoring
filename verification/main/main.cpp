// Two-tab PC-supervised prototype. Every build excludes physical stimulation.
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nmt_board/controls.hpp"
#include "shield/board.hpp"
#include "verification/pc_link.hpp"
#include "verification/preview.hpp"
#include "verification_view.hpp"
#if NMT_PROTOTYPE_DEMO
#include "sim_device/sim_device.hpp"
#else
#include "shield/shield_emg.hpp"
#endif

namespace {
namespace pc=verification::pc;
using verification::State;
constexpr char kPlan[]="1832b7dd9e71b3b9bda519cdb1ed60547a6fee1dc6069923d04ccfebff1b0d1d";
constexpr std::size_t kCapacity=120000;
static_assert(CONFIG_BSP_I2C_NUM==shield::kBoardI2cPort,"BSP owns I2C1");
static_assert(shield::kFrontEndGain==47.5f,"Reviewed measured gain");
std::mutex mutex,tx_mutex;
pc::Link logger;
std::uint32_t tx_sequence=0;
char identity[200]{},elf_sha[65]{};
verification::VerificationView view;
int selected_test=14;
std::uint64_t now_ms(){return static_cast<std::uint64_t>(esp_timer_get_time()/1000);}
bool send_frame(const char* type,const std::string& payload,bool wait=false){
    std::unique_lock<std::mutex> tx(tx_mutex,std::defer_lock);
    if(wait)tx.lock();else if(!tx.try_lock())return false;
    pc::Frame frame;
    {std::lock_guard<std::mutex> lock(mutex);frame={type,logger.session(),payload,tx_sequence++};}
    auto line=pc::encode(frame);if(line.empty())return false;
    return std::fwrite(line.data(),1,line.size(),stdout)==line.size()&&std::fflush(stdout)==0;
}
#if NMT_PROTOTYPE_DEMO
sim::SimDevice simulation;
const char* scenario="alternating (0.87 / 0.97)";
void run(){std::lock_guard<std::mutex> lock(mutex);if(logger.check_only())return;simulation.stop();simulation.acknowledge_fault();scenario=sim::name(simulation.next_blockade());simulation.start();}
void stop(){std::lock_guard<std::mutex> lock(mutex);simulation.stop();}
void refresh(lv_timer_t*){
    std::lock_guard<std::mutex> lock(mutex);
    static verification::ViewSnapshot s;static std::int32_t uv[verification::Signal::kPoints];static float mv[verification::Signal::kPoints];
    simulation.tick(static_cast<std::uint32_t>(now_ms()));auto snap=simulation.snapshot();simulation.trace(uv,verification::Signal::kPoints);
    for(unsigned i=0;i<verification::Signal::kPoints;++i)mv[i]=uv[i]/1000.0f;
    bool active=snap.monitor.state!=safety::State::Idle&&snap.monitor.state!=safety::State::Fault;
    s.demo=true;s.link_check=logger.check_only();s.pc_connected=logger.connected(now_ms());s.selected_test=selected_test;s.signal=verification::present_signal(active,active,snap.monitor.state==safety::State::Fault,active?verification::Signal::kPoints/3.0f:0,mv,active?verification::Signal::kPoints:0);
    s.monitor={};s.monitor.tof_available=snap.monitor.has_measurement;s.monitor.ratio_available=snap.monitor.has_measurement&&snap.monitor.tof.ratio_valid;s.monitor.count=snap.monitor.tof.count;s.monitor.ratio=snap.monitor.tof.ratio;
    for(int i=0;i<4;++i)s.monitor.amps_mv[i]=snap.monitor.amps_mv[i];
    std::snprintf(s.note,sizeof(s.note),"%s",scenario);
    // Do not advance the scenario while drawing. Scenario changes only on Run.
    view.show(s);
}
#else
struct Request {enum Action{Start,Preview,Export,Stop} action;double reference,uncertainty;bool replace=false;char ids[160],run[49];};
QueueHandle_t requests=nullptr;
std::atomic<bool> cancel{false},transfer_abort{false},link_lost{false};
bool busy=false,clean=true,exporting=false,acquiring=false,host_saved=false,transfer_complete=false;
bool previewing=false,preview_fault=false;
void drop_logger_locked(){logger.drop();if(!previewing){link_lost=cancel=true;transfer_abort=true;}}
pc::Config retained,pending;
char note[180]="PC configuration and live logger handshake required. No reference values supplied by default.";
shield::ShieldEmg* emg=nullptr;
shield::Ads122c04* adc=nullptr;
verification::Test14* recording=nullptr;
verification::Sample* storage=nullptr;
bool terminal(){auto state=recording->state();return state!=State::Setup&&state!=State::Recording;}
bool eligible(){return logger.can_run(now_ms())&&!busy&&!exporting&&clean&&(recording->state()==State::Setup||host_saved);}
bool stop_acquisition(bool recording_cleanup=false){
    bool ok=emg->stop();std::lock_guard<std::mutex> lock(mutex);clean=ok;
    if(!ok){if(recording_cleanup&&recording->state()!=State::Setup)recording->fail("Cleanup failed; restart/export blocked; STOP retries");std::snprintf(note,sizeof(note),"Cleanup failed; retained ownership. STOP retries; restart/export blocked.");}
    return ok;
}
bool start_run(){
    Request r{};r.action=Request::Start;
    {std::lock_guard<std::mutex> lock(mutex);if(!eligible())return false;
     auto c=logger.config();r.reference=c.reference;r.uncertainty=c.uncertainty;std::snprintf(r.ids,sizeof(r.ids),"%s",c.ids.c_str());std::snprintf(r.run,sizeof(r.run),"%s",c.run.c_str());
     r.replace=host_saved;pending=c;logger.consume();busy=acquiring=true;preview_fault=false;cancel=false;link_lost=false;transfer_abort=false;selected_test=14;}
    if(xQueueSend(requests,&r,0)!=pdTRUE){std::lock_guard<std::mutex> lock(mutex);busy=acquiring=false;logger.drop();std::snprintf(note,sizeof(note),"Run queue failed; previous RAM and metadata retained; re-handshake required.");return false;}return true;
}
void run(){start_run();}
bool can_preview(){return verification::preview_permitted(busy,exporting,clean,logger.check_only());}
void start_preview(){
    Request r{};r.action=Request::Preview;
    {std::lock_guard<std::mutex> lock(mutex);if(!verification::reserve_preview(logger,busy,exporting,clean))return;
     // Invalidate ordinary recording sessions; old-client failure/STOP traffic
     // then cannot take ownership of this independent local preview.
     busy=acquiring=previewing=true;preview_fault=false;
     cancel=false;link_lost=false;transfer_abort=false;
     std::snprintf(note,sizeof(note),"Preview starting: actual EMG only; no recording or accuracy claim.");}
    if(xQueueSend(requests,&r,0)!=pdTRUE){std::lock_guard<std::mutex> lock(mutex);busy=acquiring=previewing=false;preview_fault=true;std::snprintf(note,sizeof(note),"Preview queue failed; no acquisition started. STOP remains available.");}
}
void stop(){
    cancel=true;transfer_abort=true;std::lock_guard<std::mutex> lock(mutex);
    if(exporting){std::snprintf(note,sizeof(note),"STOP: acquisition is stopped; transfer cancelled, RAM retained.");return;}
    if(!busy){Request r{};r.action=Request::Stop;busy=true;
     if(xQueueSend(requests,&r,0)!=pdTRUE){busy=false;std::snprintf(note,sizeof(note),"STOP cleanup queue failed; start remains subject to cleanup status. Retry STOP.");}}
}
bool queue_export(){
    Request r{};r.action=Request::Export;
    {std::lock_guard<std::mutex> lock(mutex);if(busy||exporting||!clean||!terminal()||!logger.ready(now_ms())||retained.canonical!=logger.config().canonical)return false;logger.consume();exporting=true;transfer_abort=false;}
    if(xQueueSend(requests,&r,0)==pdTRUE){return true;}
    std::lock_guard<std::mutex> lock(mutex);exporting=false;return false;
}
struct Transfer {std::size_t bytes=0;std::uint32_t crc=0;};
int csv_write(void* cookie,const char* data,int n){
    auto& t=*static_cast<Transfer*>(cookie);
    for(int offset=0;offset<n;){
        {std::lock_guard<std::mutex> lock(mutex);if(transfer_abort.load()||!logger.ready(now_ms()))return -1;}
        int count=std::min(192,n-offset);std::string payload(data+offset,static_cast<std::size_t>(count));
        if(!send_frame("DATA",payload,true))return -1;
        t.crc=pc::crc32(payload.data(),payload.size(),t.crc);t.bytes+=payload.size();offset+=count;
    }return n;
}
void transfer(){
    Transfer t;bool ok=send_frame("CSVBEGIN",retained.run,true);
    FILE* output=ok?funopen(&t,nullptr,csv_write,nullptr,nullptr):nullptr;
    if(!output)ok=false;
    if(output){ok=setvbuf(output,nullptr,_IOFBF,1024)==0;if(ok)ok=recording->export_csv(output,identity,retained.ids.c_str(),kPlan,clean);if(std::fclose(output)!=0)ok=false;}
    char proof[64];std::snprintf(proof,sizeof(proof),"%lu:%08lx",static_cast<unsigned long>(t.bytes),static_cast<unsigned long>(t.crc));
    if(ok){{std::lock_guard<std::mutex> lock(mutex);logger.transferred(t.bytes,t.crc);}ok=send_frame("DONE",proof,true);}
    {std::lock_guard<std::mutex> lock(mutex);exporting=false;transfer_complete=ok;
     std::snprintf(note,sizeof(note),ok?"Device transfer complete. Host saving is separate; awaiting durable-save acknowledgment.":"Transfer interrupted/failed. Host not saved; RAM retained. Reconnect same config with --recover.");}
    if(!ok)send_frame("ERROR","transfer_failed_RAM_retained");
}
struct PreviewBackend {
#if NMT_EMG_TIMING
    bool driver_attempted=false;
#endif
    const char* failure="EMG startup/freshness validation failed";
    bool allowed(){std::lock_guard<std::mutex> lock(mutex);return previewing&&busy&&clean&&!logger.check_only()&&!cancel.load();}
    bool cancelled(){return cancel.load();}
    bool start(){
        if(cancel.load())return false;
        if(adc->reset()!=ESP_OK){failure="ADC reset/identity failed";return false;}
        if(adc->set_scl_hz(400000)!=ESP_OK){failure="ADC bus speed setup failed";return false;}
        if(cancel.load())return false;
#if NMT_EMG_TIMING
        driver_attempted=true;
#endif
        if(!emg->start())return false;
        std::lock_guard<std::mutex> lock(mutex);std::snprintf(note,sizeof(note),"Actual EMG preview; no recording or accuracy claim.");return true;
    }
    bool healthy(){return emg->running()&&!emg->error();}
    void pause(){vTaskDelay(pdMS_TO_TICKS(5));}
    bool stop(){return stop_acquisition(false);}
};
#if NMT_EMG_TIMING
bool timing_preview_pending=false; // control-worker only, never a UI ownership gate
void dump_preview_timing(){
    if(!timing_preview_pending)return;
    // Caller has confirmed complete cleanup. Keep busy asserted during report;
    // export_timing independently checks all ownership and POWERDOWN gates.
    std::lock_guard<std::mutex> tx(tx_mutex);
    if(emg->export_timing(stdout,elf_sha,NMT_PREVIEW_CHART?"preview_chart_on":"preview_chart_off"))
        timing_preview_pending=false;
    else ESP_LOGE("timing","No complete timing report (startup absent or output failed); RAM retained until next start");
}
#endif
void worker(void*){
    for(;;){Request r{};xQueueReceive(requests,&r,portMAX_DELAY);
        if(r.action==Request::Stop){bool ok=stop_acquisition(false);
#if NMT_EMG_TIMING
            if(ok)dump_preview_timing();
#endif
            std::lock_guard<std::mutex> lock(mutex);busy=false;if(ok)std::snprintf(note,sizeof(note),"Acquisition stopped; cleanup complete. Retained Test 14 data unchanged.");continue;}
        if(r.action==Request::Export){transfer();continue;}
        if(r.action==Request::Preview){
            PreviewBackend backend;auto outcome=verification::run_preview(backend);
#if NMT_EMG_TIMING
            timing_preview_pending=backend.driver_attempted;
            if(outcome.clean)dump_preview_timing();
#endif
            std::lock_guard<std::mutex> lock(mutex);busy=acquiring=previewing=false;
            preview_fault=!outcome.clean||outcome.reason==verification::PreviewEnd::StartFailed||outcome.reason==verification::PreviewEnd::AcquisitionFault;
            if(outcome.clean){const char* why=outcome.reason==verification::PreviewEnd::StartFailed?backend.failure:outcome.reason==verification::PreviewEnd::AcquisitionFault?"Acquisition stale or faulted":"Stopped";
                std::snprintf(note,sizeof(note),"Preview: %s; no recording or accuracy claim.",why);}
            continue;
        }
        bool allowed=false;
        {std::lock_guard<std::mutex> lock(mutex);if(r.replace)*recording=verification::Test14(storage,kCapacity);retained=pending;host_saved=transfer_complete=false;
         allowed=clean&&logger.ready(now_ms())&&!cancel.load();
         std::snprintf(note,sizeof(note),"Checking ADC identity and fresh selected-configuration acquisition...");}
        bool ok=allowed&&adc->reset()==ESP_OK&&adc->set_scl_hz(400000)==ESP_OK&&emg->start();
        // Let the sampling task reach steady state before the first window: its
        // first poll after start() can be late, which records a missed sample
        // (Test 14 runs 01, 03-05 on 2026-12-03 failed on sample 1). Samples
        // before `start` are not part of the dataset; any later miss still fails.
        if(ok)vTaskDelay(pdMS_TO_TICKS(50));
        std::int64_t start=esp_timer_get_time();std::uint32_t cursor=0;
        {std::lock_guard<std::mutex> lock(mutex);
         if(!recording->begin(start,r.reference,r.uncertainty)){recording->fail("Invalid session metadata");ok=false;}
         else if(!allowed){if(cancel.load()&&!link_lost.load())recording->cancel();else recording->fail("PC logger/cleanup prerequisite lost before ADC startup");}
         else if(!ok)recording->fail("ADC reset/configuration/fresh startup failed");}
        while(ok){
            {std::lock_guard<std::mutex> lock(mutex);
             if(cancel.load()){if(link_lost.load())recording->fail("PC logger heartbeat lost; partial RAM data retained");else recording->cancel();ok=false;}
             else if(recording->state()!=State::Recording)ok=false;}
            if(!ok)break;
            if(!emg->running()||emg->error()){std::lock_guard<std::mutex> lock(mutex);recording->fail("Acquisition stale or faulted");break;}
            shield::EmgTimedSample samples[256];std::size_t n=0;std::int64_t through=0;
            do {
                if(!emg->copy_since(cursor,samples,256,n,through)){std::lock_guard<std::mutex> lock(mutex);recording->fail("Stale acquisition or overwritten raw stream");ok=false;break;}
                std::lock_guard<std::mutex> lock(mutex);
                if(cancel.load()){if(link_lost.load())recording->fail("PC logger heartbeat lost; partial RAM data retained");else recording->cancel();ok=false;break;}
                for(std::size_t i=0;i<n;++i){if(samples[i].us<start)continue;if(!recording->append({samples[i].us,samples[i].index,samples[i].mv})){ok=false;break;}}
                if(!ok||recording->state()!=State::Recording)break;
                if(through)recording->advance(through);
            }while(!through);
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        stop_acquisition(true);bool save=false;
        {std::lock_guard<std::mutex> lock(mutex);busy=acquiring=false;
         if(clean)std::snprintf(note,sizeof(note),"%s; RAM retained until host durable-save acknowledgment",recording->reason());
         save=clean&&logger.ready(now_ms());if(save){exporting=true;transfer_abort=false;}}
        if(save)transfer();
    }
}
void refresh(lv_timer_t*){
    static verification::ViewSnapshot s;static float samples[verification::Signal::kPoints];
#if NMT_EMG_TIMING
    const auto refresh_begin=esp_timer_get_time();
#endif
    {std::lock_guard<std::mutex> lock(mutex);s.state=recording->state();s.busy=busy;s.clean=clean;s.exporting=exporting;s.requested=acquiring;s.stopping=acquiring&&(cancel.load()||(!previewing&&recording->state()!=State::Recording));s.selected_test=selected_test;
     s.completed=recording->completed();s.samples=recording->size();s.last_pp=s.completed?recording->window(s.completed-1).high-recording->window(s.completed-1).low:0;
     s.previewing=previewing;s.preview_fault=preview_fault;s.can_preview=can_preview();
     s.link_check=logger.check_only();s.pc_connected=logger.connected(now_ms());s.pc_ready=logger.ready(now_ms());s.host_saved=host_saved;s.transfer_complete=transfer_complete;s.can_run=eligible();
     std::snprintf(s.pc_status,sizeof(s.pc_status),s.pc_ready?"PC logger ready / heartbeat valid%s":"PC logger missing or expired / recording disabled",s.pc_ready&&!logger.can_run(now_ms())?"; run consumed":"");std::snprintf(s.note,sizeof(s.note),"%s",note);}
    auto n=emg->copy_recent(samples,verification::Signal::kPoints);auto stats=emg->stats();s.fresh=stats.fresh;s.clipped=stats.clipped;s.missed=stats.missed;s.bus_errors=stats.bus_errors;
    s.signal=verification::present_signal(s.requested&&!s.stopping,emg->running(),emg->error()||s.preview_fault,stats.measured_sps,samples,n);s.monitor={};view.show(s);
#if NMT_EMG_TIMING
    emg->record_refresh(esp_timer_get_time()-refresh_begin);
#endif
}
#endif
void select_test(int n){
    std::lock_guard<std::mutex> lock(mutex);
#if !NMT_PROTOTYPE_DEMO
    if(busy||exporting){return;}
#endif
    selected_test=n;
}
void handle(const pc::Frame& f){
    if(f.type=="HELLO"){
        bool accepted=false;
        {std::scoped_lock lock(tx_mutex,mutex);
#if !NMT_PROTOTYPE_DEMO
         if(busy||exporting)return;
#else
         auto state=simulation.snapshot().monitor.state;
         if(f.payload=="CHECK1"&&state!=safety::State::Idle&&state!=safety::State::Fault)return;
#endif
         accepted=logger.hello(f,now_ms());if(accepted){tx_sequence=0;std::clearerr(stdout);}}
        if(accepted){send_frame("WELCOME",std::string(NMT_PROTOTYPE_DEMO?"DEMO":"REAL_NO_STIM")+"|"+elf_sha,true);}
        return;
    }
    // Check sessions never reach recording/recovery/save dispatch, in either build.
    bool checking=false,ok=false;std::string reply;
    {std::lock_guard<std::mutex> lock(mutex);checking=logger.check_only();
     if(checking){
         auto outcome=logger.check_frame(f,now_ms());
         if(outcome==pc::CheckReply::Ignore)return;
         if(outcome==pc::CheckReply::Probe){ok=true;reply=f.payload+"|NOT_CONFIGURED";}
         if(outcome==pc::CheckReply::Closed){ok=true;reply="NOT_CONFIGURED";}
     }}
    if(checking){send_frame(ok?(f.type=="CHECK"?"CHECKACK":"CHECKCLOSED"):"ERROR",ok?reply:"check_session_only",true);return;}
#if !NMT_PROTOTYPE_DEMO
    {std::lock_guard<std::mutex> lock(mutex);if(f.session!=logger.session())return;if(!logger.accept(f)){drop_logger_locked();return;}}
    if(f.type=="CONFIG"){
        bool ok=false;std::string proof;
        {std::lock_guard<std::mutex> lock(mutex);pc::Config c;
         if(!busy&&!exporting&&pc::configuration(f.payload,c)&&(!terminal()||host_saved||c.canonical==retained.canonical)&&!(terminal()&&host_saved&&c.run==retained.run))ok=logger.configure(f.payload);
         if(ok)proof=logger.proof();}
        send_frame(ok?"CONFIGURED":"ERROR",ok?proof:"metadata_or_pending_run_mismatch",true);
    }else if(f.type=="READY"){
        bool ok;{std::lock_guard<std::mutex> lock(mutex);ok=!busy&&!exporting&&clean&&logger.arm(f.payload,now_ms());}send_frame(ok?"READYACK":"ERROR",ok?"disk_preflight_confirmed":"handshake_failed",true);
    }else if(f.type=="PING"){
        char state[160];{std::lock_guard<std::mutex> lock(mutex);logger.ping(now_ms());std::snprintf(state,sizeof(state),"%d|%u|%u|%d|%d|%d|%d",static_cast<int>(recording->state()),static_cast<unsigned>(recording->completed()),static_cast<unsigned>(recording->size()),clean?1:0,busy?1:0,exporting?1:0,host_saved?1:0);}send_frame("STATUS",state);
    }else if(f.type=="RUN"){
        bool ok=f.payload=="14"&&start_run();send_frame(ok?"RUNNING":"ERROR",ok?"14":"run_not_armed",true);
    }else if(f.type=="EXPORT"){
        if(!queue_export())send_frame("ERROR","export_not_ready",true);
    }else if(f.type=="STOP"){
        stop();send_frame("STOPPED","stop_requested_RAM_retained");
    }else if(f.type=="FAIL"){
        {std::lock_guard<std::mutex> lock(mutex);drop_logger_locked();if(!previewing)std::snprintf(note,sizeof(note),"PC logger reported failure; host not saved, RAM retained.");}
    }else if(f.type=="SAVED"){
        bool ok;{std::lock_guard<std::mutex> lock(mutex);ok=terminal()&&logger.config().run==retained.run&&logger.saved(f.payload);if(ok){host_saved=true;transfer_complete=true;std::snprintf(note,sizeof(note),"Host confirmed durable CSV saving. No formal verification PASS. New run requires new configuration/run ID.");}}
        send_frame(ok?"SAVEDACK":"ERROR",ok?f.payload:"save_proof_mismatch");
    }else {std::lock_guard<std::mutex> lock(mutex);drop_logger_locked();}
#endif
}
void receiver(void*){
    setvbuf(stdin,nullptr,_IONBF,0);int flags=fcntl(fileno(stdin),F_GETFL,0);if(flags<0||fcntl(fileno(stdin),F_SETFL,flags|O_NONBLOCK)<0){ESP_LOGE("prototype","Nonblocking PC receiver unavailable; logger cannot arm");return;}
    std::string line;line.reserve(1100);
    for(;;){int c=std::fgetc(stdin);
        if(c==EOF){std::clearerr(stdin);vTaskDelay(pdMS_TO_TICKS(10));}
        else if(c=='\n'){
            pc::Frame f;if(pc::decode(line,f))handle(f);
#if !NMT_PROTOTYPE_DEMO
            else {std::lock_guard<std::mutex> lock(mutex);drop_logger_locked();}
#endif
            line.clear();
        }else if(c!='\r'){line+=static_cast<char>(c);if(line.size()>1100){line.clear();
#if !NMT_PROTOTYPE_DEMO
            std::lock_guard<std::mutex> lock(mutex);drop_logger_locked();
#endif
        }}
#if !NMT_PROTOTYPE_DEMO
        {std::lock_guard<std::mutex> lock(mutex);if(((acquiring&&!previewing)||exporting)&&!logger.ready(now_ms())){link_lost=cancel=true;transfer_abort=true;}}
#endif
    }
}
}
extern "C" void app_main(){
    if(board_controls::initialize_inactive()!=ESP_OK){ESP_LOGE("prototype","GPIO/VO4 failure; stopping");return;}
    auto* desc=esp_app_get_description();for(unsigned i=0;i<32;++i)std::snprintf(elf_sha+2*i,3,"%02x",desc->app_elf_sha256[i]);
    std::snprintf(identity,sizeof(identity),"%s; ESP-IDF %s; ELF %s",desc->project_name,desc->idf_ver,elf_sha);
    std::printf("NMT PC prototype %s; GPIO46/47 LOW; VO4 initialization ESP_OK; %s\n",NMT_PROTOTYPE_DEMO?"DEMO / NO STIMULATION":"REAL ACQUISITION / NO STIMULATION",identity);
#if NMT_EMG_TIMING
    ESP_LOGI("timing","OPTIONAL RAM diagnostics; chart %s; report only after complete acquisition cleanup",NMT_PREVIEW_CHART?"ON":"OFF");
#endif
    bsp_display_cfg_t cfg{};cfg.lv_adapter_cfg=ESP_LV_ADAPTER_DEFAULT_CONFIG();cfg.rotation=ESP_LV_ADAPTER_ROTATE_90;cfg.tear_avoid_mode=ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;cfg.touch_flags.swap_xy=1;cfg.touch_flags.mirror_x=1;
    if(!bsp_display_start_with_config(&cfg)){ESP_LOGE("prototype","Display/touch failed; stopping");return;}
#if !NMT_PROTOTYPE_DEMO
    storage=static_cast<verification::Sample*>(heap_caps_calloc(kCapacity,sizeof(verification::Sample),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!storage){ESP_LOGE("prototype","Raw recording RAM allocation failed");return;}
    recording=new verification::Test14(storage,kCapacity);
    i2c_master_bus_config_t b{};b.i2c_port=shield::kShieldI2cPort;b.sda_io_num=static_cast<gpio_num_t>(shield::kShieldI2cSdaGpio);b.scl_io_num=static_cast<gpio_num_t>(shield::kShieldI2cSclGpio);b.clk_source=I2C_CLK_SRC_DEFAULT;b.glitch_ignore_cnt=7;b.flags.enable_internal_pullup=1;
    i2c_master_bus_handle_t bus=nullptr;if(i2c_new_master_bus(&b,&bus)!=ESP_OK){ESP_LOGE("prototype","Shield bus failed");return;}
    adc=new shield::Ads122c04(bus,shield::kAdcAddress,100000);if(adc->init()!=ESP_OK){ESP_LOGE("prototype","ADC handle failed");return;}
    emg=new shield::ShieldEmg(*adc,bus,shield::kEmgMux,shield::kFrontEndGain);requests=xQueueCreate(2,sizeof(Request));
    // 16 KB: the CSV export overflowed 8 KB (stack protection fault in "test14"
    // at CSVBEGIN, 2026-12-03 hardware run; overflow about 0.4 KB).
    if(!requests||xTaskCreatePinnedToCore(worker,"test14",16384,nullptr,5,nullptr,0)!=pdPASS){ESP_LOGE("prototype","Worker creation failed");return;}
#endif
    verification::Actions actions{run,stop,select_test,{}};
#if !NMT_PROTOTYPE_DEMO
    actions.preview=start_preview;
#endif
    bsp_display_lock(static_cast<std::uint32_t>(-1));view.create(lv_screen_active(),actions);lv_timer_create(refresh,33,nullptr);refresh(nullptr);bsp_display_unlock();bsp_display_backlight_on();
    // Console UART through the driver: without it stdout writes busy-wait on the
    // 128-byte TX FIFO and stdin reads poll the RX FIFO. During a Test 14 export
    // that starved IDLE0 (task watchdog message inside a DATA frame, 2026-12-03
    // run 07) and the host-to-board FIFO could overflow. With the driver, writes
    // block on a buffer and yield; O_NONBLOCK reads still work.
    if(uart_driver_install(static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM),4096,8192,0,nullptr,0)!=ESP_OK){ESP_LOGE("prototype","Console UART driver failed; recording remains disabled");return;}
    uart_vfs_dev_use_driver(CONFIG_ESP_CONSOLE_UART_NUM);
    // Priority 6, above the test14 worker (5): during export the worker spins on
    // the UART TX FIFO, so at 4 the receiver starved, missed host PINGs and
    // aborted the transfer on lease expiry (2026-12-03, run 06). It sleeps
    // 10 ms whenever no byte is waiting.
    if(xTaskCreatePinnedToCore(receiver,"pc_link",8192,nullptr,6,nullptr,0)!=pdPASS)ESP_LOGE("prototype","PC receiver failed; recording remains disabled");
}
