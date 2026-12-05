// Super Mario 3D Land on one screen: the top screen's picture fills the window at the view's aspect, and nothing of
// the touch screen is ever shown (its menus are the game's own draws drawn again into the top screen: pica.c's overlay,
// which this decides on). The scene the game is in comes from the stage it loads (layered_fs.cpp, nl_scene_note): the
// title, a world map (CourseSelect), a cutscene (Demo) or a course.
//
// The runtime's interface is msr2ds's compositor's (nl.h): the view's layout and squeeze, the pad's menus layout, and
// the touch screen's hooks, which do nothing here.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include "nl.h"
#include "nl/presentation.h"

extern "C" int nl_overlay_visible(void);   // overlay_host.cpp

namespace P = NL::Presentation;

namespace {

// ---- the scene, from the stage the game loads ----
std::mutex scene_lock;
std::string scene_name;                    // "CourseSelectW1", "TitleStage"... (the stage file's name to "Stage")
std::atomic<int> scene_kind{NL_SCENE_BOOT};
std::atomic<int> scene_area{0};            // the stage file's number (Map1, Map2: the course's areas)

int KindOf(const std::string& name) {
    if (name.rfind("Title", 0) == 0) return NL_SCENE_TITLE;
    if (name.rfind("CourseSelect", 0) == 0) return NL_SCENE_MAP;
    if (name.rfind("Demo", 0) == 0) return NL_SCENE_DEMO;
    return NL_SCENE_COURSE;
}

// ---- the view ----
float view_aspect = 0.f;   // the view's aspect, easing to the wanted one; 0: not yet
double last_now = 0.0;

// The view's aspect for a window: with widescreen, the window's own between 16:10 and 32:9 (ultrawide and 16:10 as the
// settings allow, else 16:9), the world drawn for it (the squeeze, nl_world_scale, and the camera's wider field of
// view); without, the 3DS's 5:3. 4:3 mode: 4:3.
float ViewAspectWanted(float ww, float wh) {
    if (P::aspect_4_3.load(std::memory_order_relaxed)) return P::FourThreeAspect;
    if (!P::widescreen.load(std::memory_order_relaxed)) return P::NativeAspect;
    if (wh <= 0.f) return P::WideAspect;
    const float lo = P::fill_16_10.load(std::memory_order_relaxed) ? P::TallAspect : P::WideAspect;
    const float hi = P::ultrawide.load(std::memory_order_relaxed) ? P::UltraAspect : P::WideAspect;
    return std::clamp(ww / wh, lo, hi);
}

void Layout(float ww, float wh, float top[4]) {
    const float aspect = P::view_aspect.load(std::memory_order_relaxed);
    float w = ww, h = std::floor(ww / aspect);
    if (h > wh) { h = wh; w = std::floor(wh * aspect); }
    top[0] = std::floor((ww - w) / 2);
    top[1] = std::floor((wh - h) / 2);
    top[2] = w;
    top[3] = h;
}

}  // namespace

// ---- the scene (layered_fs.cpp, as the game reads a stage file whole) ----
extern "C" void nl_scene_note(const char* path) {
    static const char kStages[] = "StageData/";   // (layered_fs.cpp's paths have no leading slash)
    if (path && *path == '/') path++;
    if (!path || std::strncmp(path, kStages, sizeof kStages - 1)) return;
    std::string file = path + sizeof kStages - 1;
    const size_t stage = file.find("Stage");
    if (stage == std::string::npos) return;
    const std::string name = file.substr(0, stage);
    const char* digits = file.c_str() + stage;
    while (*digits && !(*digits >= '0' && *digits <= '9')) digits++;
    const int area = std::atoi(digits);
    const int kind = KindOf(name);
    std::lock_guard<std::mutex> guard(scene_lock);
    if (name != scene_name || area != scene_area.load()) {
        std::fprintf(stderr, "[state] scene: %s%s, area %d (%s)\n", name.c_str(), "Stage", area,
                     kind == NL_SCENE_TITLE ? "title" : kind == NL_SCENE_MAP ? "world map" : kind == NL_SCENE_DEMO ? "cutscene" : "course");
        scene_name = name;
    }
    scene_area.store(area, std::memory_order_relaxed);
    scene_kind.store(kind, std::memory_order_relaxed);
}

extern "C" int nl_scene(void) { return scene_kind.load(std::memory_order_relaxed); }

extern "C" int nl_scene_name(char* out, int size) {
    std::lock_guard<std::mutex> guard(scene_lock);
    if (size > 0) std::snprintf(out, static_cast<size_t>(size), "%s", scene_name.c_str());
    return static_cast<int>(scene_name.size());
}

// ---- the single screen (video.c) ----
extern "C" void nl_single_layout(float ww, float wh, float top[4], float panel[4]) {
    Layout(ww, wh, top);
    panel[0] = panel[1] = panel[2] = panel[3] = 0.f;   // the touch screen is never shown
}

