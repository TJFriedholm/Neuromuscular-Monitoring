// Tyler's monitor ratio/count/twitch cards and waveform, extracted without
// clinical presenters/controllers. Shared palette/fonts/card/bar geometry.
#include "ui_presentation/monitor.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace ui::w {
namespace {
lv_obj_t* text(lv_obj_t* p,int x,int y,int width,const char* s,const lv_font_t* font=&plex_sans_32){auto* l=label(p,font,color::kText,s);lv_obj_set_pos(l,x,y);lv_obj_set_width(l,width);return l;}
lv_obj_t* panel(lv_obj_t* p,int x,int width){auto* o=box(p);lv_obj_set_pos(o,x,10);lv_obj_set_size(o,width,230);card(o);return o;}
}
void MonitorPanel::create(lv_obj_t* p){
    auto* ratio=panel(p,32,380);text(ratio,20,12,340,"TOF ratio");ratio_=text(ratio,20,53,340,"--",&plex_mono_120_semibold);
    auto* count=panel(p,450,230);text(count,16,12,200,"TOF count");count_=text(count,16,68,200,"--",&plex_sans_77_bold);
    auto* twitch=panel(p,718,530);text(twitch,20,12,490,"T1 - T4 / input mV");
    for(int i=0;i<4;++i){
        auto* track=box(twitch);lv_obj_set_pos(track,25+i*125,58);lv_obj_set_size(track,90,90);lv_obj_set_style_bg_color(track,color::kTrack,0);lv_obj_set_style_bg_opa(track,LV_OPA_COVER,0);lv_obj_set_style_radius(track,6,0);
        fills_[i]=box(track);lv_obj_set_width(fills_[i],90);lv_obj_set_height(fills_[i],0);lv_obj_align(fills_[i],LV_ALIGN_BOTTOM_MID,0,0);lv_obj_set_style_bg_color(fills_[i],color::kCyan,0);lv_obj_set_style_bg_opa(fills_[i],LV_OPA_COVER,0);
        char name[8];std::snprintf(name,sizeof(name),"T%d",i+1);text(twitch,25+i*125,150,90,name);values_[i]=text(twitch,25+i*125,178,100,"--");
    }
    chart_=lv_chart_create(p);lv_obj_remove_style_all(chart_);lv_obj_set_pos(chart_,32,290);lv_obj_set_size(chart_,1216,95);lv_obj_remove_flag(chart_,LV_OBJ_FLAG_CLICKABLE);
    lv_chart_set_type(chart_,LV_CHART_TYPE_LINE);lv_chart_set_point_count(chart_,512);lv_chart_set_div_line_count(chart_,3,6);lv_obj_set_style_line_color(chart_,color::kLine,LV_PART_MAIN);lv_obj_set_style_line_width(chart_,2,LV_PART_ITEMS);lv_obj_set_style_size(chart_,0,0,LV_PART_INDICATOR);series_=lv_chart_add_series(chart_,color::kCyan,LV_CHART_AXIS_PRIMARY_Y);lv_chart_set_all_values(chart_,series_,LV_CHART_POINT_NONE);
    axis_=text(p,32,248,1216,"EMG voltage / uV versus time / s; unavailable");
    quality_=text(p,32,394,1216,"Acquisition stopped; TOF/current/impedance unavailable");
}
void MonitorPanel::show(const MonitorData& d){
    char s[32];bool count=d.tof_available&&d.count>=0&&d.count<=4;
    if(count)std::snprintf(s,sizeof(s),"%d",d.count);else std::snprintf(s,sizeof(s),"--");set_text(count_,s);
    if(count&&d.ratio_available&&std::isfinite(d.ratio)&&d.ratio>=0)std::snprintf(s,sizeof(s),"%.2f",static_cast<double>(d.ratio));else std::snprintf(s,sizeof(s),"--");set_text(ratio_,s);
    for(int i=0;i<4;++i){bool valid=count&&std::isfinite(d.amps_mv[i])&&d.amps_mv[i]>=0;
        float fill=valid?std::min(d.amps_mv[i]/2.2f,1.0f):0;lv_obj_set_height(fills_[i],static_cast<int>(fill*90));lv_obj_align(fills_[i],LV_ALIGN_BOTTOM_MID,0,0);
        if(valid)std::snprintf(s,sizeof(s),"%.2f",static_cast<double>(d.amps_mv[i]));else std::snprintf(s,sizeof(s),"--");set_text(values_[i],s);}
}
void MonitorPanel::trace(const std::int32_t* uv,std::size_t n,std::int32_t range,float seconds,const char* quality){
    lv_chart_set_axis_range(chart_,LV_CHART_AXIS_PRIMARY_Y,-range,range);n=std::min(n,std::size_t(512));
    for(unsigned i=0;i<512;++i){
        lv_chart_set_value_by_id(chart_,series_,i,uv&&i>=512-n?uv[i-(512-n)]:LV_CHART_POINT_NONE);
    }
    lv_chart_refresh(chart_);
    char s[200];if(seconds>0)std::snprintf(s,sizeof(s),"EMG +/- %ld uV | time -%.3f to 0 s (rate-based)",static_cast<long>(range),static_cast<double>(seconds));
    else {std::snprintf(s,sizeof(s),"EMG voltage / uV versus time / s: unavailable");}
    set_text(axis_,s);set_text(quality_,quality);
}
void MonitorPanel::trace_disabled(const char* quality){
    // Chart stays initialized and empty; no point setters or refresh request.
    set_text(axis_,"DIAGNOSTIC: waveform updates OFF / see acquisition status");
    set_text(quality_,quality);
}
}
