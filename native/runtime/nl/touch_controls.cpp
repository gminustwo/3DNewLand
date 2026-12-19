// Touch controls for phones and tablets (3DNewLand issue 1; Android, or any build with PWR_NL_TOUCH_CONTROLS=1): the 3DS's
// buttons and circle pad drawn over the picture and held by fingers, as the 3DS has them: A on the right, B below, X
// above, Y on the left (the New 3DS's colors), L and R above the stick and the buttons, SELECT (the stocked item) and
// START (pause) at the bottom, the camera's turns beside R. The stick is where its finger lands in the lower left.
// (SELECT and START sit outside the course HUD's star coins, at the bottom's middle.)
// - Fingers (SDL_FINGER*): each one that lands on a control holds it until it leaves the screen; a finger on A, B, X or
//   Y slides to the next one it moves onto. What they hold goes to input.c (input_touchpad) every frame as the 3DS's own
//   buttons: no bindings, no menu layout in between.
// - SDL also makes mouse events of the first finger (the taps on the game's touch-screen menus, the settings): those
//   that land on a control are dropped, so a button is not also a tap on the game.
// - Shown while the game runs, over its menus too: this single-screen port's touch-screen menus (the pause menu, the
//   file select) are chosen with the buttons, as with a controller (a tap there does not reach the game). Not over the
//   settings or the launcher. Hidden once a controller or keyboard is used, back at the next touch. CONTROLS tab: Touch
//   controls (on by default; Android only).
// - CONTROLS tab: Touch buttons (#39, from the discussions): dark with the letters in the game's colors, or white with
//   black letters.
// - PWR_TEST_TOUCHES=<s>:<finger>:<x>,<y>|up,...: fingers put down, moved (the same finger again) and lifted at those
//   times (from the quick load with PWR_TEST_FROM_LOAD), x and y fractions of the window (a test on any computer).
#include <SDL.h>
#include <imgui.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include "nl.h"
extern "C" {
#include "input.h"
}
#include "nl/presentation.h"

extern "C" double nl_test_clock(double t0);
extern "C" int nl_overlay_visible(void);
extern "C" int nl_overlay_launcher_mode(void);

