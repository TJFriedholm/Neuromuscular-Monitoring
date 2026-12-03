#pragma once
#include "widgets.hpp"
#include <cstddef>
#include <cstdint>

namespace ui::w {
// Presentation only. Real acquisition leaves TOF fields unavailable.
struct MonitorData {
    bool tof_available=false,ratio_available=false;
    int count=0;
    float ratio=0,amps_mv[4]{};
};
class MonitorPanel {
public:
    void create(lv_obj_t* parent);
    void show(const MonitorData& data);
    void trace(const std::int32_t* uv,std::size_t n,std::int32_t range,float seconds,const char* quality);
    void trace_disabled(const char* quality);
private:
    lv_obj_t *ratio_,*count_,*fills_[4]{},*values_[4]{},*chart_,*axis_,*quality_;
    lv_chart_series_t* series_;
};
}
