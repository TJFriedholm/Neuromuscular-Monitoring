// Touch-target geometry export for Verification Plan Rev 3, Test 32.
//
// Every object given a touch handler through w::on_event / w::on_click is
// marked with kTouchTargetFlag. touch_report() walks the active screen, lists
// each visible marked object's click area in pixels and millimetres, and
// checks the §5.2.3 rules: width and height at least 10 mm, and at least 5 mm
// edge to edge from every other visible touch target on the same screen.
//
// Pure LVGL, no ESP-IDF: the simulator and the device firmware share it.
// Call from the LVGL thread, after lv_obj_update_layout().

#ifndef NMT_UI_GEOMETRY_HPP
#define NMT_UI_GEOMETRY_HPP

#include <cstdio>

#include "lvgl.h"

namespace ui {

inline constexpr lv_obj_flag_t kTouchTargetFlag = LV_OBJ_FLAG_USER_1;

inline constexpr float kMinTargetMm = 10.0f;
inline constexpr float kMinGapMm = 5.0f;

struct TouchReport {
    int targets = 0;
    int size_failures = 0;
    int gap_failures = 0;
};

// Writes one CSV row per visible touch target on `screen` and one per
// too-close pair, all tagged with `screen_name`. Rows:
//   target,<screen>,<id>,<label>,<x1>,<y1>,<w_px>,<h_px>,<w_mm>,<h_mm>,<enabled>,<size_ok>
//   gap,<screen>,<id_a>,<id_b>,<gap_mm>
// `px_per_mm` converts the panel's pixels to millimetres.
TouchReport touch_report(lv_obj_t* screen, const char* screen_name, float px_per_mm,
                         std::FILE* out);

class App;
struct Snapshot;

// Opens every page of `app` in turn (and the keypad), shows `s`, and reports
// each one as "<state>/<page>". Leaves the app on the Monitor page. With a
// latched fault in `s`, every page shows the fault screen, so only one
// "<state>/fault" report is written.
TouchReport report_all_pages(App& app, const Snapshot& s, const char* state, lv_obj_t* screen,
                             float px_per_mm, std::FILE* out);

}  // namespace ui

#endif  // NMT_UI_GEOMETRY_HPP