namespace {
enum Shape { Round, Pill, ArrowLeft, ArrowRight };
struct Button {
    int control;        // C_*
    const char* label;
    Shape shape;
    float x, y, hw, hh; // middle and half sizes (drawable pixels)
    ImU32 ink;
};
constexpr int A = 0, B = 1, X = 2, Y = 3, L = 4, R = 5, Select = 6, Start = 7, CamLeft = 8, CamRight = 9, Count = 10;
constexpr int Stick = 100, None = -1;

struct State {
    std::mutex lock;
    float w = 0, h = 0, u = 0;           // the drawable's size, the layout's unit
    std::array<Button, Count> buttons{};
    struct Finger { SDL_FingerID id; int owner; } fingers[10]{};
    int nfingers = 0;
    float stick_x = 0, stick_y = 0;      // its base (while a finger holds it), the knob's offset as a fraction (-1..1)
    float knob_x = 0, knob_y = 0;
    bool stick_held = false;
    bool touch_mouse_eaten = false;      // SDL's mouse made of a finger that landed on a control: dropped until it lifts
    bool by_pad = false;                 // a controller or keyboard was used after the last touch
} st;

bool Enabled() {
#ifdef __ANDROID__
    const bool here = true;
#else
    static const bool here = std::getenv("PWR_NL_TOUCH_CONTROLS") != nullptr;
#endif
    return here && NL::Presentation::touch_controls.load(std::memory_order_relaxed);
}

// The layout for a drawable of w x h (under the lock): in units of a thirteenth and a half of its shorter side
void Layout(float w, float h) {
    if (w == st.w && h == st.h) return;
    st.w = w; st.h = h;
    const float u = std::min(w, h) / 13.5f;
    st.u = u;
    // (the face buttons and the stick a little up from the corners: the course HUD's lives and name are there)
    const float cx = w - 3.5f * u, cy = h - 3.9f * u, d = 1.7f * u, r = .85f * u, row = h - 7.6f * u;
    st.buttons[A] = {C_A, "A", Round, cx + d, cy, r, r, IM_COL32(236, 64, 52, 255)};
    st.buttons[B] = {C_B, "B", Round, cx, cy + d, r, r, IM_COL32(246, 200, 40, 255)};
    st.buttons[X] = {C_X, "X", Round, cx, cy - d, r, r, IM_COL32(70, 130, 240, 255)};
    st.buttons[Y] = {C_Y, "Y", Round, cx - d, cy, r, r, IM_COL32(64, 190, 90, 255)};
    st.buttons[L] = {C_L, "L", Pill, 2.2f * u, row, 1.4f * u, .55f * u, IM_COL32(255, 247, 230, 255)};
    st.buttons[R] = {C_R, "R", Pill, w - 2.2f * u, row, 1.4f * u, .55f * u, IM_COL32(255, 247, 230, 255)};
    st.buttons[Select] = {C_SELECT, "SELECT", Pill, w * .5f - 3.7f * u, h - .9f * u, 1.1f * u, .4f * u, IM_COL32(255, 247, 230, 255)};
    st.buttons[Start] = {C_START, "START", Pill, w * .5f + 3.7f * u, h - .9f * u, 1.1f * u, .4f * u, IM_COL32(255, 247, 230, 255)};
    st.buttons[CamLeft] = {C_LEFT, "", ArrowLeft, w - 6.9f * u, row, .55f * u, .55f * u, IM_COL32(255, 247, 230, 255)};
    st.buttons[CamRight] = {C_RIGHT, "", ArrowRight, w - 5.5f * u, row, .55f * u, .55f * u, IM_COL32(255, 247, 230, 255)};
}
float StickRadius() { return 2.f * st.u; }
void StickRest(float* x, float* y) { *x = 3.4f * st.u; *y = st.h - 4.f * st.u; }
bool InStickZone(float x, float y) { return x < st.w * .42f && y > st.h * .3f; }

// the control under (x, y): a button (a little larger than drawn), the stick's zone, or None
int Hit(float x, float y) {
    for (int b = 0; b < Count; b++) {
        const Button& k = st.buttons[b];
        const float dx = std::fabs(x - k.x), dy = std::fabs(y - k.y);
        if (k.shape == Pill) {
            if (dx <= k.hw * 1.15f && dy <= k.hh * 1.5f) return b;
        } else if (dx * dx + dy * dy <= (k.hw * 1.2f) * (k.hw * 1.2f)) {
            return b;
        }
    }
    return InStickZone(x, y) ? Stick : None;
}
// a face button a sliding finger moved onto
int FaceHit(float x, float y) {
    for (int b : {A, B, X, Y}) {
        const Button& k = st.buttons[b];
        if ((x - k.x) * (x - k.x) + (y - k.y) * (y - k.y) <= k.hw * k.hw) return b;
    }
    return None;
}
void StickMove(float x, float y) {
    const float rad = StickRadius();
    float dx = (x - st.stick_x) / rad, dy = (y - st.stick_y) / rad;
    const float len = std::hypot(dx, dy);
    if (len > 1.f) {   // the base follows a finger that goes past its rim
        st.stick_x += (dx / len) * (len - 1.f) * rad;
        st.stick_y += (dy / len) * (len - 1.f) * rad;
        dx /= len; dy /= len;
    }
    st.knob_x = dx; st.knob_y = dy;
}
SDL_FingerID& FingerId(int i) { return st.fingers[i].id; }
int FindFinger(SDL_FingerID id) {
    for (int i = 0; i < st.nfingers; i++) if (FingerId(i) == id) return i;
    return -1;
}
void Release(int i) {
    if (st.fingers[i].owner == Stick) { st.stick_held = false; st.knob_x = st.knob_y = 0; }
    st.fingers[i] = st.fingers[--st.nfingers];
}
void ReleaseAll() {
    st.nfingers = 0;
    st.stick_held = false;
    st.knob_x = st.knob_y = 0;
}
bool Active() { return Enabled() && !st.by_pad && !nl_overlay_visible() && !nl_overlay_launcher_mode() && st.w > 0; }
}  // namespace