extern "C" void nl_set_single(int on) { P::enabled.store(on != 0, std::memory_order_relaxed); }
extern "C" int nl_single(void) { return P::enabled.load(std::memory_order_relaxed); }
extern "C" int nl_panel_visible(void) { return 0; }
extern "C" int nl_panel_touch(float, float, float, float, int*, int*) { return 0; }
extern "C" int nl_world_in_play(void) {
    const int k = scene_kind.load(std::memory_order_relaxed);
    return k == NL_SCENE_COURSE || k == NL_SCENE_MAP;
}
extern "C" int nl_beams_held(void) { return 0; }
extern "C" int nl_menu_live(void) { return 0; }

extern "C" void nl_world_scale(float* sx, float* sy) {
    const float zoom = P::world_zoom.load(std::memory_order_relaxed);
    *sx = P::ViewScaleV() * zoom;   // clip x is the screen's vertical (the 3DS's top screen is turned)
    *sy = P::ViewScale() * zoom;
}

extern "C" void nl_ui_scale(float* sx, float* sy) {
    *sx = P::ViewScaleV();
    *sy = P::ViewScale();
}

// Each presented frame: the view's aspect eased to the one wanted (~0.3 s), the pad's layout for the scene. Nothing is
// drawn over the top screen here.
extern "C" void nl_compose(const uint8_t* bottom, double now_s, unsigned buttons, float ww, float wh, NlFrame* out) {
    (void)bottom; (void)buttons;
    const float want = ViewAspectWanted(ww, wh);
    const double dt = last_now > 0.0 ? std::clamp(now_s - last_now, 0.0, 0.1) : 0.0;
    last_now = now_s;
    if (view_aspect <= 0.f || dt <= 0.0) view_aspect = want;
    else if (view_aspect != want) {
        const float step = static_cast<float>(dt / 0.3) * std::fabs(want - view_aspect) + 0.002f;
        view_aspect = view_aspect < want ? std::min(want, view_aspect + step) : std::max(want, view_aspect - step);
    }
    P::view_aspect.store(view_aspect, std::memory_order_relaxed);
    P::world_zoom.store(nl_world_in_play() ? P::zoom.load(std::memory_order_relaxed) : 1.f, std::memory_order_relaxed);
    // the pad's layout: an Xbox or PlayStation pad chooses with its bottom face button where the game waits for a
    // choice (the title, the files, a world map, the menus the overlay shows), and plays with the game's layout in a
    // course (its bottom button B: jump, its right one A: jump too)
    const int menu = nl_overlay_menu_shown() || scene_kind.load(std::memory_order_relaxed) != NL_SCENE_COURSE;
    nl_buttons_state(menu, menu);
    float top[4];
    Layout(ww, wh, top);
    out->top[0] = top[0]; out->top[1] = top[1]; out->top[2] = top[2]; out->top[3] = top[3];
    out->panel[0] = out->panel[1] = out->panel[2] = out->panel[3] = 0.f;
    out->quads = nullptr;
    out->count = 0;
}

// ---- the touch screen's hooks: nothing of it is shown or touched here ----
extern "C" void nl_bottom_frame(void) {}
extern "C" int nl_skip_bottom_draw(int) { return 0; }
extern "C" void nl_trigger(int) {}
extern "C" void nl_trigger_hold(int, int) {}
extern "C" int nl_injected_touch(unsigned, int*, int*) { return 0; }
extern "C" int nl_footer_input(uint32_t*, uint32_t, int*, int*, int*, int*, int*) { return 0; }
extern "C" int nl_touch_active(void) { return 0; }
extern "C" void nl_touch_toggle(void) {}
extern "C" void nl_touch_step(int, int) {}
extern "C" void nl_touch_finger(int) {}
extern "C" void nl_touch_close(void) {}
extern "C" void nl_touch_frame(float, float, int) {}
extern "C" int nl_input_blocked(void) { return P::block_game_input.load(std::memory_order_relaxed); }
extern "C" int nl_station_map(void) { return 0; }

// ---- Samus Returns' interface pictures (video.c asks for its atlases): none here ----
extern "C" unsigned nl_gui_atlas(int, const uint8_t**, uint32_t*, uint32_t*) { return 0; }

// ---- the touch screen's menu drawn on the top screen (pica.c sets it each frame it draws one) ----
namespace { std::atomic<int> overlay_menu{0}; }
extern "C" void nl_overlay_menu_set(int on) { overlay_menu.store(on, std::memory_order_relaxed); }
extern "C" int nl_overlay_menu_shown(void) { return overlay_menu.load(std::memory_order_relaxed); }

// ---- the HUD's edges in a wider view (pica_sw.c pica_top_ui_scale): clip units from the middle, the view's own, or with
// "HUD within 16:9" its middle 16:9's ----
extern "C" void nl_ui_edges(float* ex, float* ey) {
    *ex = 1.f;
    *ey = 1.f;
    const float aspect = P::view_aspect.load(std::memory_order_relaxed);
    if (P::hud_within_16_9.load(std::memory_order_relaxed) && aspect > P::WideAspect) *ey = P::WideAspect / aspect;
}
