// Actual LVGL and Tyler SimDevice, headless. No serial/BSP/acquisition backend.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "verification_view.hpp"
#include "sim_device/sim_device.hpp"
static bool visible(lv_obj_t* o){for(;o;o=lv_obj_get_parent(o))if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return false;return true;}
static lv_obj_t* button(lv_obj_t* o,const char* label){
    if(visible(o)&&lv_obj_check_type(o,&lv_label_class)&&std::strcmp(lv_label_get_text(o),label)==0)return lv_obj_get_parent(o);
    for(unsigned i=lv_obj_get_child_count(o);i>0;--i)if(auto* b=button(lv_obj_get_child(o,i-1),label))return b;return nullptr;
}
static void click(lv_obj_t* root,const char* text){auto* b=button(root,text);assert(b&&!lv_obj_has_state(b,LV_STATE_DISABLED));lv_obj_send_event(b,LV_EVENT_CLICKED,nullptr);}
static lv_obj_t* dropdown(lv_obj_t* o){if(lv_obj_check_type(o,&lv_dropdown_class))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);++i)if(auto* d=dropdown(lv_obj_get_child(o,i)))return d;return nullptr;}
static unsigned render_errors=0;
int main(int argc,char** argv){
    assert(argc==2);lv_init();lv_log_register_print_cb([](lv_log_level_t level,const char* message){if(level==LV_LOG_LEVEL_ERROR)++render_errors;std::fputs(message,stderr);});auto* display=lv_display_create(1280,720);lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);std::vector<unsigned char> buffer(1280*720*2);
    lv_display_set_buffers(display,buffer.data(),nullptr,static_cast<std::uint32_t>(buffer.size()),LV_DISPLAY_RENDER_MODE_DIRECT);lv_display_set_flush_cb(display,[](lv_display_t* d,const lv_area_t*,std::uint8_t*){lv_display_flush_ready(d);});
    auto* root=lv_screen_active();verification::VerificationView view;int runs=0,stops=0,previews=0,selected=14;view.create(root,{[&]{++runs;},[&]{++stops;},[&](int n){selected=n;},[&]{++previews;}});
    verification::ViewSnapshot s;s.can_preview=true;s.signal=verification::present_signal(false,false,false,1952,nullptr,0);std::snprintf(s.pc_status,sizeof(s.pc_status),"PC logger missing / recording disabled");view.show(s);
    auto render=[&](const char* name){lv_obj_update_layout(root);lv_refr_now(display);auto* f=std::fopen((std::string(argv[1])+"/"+name+".ppm").c_str(),"wb");assert(f);std::fprintf(f,"P6\n1280 720\n255\n");for(std::size_t i=0;i<buffer.size();i+=2){unsigned p=buffer[i]|(buffer[i+1]<<8);unsigned char rgb[]={static_cast<unsigned char>(((p>>11)&31)*255/31),static_cast<unsigned char>(((p>>5)&63)*255/63),static_cast<unsigned char>((p&31)*255/31)};std::fwrite(rgb,1,3,f);}std::fclose(f);};
    render("monitor-real-unavailable");assert(!lv_obj_has_state(button(root,"Start Preview"),LV_STATE_DISABLED));assert(previews==0&&runs==0);click(root,"Start Preview");assert(previews==1&&runs==0);
    float preview_samples[4]={-.1f,.2f,-.15f,.1f};s.previewing=s.busy=s.requested=true;s.signal=verification::present_signal(true,true,false,1952,preview_samples,4);std::snprintf(s.note,sizeof(s.note),"Actual EMG preview; no recording or accuracy claim.");view.show(s);
    assert(lv_obj_has_state(button(root,"Preview active"),LV_STATE_DISABLED));render("monitor-preview-live-fixture");click(root,"Verification");assert(lv_obj_has_state(button(root,"Run"),LV_STATE_DISABLED));assert(button(root,"PREVIEW ONLY / no Test 14 recording\n0 existing dataset samples retained"));click(root,"STOP");
    s.previewing=s.busy=s.requested=false;s.signal=verification::present_signal(false,false,false,1952,nullptr,0);view.show(s);
    click(root,"Verification");render("verification-no-logger");assert(lv_obj_has_state(button(root,"Run"),LV_STATE_DISABLED));auto* choice=dropdown(root);assert(choice);assert(lv_dropdown_get_option_count(choice)==21);
    lv_dropdown_open(choice);lv_obj_update_layout(root);lv_area_t popup,stop_box;lv_obj_get_coords(lv_dropdown_get_list(choice),&popup);lv_obj_get_coords(button(root,"STOP"),&stop_box);assert(popup.y2<stop_box.y1);lv_dropdown_close(choice);
    s.can_run=s.pc_ready=true;std::snprintf(s.pc_status,sizeof(s.pc_status),"PC ready is a host-test fixture here");view.show(s);click(root,"Run");assert(runs==1);
    s.link_check=s.pc_connected=true;view.show(s);assert(button(root,u8"PC connected — test not configured"));assert(lv_obj_has_state(button(root,"Run"),LV_STATE_DISABLED));render("link-check-connected");
    click(root,"Monitor");assert(lv_obj_has_state(button(root,"Start Preview"),LV_STATE_DISABLED));assert(button(root,u8"PC connected — test not configured\nUNAVAILABLE / STOPPED"));
    click(root,"Verification");s.pc_connected=false;view.show(s);assert(button(root,u8"PC disconnected — test not configured"));assert(lv_obj_has_state(button(root,"Run"),LV_STATE_DISABLED));s.link_check=false;view.show(s);
    lv_dropdown_set_selected(choice,0);lv_obj_send_event(choice,LV_EVENT_VALUE_CHANGED,nullptr);assert(selected==12);s.selected_test=12;view.show(s);assert(lv_obj_has_state(button(root,"Run"),LV_STATE_DISABLED));render("test12-unimplemented");
    s.selected_test=14;s.busy=true;s.state=verification::State::Recording;s.can_run=false;view.show(s);click(root,"STOP");assert(stops==2);assert(lv_obj_has_state(button(root,"Run"),LV_STATE_DISABLED));
    s.busy=false;s.exporting=true;s.state=verification::State::Failed;std::snprintf(s.note,sizeof(s.note),"Host-only failure-state fixture; no acquired samples.");view.show(s);click(root,"STOP");assert(stops==3);render("transfer-stop");
    click(root,"Monitor");assert(lv_obj_has_state(button(root,"Start Preview"),LV_STATE_DISABLED));
    s.exporting=false;s.clean=false;s.preview_fault=true;s.signal=verification::present_signal(false,false,true,1952,preview_samples,4);std::snprintf(s.note,sizeof(s.note),"Cleanup failed; retained ownership. STOP retries; restart/export blocked.");view.show(s);assert(lv_obj_has_state(button(root,"Start Preview"),LV_STATE_DISABLED));assert(s.signal.rate==0&&s.signal.samples==0);render("monitor-preview-cleanup-fault");
    sim::SimDevice demo;demo.start();for(unsigned ms=0;ms<=5800;ms+=10)demo.tick(ms);auto snap=demo.snapshot();assert(snap.monitor.has_measurement);std::int32_t uv[512];float mv[512];demo.trace(uv,512);for(unsigned i=0;i<512;++i)mv[i]=uv[i]/1000.0f;
    s={};s.demo=true;s.signal=verification::present_signal(true,true,false,512/3.0f,mv,512);s.monitor.tof_available=snap.monitor.has_measurement;s.monitor.ratio_available=snap.monitor.has_measurement&&snap.monitor.tof.ratio_valid;s.monitor.count=snap.monitor.tof.count;s.monitor.ratio=snap.monitor.tof.ratio;for(int i=0;i<4;++i)s.monitor.amps_mv[i]=snap.monitor.amps_mv[i];std::snprintf(s.note,sizeof(s.note),"Tyler alternating scenario");view.show(s);
    assert(button(root,"DEMO / NO STIMULATION"));click(root,"Verification");assert(lv_obj_has_state(button(root,"Scenario"),LV_STATE_DISABLED));click(root,"Monitor");click(root,"Scenario");render("monitor-tyler-demo");click(root,"STOP");assert(stops==4);
    s.link_check=s.pc_connected=true;view.show(s);assert(lv_obj_has_state(button(root,"Scenario"),LV_STATE_DISABLED));click(root,"Verification");assert(lv_obj_has_state(button(root,"Scenario"),LV_STATE_DISABLED));
    assert(render_errors==0);
    std::puts("View PASS: two tabs; all 21 tests; no-logger/unimplemented gates; STOP during acquisition/transfer; actual Tyler synthetic demo; no render errors.");lv_display_delete(display);lv_deinit();return 0;
}