// Each SDL event (video.c, before the settings see it; msx, msy: window to drawable): 1 when the touch controls took it
extern "C" int nl_touchpad_event(const SDL_Event* e, float msx, float msy) {
    std::scoped_lock g{st.lock};
    if (!Enabled()) return 0;
    switch (e->type) {   // a controller or a keyboard in use: the controls go away until the next touch
    case SDL_CONTROLLERBUTTONDOWN: st.by_pad = true; ReleaseAll(); return 0;
    case SDL_KEYDOWN:
        if (e->key.keysym.sym != SDLK_AC_BACK && e->key.keysym.sym != SDLK_F1 && e->key.keysym.sym != SDLK_ESCAPE) { st.by_pad = true; ReleaseAll(); }
        return 0;
    case SDL_FINGERDOWN: st.by_pad = false; break;
    default: break;
    }
    if (!Active()) {
        if (st.nfingers) ReleaseAll();
        st.touch_mouse_eaten = false;
        return 0;
    }
    switch (e->type) {
    case SDL_FINGERDOWN: {
        const float x = e->tfinger.x * st.w, y = e->tfinger.y * st.h;
        const int owner = Hit(x, y);
        if (owner == None || st.nfingers >= 10 || FindFinger(e->tfinger.fingerId) >= 0) return 0;
        if (owner == Stick) {
            if (st.stick_held) return 1;   // (one finger has the stick)
            st.stick_held = true;
            // the base where the finger lands, kept on the screen
            const float rad = StickRadius();
            st.stick_x = std::clamp(x, rad, st.w - rad);
            st.stick_y = std::clamp(y, rad, st.h - rad);
            StickMove(x, y);
        }
        st.fingers[st.nfingers++] = {e->tfinger.fingerId, owner};
        return 1;
    }
    case SDL_FINGERMOTION: {
        const int i = FindFinger(e->tfinger.fingerId);
        if (i < 0) return 0;
        const float x = e->tfinger.x * st.w, y = e->tfinger.y * st.h;
        int& owner = st.fingers[i].owner;
        if (owner == Stick) StickMove(x, y);
        else if (owner == A || owner == B || owner == X || owner == Y) {
            const int now = FaceHit(x, y);
            if (now != None) owner = now;
        }
        return 1;
    }
    case SDL_FINGERUP: {
        const int i = FindFinger(e->tfinger.fingerId);
        if (i < 0) return 0;
        Release(i);
        return 1;
    }
    case SDL_MOUSEBUTTONDOWN:
        if (e->button.which != SDL_TOUCH_MOUSEID) return 0;
        if (Hit(e->button.x * msx, e->button.y * msy) == None) return 0;
        st.touch_mouse_eaten = true;
        if (std::getenv("PWR_TEST_TOUCHES")) std::fprintf(stderr, "[input] touch controls: SDL's mouse made of the finger dropped (on a control)\n");
        return 1;
    case SDL_MOUSEMOTION:
        return e->motion.which == SDL_TOUCH_MOUSEID && st.touch_mouse_eaten;
    case SDL_MOUSEBUTTONUP:
        if (e->button.which != SDL_TOUCH_MOUSEID || !st.touch_mouse_eaten) return 0;
        st.touch_mouse_eaten = false;
        return 1;
    default:
        return 0;
    }
}

