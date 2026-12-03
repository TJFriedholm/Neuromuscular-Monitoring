#include "verification_view.hpp"
#include "verification/pc_link.hpp"
#include "ui_presentation/widgets.hpp"
#include "verification/test14.hpp"
#include <cstdio>
#ifndef NMT_PREVIEW_CHART
#define NMT_PREVIEW_CHART 1
#endif
namespace verification {
namespace w=ui::w;
namespace {
lv_obj_t* text(lv_obj_t* p,int x,int y,int width,const char* value,const lv_font_t* font=&plex_sans_32){auto* l=w::label(p,font,w::color::kText,value);lv_obj_set_pos(l,x,y);lv_obj_set_width(l,width);return l;}
lv_obj_t* button(lv_obj_t* p,int x,int y,int width,const char* label,std::function<void()> click){auto* b=w::button(p,width);lv_obj_set_pos(b,x,y);lv_label_set_text(lv_label_create(b),label);w::on_click(b,std::move(click));return b;}
}
void VerificationView::navigate(unsigned tab){tab_=tab;for(unsigned i=0;i<2;++i){w::set_visible(pages_[i],i==tab);lv_obj_set_style_bg_color(nav_[i],i==tab?w::color::kCyanPale:w::color::kWhite,0);}w::set_text(lv_obj_get_child(run_,0),demo_?"Scenario":tab==0?(previewing_?"Preview active":"Start Preview"):"Run");w::set_enabled(run_,!link_check_&&(demo_?tab==0:tab==0?can_preview_:can_run_&&selected_==14));}
void VerificationView::selection(){selected_=12+static_cast<int>(lv_dropdown_get_selected(selector_));const auto& t=pc::test_info(selected_);w::set_text(readiness_,t.readiness);if(actions_.select_test)actions_.select_test(selected_);navigate(tab_);}
void VerificationView::create(lv_obj_t* root,Actions actions){
    actions_=std::move(actions);lv_obj_remove_style_all(root);lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(root,w::color::kScreen,0);lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
    auto* header=w::box(root);lv_obj_set_size(header,1280,88);lv_obj_set_style_bg_color(header,w::color::kBar,0);lv_obj_set_style_bg_opa(header,LV_OPA_COVER,0);
    text(header,32,18,500,"NMT prototype",&plex_sans_46_semibold);mode_=text(header,650,30,600,"REAL ACQUISITION / NO STIM");
    for(auto& p:pages_){p=w::box(root);lv_obj_set_pos(p,0,88);lv_obj_set_size(p,1280,484);}
    monitor_.create(pages_[0]);
    selector_=lv_dropdown_create(pages_[1]);lv_obj_set_pos(selector_,32,10);lv_obj_set_size(selector_,500,116);lv_obj_set_style_text_font(selector_,&plex_sans_32,0);
    std::string options;for(int n=12;n<=32;++n){if(n>12)options+='\n';auto& t=pc::test_info(n);options+=std::to_string(n)+" - "+t.name;}
    lv_dropdown_set_options(selector_,options.c_str());lv_dropdown_set_selected(selector_,2);lv_dropdown_set_symbol(selector_,LV_SYMBOL_DOWN);
    // Keep Plex for labels and the built-in symbol font for this indicator.
    lv_obj_set_style_text_font(selector_,LV_FONT_DEFAULT,LV_PART_INDICATOR);
    lv_obj_set_style_max_height(lv_dropdown_get_list(selector_),300,0);lv_obj_set_style_text_font(lv_dropdown_get_list(selector_),&plex_sans_32,0);
    lv_obj_add_event_cb(selector_,[](lv_event_t* e){static_cast<VerificationView*>(lv_event_get_user_data(e))->selection();},LV_EVENT_VALUE_CHANGED,this);
    readiness_=text(pages_[1],590,12,658,pc::test_info(14).readiness);
    logger_=text(pages_[1],32,172,1216,"PC logger missing; recording disabled");
    progress_=text(pages_[1],32,238,500,"0 / 5",&plex_sans_77_bold);
    recording_=text(pages_[1],590,252,658,"No device recording; host not saved");
    details_=text(pages_[1],32,358,1216,"Configure actual references on the PC. No formal verification PASS.");
    auto* footer=w::box(root);lv_obj_set_pos(footer,0,572);lv_obj_set_size(footer,1280,148);lv_obj_set_style_bg_color(footer,w::color::kBar,0);lv_obj_set_style_bg_opa(footer,LV_OPA_COVER,0);
    nav_[0]=button(footer,32,16,270,"Monitor",[this]{navigate(0);});nav_[1]=button(footer,360,16,290,"Verification",[this]{navigate(1);});
    run_=button(footer,708,16,220,"Run",[this]{if(!demo_&&tab_==0){if(actions_.preview)actions_.preview();}else if(actions_.run)actions_.run();});
    auto* run_label=lv_obj_get_child(run_,0);lv_obj_set_width(run_label,196);lv_label_set_long_mode(run_label,LV_LABEL_LONG_WRAP);lv_obj_set_style_text_align(run_label,LV_TEXT_ALIGN_CENTER,0);
    stop_=button(footer,986,16,260,"STOP",[this]{lv_dropdown_close(selector_);if(actions_.stop)actions_.stop();});
    lv_obj_set_style_bg_color(stop_,w::color::kRed,0);lv_obj_set_style_bg_color(stop_,w::color::kRedDark,LV_STATE_PRESSED);lv_obj_set_style_text_color(stop_,w::color::kWhite,0);navigate(0);
}
void VerificationView::show(const ViewSnapshot& s){
    demo_=s.demo;can_run_=s.can_run&&!s.busy&&!s.exporting&&s.clean&&!s.previewing;link_check_=s.link_check;can_preview_=s.can_preview&&!s.busy&&!s.exporting&&s.clean&&!s.previewing;previewing_=s.previewing;
    w::set_text(mode_,s.demo?"DEMO / NO STIMULATION":"REAL ACQUISITION / NO STIM");
#if !NMT_PREVIEW_CHART
    w::set_text(mode_,"NO STIM / TIMING / CHART OFF");
#endif
    lv_obj_set_style_text_color(mode_,s.demo?w::color::kAmber:w::color::kCyan,0);
    if(s.selected_test>=12&&s.selected_test<=32&&selected_!=s.selected_test){selected_=s.selected_test;lv_dropdown_set_selected(selector_,selected_-12);w::set_text(readiness_,pc::test_info(selected_).readiness);}
    if(s.busy||s.exporting){lv_dropdown_close(selector_);}
    w::set_enabled(selector_,!s.busy&&!s.exporting);navigate(tab_);w::set_enabled(stop_,true);
    monitor_.show(s.monitor);
    char quality[240];const char* q=s.signal.state==SignalState::Live?"LIVE":s.signal.state==SignalState::Invalid?"INVALID / gaps":s.signal.state==SignalState::Starting?"WAITING FOR FRESH DATA":s.signal.state==SignalState::StaleOrFault?"STALE / FAULT":"UNAVAILABLE / STOPPED";
    char rate[32];if(s.signal.rate>0)std::snprintf(rate,sizeof(rate),"%.1f",static_cast<double>(s.signal.rate));else std::snprintf(rate,sizeof(rate),"--");
    if(s.demo)std::snprintf(quality,sizeof(quality),"DEMO / %.80s | %s\nDesign review / no person; current and impedance not measured",s.note,q);
    else std::snprintf(quality,sizeof(quality),"%s | %s SPS | clip %lu / missed %lu / bus %lu\nTOF, current and impedance unavailable",q,rate,static_cast<unsigned long>(s.clipped),static_cast<unsigned long>(s.missed),static_cast<unsigned long>(s.bus_errors));
    if(!s.demo&&(s.previewing||s.preview_fault))std::snprintf(quality,sizeof(quality),"PREVIEW / %s | %s SPS | clip %lu / missed %lu / bus %lu\n%.100s",q,rate,static_cast<unsigned long>(s.clipped),static_cast<unsigned long>(s.missed),static_cast<unsigned long>(s.bus_errors),s.note);
    float seconds=s.signal.rate>0?(s.demo?3.0f:(s.signal.samples>1?static_cast<float>(s.signal.samples-1)/s.signal.rate:0)):0;
    const char* link_status=s.pc_connected?"PC connected — test not configured":"PC disconnected — test not configured";
    if(s.link_check)std::snprintf(quality,sizeof(quality),"%s\n%s",link_status,q);
#if NMT_PREVIEW_CHART
    monitor_.trace(s.signal.uv.data(),Signal::kPoints,s.signal.range_uv,seconds,quality);
#else
    (void)seconds;monitor_.trace_disabled(quality);
#endif
    w::set_text(logger_,s.link_check?link_status:s.demo?"DEMO: Verification disabled; no acquisition or recording.":s.pc_status);
    char progress[80];std::snprintf(progress,sizeof(progress),"%u / %u",s.completed,static_cast<unsigned>(verification::Test14::kWindows));w::set_text(progress_,progress);
    const char* state=s.state==State::Setup?"Not started":s.state==State::Recording?"DEVICE RECORDING / RAM":s.state==State::Complete?"DEVICE COMPLETE":s.state==State::Failed?"DEVICE FAILED":"DEVICE CANCELLED";
    char recording[200];if(s.previewing){std::snprintf(recording,sizeof(recording),"PREVIEW ONLY / no Test 14 recording\n%u existing dataset samples retained",s.samples);}
    else {std::snprintf(recording,sizeof(recording),"%s | %u raw samples\n%s",state,s.samples,s.host_saved?"HOST SAVED (acknowledged)":s.exporting?"PC transfer / host not saved":s.transfer_complete?"Transfer done / host save unconfirmed":"Host not saved");}w::set_text(recording_,recording);
    w::set_text(details_,s.demo?"Synthetic Tyler scenarios; design review only. No person. No recording or formal verification.":s.note);
}
}
