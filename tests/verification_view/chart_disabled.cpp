// Headless real presentation: chart stays empty, status and controls still work.
#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>
#include "verification_view.hpp"
lv_obj_t* find(lv_obj_t* o,const lv_obj_class_t* type,const char* text=nullptr){
    if(lv_obj_check_type(o,type)&&(!text||std::strstr(lv_label_get_text(o),text)))return o;
    for(unsigned i=0;i<lv_obj_get_child_count(o);++i)if(auto* found=find(lv_obj_get_child(o,i),type,text))return found;
    return nullptr;
}
int main(){
    lv_init();auto* display=lv_display_create(1280,720);std::vector<unsigned char> pixels(1280*720*2);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display,pixels.data(),nullptr,pixels.size(),LV_DISPLAY_RENDER_MODE_DIRECT);
    unsigned flushes=0;lv_display_set_user_data(display,&flushes);
    lv_display_set_flush_cb(display,[](lv_display_t* d,const lv_area_t*,std::uint8_t*){++*static_cast<unsigned*>(lv_display_get_user_data(d));lv_display_flush_ready(d);});
    auto* root=lv_screen_active();verification::VerificationView view;int starts=0,stops=0;
    view.create(root,{{},[&]{++stops;},{},[&]{++starts;}});
    verification::ViewSnapshot s;s.can_preview=true;view.show(s);
    auto* start=lv_obj_get_parent(find(root,&lv_label_class,"Start Preview"));
    lv_obj_send_event(start,LV_EVENT_CLICKED,nullptr);assert(starts==1);
    float samples[]={-.1f,.2f,-.15f,.1f};s.previewing=s.busy=s.requested=true;
    s.signal=verification::present_signal(true,true,false,1952,samples,4);s.missed=163;
    for(int i=0;i<5;++i){view.show(s);lv_refr_now(display);}
    auto* chart=find(root,&lv_chart_class);assert(chart);
    auto* series=lv_chart_get_series_next(chart,nullptr);auto* values=lv_chart_get_y_array(chart,series);
    for(unsigned i=0;i<512;++i)assert(values[i]==LV_CHART_POINT_NONE);
    assert(flushes>0);assert(find(root,&lv_label_class,"1952.0 SPS"));
    assert(find(root,&lv_label_class,"CHART OFF"));assert(find(root,&lv_label_class,"waveform updates OFF"));
    auto* stop=lv_obj_get_parent(find(root,&lv_label_class,"STOP"));lv_obj_send_event(stop,LV_EVENT_CLICKED,nullptr);assert(stops==1);
    s.previewing=s.busy=s.requested=false;s.link_check=true;view.show(s);
    start=lv_obj_get_parent(find(root,&lv_label_class,"Start Preview"));assert(lv_obj_has_state(start,LV_STATE_DISABLED));
    lv_display_delete(display);lv_deinit();std::puts("PASS: chart unchanged; GUI flush/status/STOP active; check-only gate preserved.");
}
