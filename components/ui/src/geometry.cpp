#include "ui/geometry.hpp"

#include "ui/app.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ui {
namespace {

constexpr int kMaxTargets = 128;

struct Target {
    lv_area_t area;
    char label[40];
    bool enabled;
};

bool shown(lv_obj_t* obj) {
    for (lv_obj_t* o = obj; o != nullptr; o = lv_obj_get_parent(o)) {
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    }
    return lv_obj_is_visible(obj);
}

// The first label text inside `obj`, for a human-readable name.
bool find_label(lv_obj_t* obj, char* out, std::size_t n) {
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char* t = lv_label_get_text(obj);
        if (t != nullptr && t[0] != '\0') {
            std::size_t j = 0;
            for (const char* p = t; *p != '\0' && j + 1 < n; ++p) {
                // Keep the CSV field simple: no commas, quotes or newlines.
                out[j++] = (*p == ',' || *p == '"' || *p == '\n') ? ' ' : *p;
            }
            out[j] = '\0';
            return true;
        }
    }
    const uint32_t count = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < count; ++i) {
        if (find_label(lv_obj_get_child(obj, static_cast<int32_t>(i)), out, n)) return true;
    }
    return false;
}

void collect(lv_obj_t* obj, Target* out, int& n) {
    if (n < kMaxTargets && lv_obj_has_flag(obj, kTouchTargetFlag) && shown(obj)) {
        Target& t = out[n++];
        lv_obj_get_click_area(obj, &t.area);
        if (!find_label(obj, t.label, sizeof t.label)) std::strcpy(t.label, "(icon)");
        t.enabled = !lv_obj_has_state(obj, LV_STATE_DISABLED);
    }
    const uint32_t count = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < count; ++i) {
        collect(lv_obj_get_child(obj, static_cast<int32_t>(i)), out, n);
    }
}

// Edge-to-edge distance in pixels; 0 when the areas touch or overlap.
float gap_px(const lv_area_t& a, const lv_area_t& b) {
    const int32_t dx = std::max<int32_t>({0, b.x1 - a.x2 - 1, a.x1 - b.x2 - 1});
    const int32_t dy = std::max<int32_t>({0, b.y1 - a.y2 - 1, a.y1 - b.y2 - 1});
    return std::hypot(static_cast<float>(dx), static_cast<float>(dy));
}

}  // namespace

TouchReport touch_report(lv_obj_t* screen, const char* screen_name, float px_per_mm,
                         std::FILE* out) {
    static Target targets[kMaxTargets];
    int n = 0;
    collect(screen, targets, n);

    TouchReport r;
    r.targets = n;
    for (int i = 0; i < n; ++i) {
        const Target& t = targets[i];
        const int32_t w = lv_area_get_width(&t.area);
        const int32_t h = lv_area_get_height(&t.area);
        const float w_mm = static_cast<float>(w) / px_per_mm;
        const float h_mm = static_cast<float>(h) / px_per_mm;
        const bool ok = w_mm >= kMinTargetMm && h_mm >= kMinTargetMm;
        if (!ok) ++r.size_failures;
        std::fprintf(out, "target,%s,%d,%s,%d,%d,%d,%d,%.2f,%.2f,%d,%d\n", screen_name, i, t.label,
                     static_cast<int>(t.area.x1), static_cast<int>(t.area.y1), static_cast<int>(w),
                     static_cast<int>(h), static_cast<double>(w_mm), static_cast<double>(h_mm),
                     t.enabled ? 1 : 0, ok ? 1 : 0);
    }
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            const float mm = gap_px(targets[i].area, targets[j].area) / px_per_mm;
            if (mm < kMinGapMm) {
                ++r.gap_failures;
                std::fprintf(out, "gap,%s,%d,%d,%.2f\n", screen_name, i, j, static_cast<double>(mm));
            }
        }
    }
    return r;
}

namespace {

void add(TouchReport& total, const TouchReport& r) {
    total.targets += r.targets;
    total.size_failures += r.size_failures;
    total.gap_failures += r.gap_failures;
}

TouchReport one(App& app, const Snapshot& s, const char* state, const char* page,
                lv_obj_t* screen, float px_per_mm, std::FILE* out) {
    app.show(s);
    lv_obj_update_layout(screen);
    char name[48];
    std::snprintf(name, sizeof name, "%s/%s", state, page);
    return touch_report(screen, name, px_per_mm, out);
}

}  // namespace

TouchReport report_all_pages(App& app, const Snapshot& s, const char* state, lv_obj_t* screen,
                             float px_per_mm, std::FILE* out) {
    TouchReport total;
    if (s.fault_cause != safety::FaultCause::None) {
        app.go(Page::Monitor);
        add(total, one(app, s, state, "fault", screen, px_per_mm, out));
        return total;
    }
    static const Page kPages[] = {Page::Monitor,     Page::Signal, Page::Menu,
                                  Page::Measurement, Page::Stimulation, Page::Electrodes,
                                  Page::Alarms,      Page::Device, Page::About,
                                  Page::Brightness,  Page::Choice};
    for (Page p : kPages) {
        app.go(p);
        add(total, one(app, s, state, title_of(p), screen, px_per_mm, out));
    }
    app.go(Page::Measurement);
    app.open_entry(Field::Theta);
    add(total, one(app, s, state, "keypad", screen, px_per_mm, out));
    app.go(Page::Monitor);
    app.show(s);
    return total;
}

}  // namespace ui