// Each frame (video.c, the main thread): the drawable's size, then what the fingers hold to input.c. The test script's
// fingers go into SDL's queue here (they are read with the next frame's events).
extern "C" void nl_touchpad_frame(float w, float h) {
    {   // PWR_TEST_TOUCHES
        static const char* script = std::getenv("PWR_TEST_TOUCHES");
        static const char* next = script;
        static SDL_FingerID down_ids[16];
        static int ndown;
        static const double t0 = static_cast<double>(SDL_GetPerformanceCounter()) / static_cast<double>(SDL_GetPerformanceFrequency());
        const double t = script ? nl_test_clock(t0) : -1;
        while (next && *next && t >= 0) {
            char* end;
            const double at = std::strtod(next, &end);
            if (end == next || *end != ':' || at > t) break;
            const long id = std::strtol(end + 1, &end, 10);
            if (*end != ':') { next = nullptr; break; }
            SDL_Event ev{};
            ev.tfinger.touchId = 1;
            ev.tfinger.fingerId = id;
            ev.tfinger.pressure = 1.f;
            const char* p = end + 1;
            bool held = false;
            for (int k = 0; k < ndown; k++) held |= down_ids[k] == id;
            if (!std::strncmp(p, "up", 2)) {
                ev.type = SDL_FINGERUP;
                for (int k = 0; k < ndown; k++) if (down_ids[k] == id) down_ids[k] = down_ids[--ndown];
                p += 2;
            } else {
                ev.type = held ? SDL_FINGERMOTION : SDL_FINGERDOWN;
                ev.tfinger.x = std::strtof(p, &end);
                ev.tfinger.y = *end == ',' ? std::strtof(end + 1, &end) : 0.f;
                p = end;
                if (!held && ndown < 16) down_ids[ndown++] = id;
            }
            std::fprintf(stderr, "[input] test touch: finger %ld %s at %.2f s\n", id,
                         ev.type == SDL_FINGERUP ? "up" : ev.type == SDL_FINGERDOWN ? "down" : "moved", t);
            if (id == 1) {   // finger 1 also as SDL makes a mouse of the first finger: its mouse events first (window = drawable)
                static float mx, my;
                SDL_Event m{};
                if (ev.type != SDL_FINGERUP) {
                    mx = ev.tfinger.x * st.w; my = ev.tfinger.y * st.h;
                    m.type = SDL_MOUSEMOTION; m.motion.which = SDL_TOUCH_MOUSEID;
                    m.motion.x = static_cast<int>(mx); m.motion.y = static_cast<int>(my);
                    m.motion.state = ev.type == SDL_FINGERMOTION ? SDL_BUTTON_LMASK : 0;
                    SDL_PushEvent(&m);
                }
                if (ev.type != SDL_FINGERMOTION) {
                    m = SDL_Event{};
                    m.type = ev.type == SDL_FINGERDOWN ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                    m.button.which = SDL_TOUCH_MOUSEID; m.button.button = SDL_BUTTON_LEFT;
                    m.button.state = ev.type == SDL_FINGERDOWN ? SDL_PRESSED : SDL_RELEASED; m.button.clicks = 1;
                    m.button.x = static_cast<int>(mx); m.button.y = static_cast<int>(my);
                    SDL_PushEvent(&m);
                }
            }
            SDL_PushEvent(&ev);
            next = *p == ',' ? p + 1 : nullptr;
        }
    }
    std::scoped_lock g{st.lock};
    Layout(w, h);
    unsigned held = 0;
    if (Active()) {
        for (int i = 0; i < st.nfingers; i++) {
            const int o = st.fingers[i].owner;
            if (o >= 0 && o < Count) held |= 1u << st.buttons[o].control;
        }
    } else if (st.nfingers) {
        ReleaseAll();
    }
    // the stick: a small dead zone, then the circle pad from its edge to its rim (y up)
    int sx = 0, sy = 0;
    const bool stick = Active() && st.stick_held;
    if (stick) {
        const float len = std::hypot(st.knob_x, st.knob_y), dead = .08f;
        if (len > dead) {
            const float k = (len - dead) / (1.f - dead) / len;
            sx = static_cast<int>(std::lround(st.knob_x * k * 32767.f));
            sy = static_cast<int>(std::lround(-st.knob_y * k * 32767.f));
        }
    }
    static unsigned told_held = ~0u;
    static int told_stick = -1;
    if (held != told_held || (stick ? 1 : 0) != told_stick) {
        static const bool log = std::getenv("PWR_INPUT_TRACE") != nullptr || std::getenv("PWR_TEST_TOUCHES") != nullptr;
        if (log) std::fprintf(stderr, "[input] touch controls: buttons %03x, stick %s (%d, %d)\n", held, stick ? "held" : "free", sx, sy);
        told_held = held; told_stick = stick;
    }
    input_touchpad(held, sx, sy, stick);
}

