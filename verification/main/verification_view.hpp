#pragma once
#include <functional>
#include "lvgl.h"
#include "verification/test14.hpp"
#include "verification/presentation.hpp"
#include "ui_presentation/monitor.hpp"
namespace verification {
struct ViewSnapshot {
    State state=State::Setup;
    bool busy=false,clean=true,exporting=false,requested=false,stopping=false;
    bool demo=false,pc_ready=false,host_saved=false,transfer_complete=false,can_run=false;
    bool link_check=false,pc_connected=false;
    bool previewing=false,preview_fault=false,can_preview=false;
    int selected_test=14;
    unsigned completed=0,samples=0;
    float last_pp=0;
    std::uint32_t fresh=0,missed=0,clipped=0,bus_errors=0;
    char note[180]{},pc_status[128]{};
    Signal signal;
    ui::w::MonitorData monitor;
};
struct Actions { std::function<void()> run,stop; std::function<void(int)> select_test; std::function<void()> preview; };
class VerificationView {
public:
    void create(lv_obj_t* screen,Actions actions);
    void show(const ViewSnapshot& snapshot);
private:
    void navigate(unsigned tab);
    void selection();
    Actions actions_;
    unsigned tab_=0;
    bool demo_=false,can_run_=false,link_check_=false,can_preview_=false,previewing_=false;
    int selected_=14;
    ui::w::MonitorPanel monitor_;
    lv_obj_t *pages_[2]{},*nav_[2]{},*run_,*stop_,*mode_,*selector_,*readiness_,*logger_,*progress_,*recording_,*details_;
};
}