// Drawn by the settings overlay each frame it is closed (src/nl/overlay.cpp): the controls in the game's colors, a held
// one lit
extern "C" void nl_touchpad_draw(float w, float h) {
    std::scoped_lock g{st.lock};
    Layout(w, h);
    if (!Active()) return;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    unsigned held = 0;
    for (int i = 0; i < st.nfingers; i++) if (st.fingers[i].owner >= 0 && st.fingers[i].owner < Count) held |= 1u << st.fingers[i].owner;
    const float u = st.u, line = std::max(1.5f, u * .06f);
    const bool white = NL::Presentation::touch_white.load(std::memory_order_relaxed);
    const ImU32 rim = white ? IM_COL32(20, 20, 20, 120) : IM_COL32(255, 247, 230, 150), rim_lit = IM_COL32(255, 156, 40, 235);
    const ImU32 fill = white ? IM_COL32(255, 255, 255, 150) : IM_COL32(30, 17, 10, 95);
    const ImU32 fill_lit = white ? IM_COL32(255, 255, 255, 230) : IM_COL32(60, 34, 16, 185);
    const ImU32 black = IM_COL32(16, 16, 16, 235);
    ImFont* font = ImGui::GetFont();
    for (int b = 0; b < Count; b++) {
        const Button& k = st.buttons[b];
        const bool lit = held & (1u << b);
        const ImVec2 c{k.x, k.y};
        if (k.shape == Pill) {
            draw->AddRectFilled({k.x - k.hw, k.y - k.hh}, {k.x + k.hw, k.y + k.hh}, lit ? fill_lit : fill, k.hh);
            draw->AddRect({k.x - k.hw, k.y - k.hh}, {k.x + k.hw, k.y + k.hh}, lit ? rim_lit : rim, k.hh, 0, line);
        } else {
            draw->AddCircleFilled(c, k.hw, lit ? fill_lit : fill, 40);
            draw->AddCircle(c, k.hw, lit ? rim_lit : rim, 40, line);
        }
        if (k.shape == ArrowLeft || k.shape == ArrowRight) {
            const float s = k.hw * .45f, dir = k.shape == ArrowLeft ? -1.f : 1.f;
            draw->AddTriangleFilled({k.x + dir * s, k.y}, {k.x - dir * s * .7f, k.y - s}, {k.x - dir * s * .7f, k.y + s},
                                    lit ? rim_lit : white ? black : IM_COL32(255, 247, 230, 200));
            continue;
        }
        const float size = k.shape == Pill && std::strlen(k.label) > 1 ? k.hh * 1.05f : k.hh * 1.15f;
        const ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, 0.f, k.label);
        ImU32 ink = k.ink;
        if (white) ink = black;
        else if (!lit) ink = (ink & 0x00FFFFFFu) | (215u << 24);
        draw->AddText(font, size, {k.x - t.x * .5f, k.y - t.y * .5f}, ink, k.label);
    }
    {   // the stick: its base where its finger landed (else at rest), the knob over it
        float bx, by;
        if (st.stick_held) { bx = st.stick_x; by = st.stick_y; } else StickRest(&bx, &by);
        const float rad = StickRadius();
        draw->AddCircleFilled({bx, by}, rad, white ? IM_COL32(255, 255, 255, st.stick_held ? 120 : 80) : IM_COL32(30, 17, 10, st.stick_held ? 110 : 70), 48);
        draw->AddCircle({bx, by}, rad, st.stick_held ? rim_lit : rim, 48, line);
        const ImVec2 knob{bx + st.knob_x * rad, by + st.knob_y * rad};
        draw->AddCircleFilled(knob, .9f * u, white ? IM_COL32(255, 255, 255, st.stick_held ? 240 : 190) : st.stick_held ? IM_COL32(255, 247, 230, 170) : IM_COL32(255, 247, 230, 110), 40);
        draw->AddCircle(knob, .9f * u, IM_COL32(30, 17, 10, 160), 40, line);
    }
}
