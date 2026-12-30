// Copyright 2026 3DNewLand
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <imgui.h>
#include <imgui_internal.h>
#include "nl/menu_look.h"
#include "nl/menu_rows.h"

namespace NL::Rows {
namespace {
using namespace Look;

/// What a row says on the card
struct Said {
    std::string name, text;
};
Said said_focus, said_hover, said_first, said_shown;

// The page: its fills, the choice and its words in layers of their own, so that the choice slides between them
enum Layer { LayerFills, LayerChoice, LayerWords };
ImDrawListSplitter layers;
std::string page;
float page_time = 1.f;        // since it opened: it slides in
float rows_width = 0.f;
bool take_first = false;      // the first row takes the cursor
bool any_row = false;
int indent = 0;
int disabled_depth = 0, disabled_from = 0;

// The choice, eased from row to row; in the rows' own coordinates, so that scrolling takes it along
bool has_target = false, shown = false;
float target_y = 0.f, target_h = 0.f, target_x = 0.f, target_split = 0.f;
float choice_y = 0.f, choice_h = 0.f, choice_x = 0.f, choice_split = 0.f, choice_alpha = 0.f;
ImGuiID popped = 0;           // a value just changed: its plate pops a little
float popped_time = 1.f;

bool holding = false, held_long = false;
enum class Grip { None, Drag, Repeat };   // the mouse (a finger) on a number's value: dragging it, or held on an arrow
Grip grip = Grip::None;
ImGuiID grip_id = 0;
ImGuiID typing = 0;           // the text row that is a field now
int typing_focus = 0;
std::string typed;            // (what the field holds: leaving it with Escape or B keeps it)
ImGuiID back_to = 0;          // a text row just left: the cursor goes back on it
int busy_frame = -1;
ImVec2 placed_at{};           // (Place)
/// The page's rows as last drawn, for a cursor whose row is gone (Host chosen: Cancel in its place): the nearest takes it
struct Here {
    ImGuiID id;
    float y;
    bool off;
};
std::vector<Here> here;
int lost = 0;                 // for how many frames

float RowHeight() { return 38.f * k; }
float Gutter() { return 16.f * k; }   // (left of the rows: the scroll mark)
float ValueWidth(float w, bool wide) { return wide ? w * .56f : std::max(w * .36f, std::min(150.f * k, w * .5f)); }

void Arrow(ImDrawList* draw, ImVec2 c, float s, int dir, ImU32 col) {
    const float d = static_cast<float>(dir);
    const ImVec2 tip{c.x + d * s, c.y}, top{c.x - d * s * .6f, c.y - s}, low{c.x - d * s * .6f, c.y + s};
    if (dir > 0) draw->AddTriangleFilled(top, tip, low, col);
    else draw->AddTriangleFilled(tip, top, low, col);
}

enum class Kind { Plain, Arrows, Switch, Check, Radio, Action, Progress };
struct Shape {
    Kind kind = Kind::Plain;
    bool on = false;          // a switch's, a check's or a radio's state
    bool changed = false;     // not the default
    bool number = false;      // its value can be dragged
    bool wide = false;        // a wide value (bindings)
    bool waiting = false;     // for a button
    int place = 0, count = 0; // a list with an order: where in it
    float part = 0.f;         // Progress
};
struct Did {
    int step = 0;             // 2 chosen, -1 / +1 left and right
    float drag = -1.f;        // a number's value dragged to: 0 to 1
};

bool Off() { return disabled_depth > 0; }

/// Where the rows' next item goes and how wide it is, and the cursor on it, if it is the page's first
ImVec2 Next(float* width) {
    ImVec2 at = ImGui::GetCursorScreenPos();
    const float in = Gutter() + static_cast<float>(indent) * 22.f * k;
    at.x += in;
    *width = rows_width - in;
    return at;
}
void TakeCursor(ImGuiID id) {
    ImGui::SetFocusID(id, ImGui::GetCurrentWindow());
    ImGui::SetNavCursorVisible(true);
}

Did Row(const char* label, const std::string& value, const char* explained, const Shape& look) {
    Did did;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const ImGuiIO& io = ImGui::GetIO();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float w;
    const ImVec2 p = Next(&w);
    const float h = RowHeight(), vw = ValueWidth(w, look.wide), vx = p.x + w - vw;
    ImGui::PushID(label);
    ImGui::SetCursorScreenPos(p);
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4{});   // (the choice is drawn here)
    const bool pressed = ImGui::InvisibleButton("##row", {w, h}, ImGuiButtonFlags_EnableNav);
    ImGui::PopStyleColor();
    const ImGuiID id = ImGui::GetItemID();
    const char* const name_end = ImGui::FindRenderedTextEnd(label);
    const std::string name(label, name_end);
    if (take_first || back_to == id) {
        take_first = false;
        back_to = 0;
        TakeCursor(id);
    }
    const bool off = Off();
    here.push_back({id, p.y - ImGui::GetWindowPos().y + ImGui::GetScrollY(), off});
    const bool cursor = g.NavCursorVisible;
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && (g.ActiveId == 0 || g.ActiveId == id || g.ActiveIdSource != ImGuiInputSource_Mouse);
    const bool focused = ImGui::IsItemFocused() && cursor;
    const bool lit = focused || (hovered && !cursor);
    const bool active = ImGui::IsItemActive() && g.ActiveIdSource == ImGuiInputSource_Mouse;
    const bool by_mouse = pressed && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    const float mx = io.MousePos.x;
    if (!any_row && focused) ImGui::SetScrollY(0.f);   // (the first: the heading above it too)
    any_row = true;
    if (!off && active && look.number && io.MouseClickedPos[0].x >= vx) {
        const float held = io.MouseDownDuration[0];
        if (grip_id != id) grip_id = id, grip = Grip::None;
        if (grip == Grip::None && std::fabs(mx - io.MouseClickedPos[0].x) > 6.f * k) grip = Grip::Drag;
        if (grip == Grip::None && held > .35f) grip = Grip::Repeat;
        if (grip == Grip::Drag) did.drag = std::clamp((mx - vx - 14.f * k) / (vw - 28.f * k), 0.f, 1.f);
        else if (grip == Grip::Repeat && ImGui::CalcTypematicRepeatAmount(held - io.DeltaTime, held, .35f, .07f) > 0) did.step = mx < vx + vw * .5f ? -1 : 1;
        held_long |= held > 1.6f;
        holding = true;
    } else if (!off && pressed && !(grip_id == id && grip != Grip::None)) {   // (let go after a drag: nothing more)
        did.step = 2;
        if (by_mouse && look.kind == Kind::Arrows && mx >= vx) did.step = mx < vx + vw * .33f ? -1 : 1;
        if (by_mouse && look.place && mx >= vx && mx < vx + 34.f * k) did.step = look.place > 1 ? -1 : 0;   // (its arrows: up, down)
        else if (by_mouse && look.place && mx >= vx && mx < vx + 68.f * k) did.step = look.place < look.count ? 1 : 0;
        if (by_mouse && look.kind == Kind::Switch && mx >= vx && (mx >= vx + vw * .5f) == look.on) did.step = 0;   // (that side is on already)
    }
    if (grip_id == id && !active) grip_id = 0, grip = Grip::None;
    if (focused) {
        static constexpr ImGuiKey left[] = {ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft};
        static constexpr ImGuiKey right[] = {ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight};
        bool l = false, r = false;
        for (const ImGuiKey key : left) l |= ImGui::IsKeyPressed(key);
        for (const ImGuiKey key : right) r |= ImGui::IsKeyPressed(key);
        if (!off && (l || r)) {
            if (look.kind == Kind::Switch) did.step = r != look.on ? 2 : did.step;   // (left: off, right: on, as its sides)
            else if (look.kind == Kind::Arrows) did.step = l ? -1 : 1;
            else if (look.place && (l ? look.place > 1 : look.place < look.count)) did.step = l ? -1 : 1;
        }
        // left and right are the row's: moving sideways would leave the page
        for (const auto& keys : {left, right}) {
            for (int i = 0; i < 3; ++i) {
                if (ImGui::IsKeyDown(keys[i])) {
                    holding |= look.number && !off;
                    held_long |= ImGui::GetKeyData(keys[i])->DownDuration > 1.f;
                }
                ImGui::SetKeyOwner(keys[i], id);
            }
        }
    }
    if ((did.step || did.drag >= 0.f) && lit) popped = id, popped_time = did.drag >= 0.f ? 1.f : 0.f;
    const char* const text = explained ? explained : "";
    if (focused) said_focus = {name, text};
    if (hovered) said_hover = {name, text};
    if (said_first.name.empty()) said_first = {name, text};
    if (lit) {
        has_target = true;
        target_y = p.y - ImGui::GetWindowPos().y + ImGui::GetScrollY();
        target_x = p.x - ImGui::GetWindowPos().x;
        target_h = h;
        target_split = vw;
    }

    const float a = off ? .45f : 1.f, round = 7.f * k, pad = 18.f * k, cy = p.y + h * .5f;
    const ImVec2 q{p.x + w, p.y + h};
    layers.SetCurrentChannel(draw, LayerFills);
    draw->AddRectFilled(p, q, Color(hovered && !lit ? RowHot : Look::Row, a), round);
    draw->AddRectFilled({vx, p.y}, q, Color(RowValue, a), round, ImDrawFlags_RoundCornersRight);
    draw->AddLine({vx, p.y + 1.f}, {vx, q.y - 1.f}, Color(Line, .8f * a), std::max(1.f, k));
    draw->AddRect(p, q, Color(Line, a), round, 0, std::max(1.f, 1.3f * k));
    layers.SetCurrentChannel(draw, LayerWords);
    float lpx = 25.f * k, vpx = 23.f * k;
    const std::string words = Shrink(Bold, &lpx, 17.f * k, name, vx - p.x - pad - 12.f * k);   // (a long one: smaller first)
    if (lit) draw->AddCircleFilled({p.x + 9.f * k, cy}, 3.6f * k, Color(Yellow, a), 14);
    Look::Text(draw, Bold, lpx, {p.x + pad, cy - lpx * .5f}, Color(White, a), words.c_str());
    // the value: ink on the yellow plate when the row is the chosen one
    const ImU32 ink = Color(Ink, a), plain = Color(look.changed ? Yellow : White, a);
    const float tip = 6.f * k;
    const auto say = [&](float room, float center, ImU32 color, float least = 15.f) {
        const std::string v = Shrink(Bold, &vpx, least * k, value, room);
        const ImVec2 z = Measure(Bold, vpx, v.c_str());
        Look::Text(draw, Bold, vpx, {center - z.x * .5f, cy - z.y * .5f}, color, v.c_str());
    };
    switch (look.kind) {
    case Kind::Switch:
        for (int i = 0; i < 2; ++i) {   // its two sides, the one it is on filled
            const char* const side = i ? "On" : "Off";
            const ImVec2 sa{vx + vw * .5f * static_cast<float>(i) + 4.f * k, p.y + 4.f * k}, sb{sa.x + vw * .5f - 8.f * k, q.y - 4.f * k};
            const bool here = look.on == (i == 1);
            if (here) draw->AddRectFilled(sa, sb, Color(lit ? Red : RedDark, a), 5.f * k);
            const ImVec2 z = Measure(Bold, vpx, side);
            Look::Text(draw, Bold, vpx, {(sa.x + sb.x - z.x) * .5f, cy - z.y * .5f},
                       here ? Color(White, a) : lit ? Color(Ink, .6f * a) : Color(Dim, .8f * a), side);
        }
        break;
    case Kind::Check:
    case Kind::Radio: {   // a box or a ring at the right, the value before it
        const float s = 10.5f * k;
        const ImVec2 c{q.x - pad - s, cy};
        const ImU32 edge = lit ? ink : Color(Dim, a), mark = lit ? ink : Color(Yellow, a);
        if (look.kind == Kind::Check) {
            draw->AddRect({c.x - s, c.y - s}, {c.x + s, c.y + s}, edge, 3.f * k, 0, std::max(1.5f, 2.f * k));
            if (look.on) {
                const ImVec2 tick[3] = {{c.x - s * .55f, c.y}, {c.x - s * .1f, c.y + s * .45f}, {c.x + s * .6f, c.y - s * .5f}};
                draw->AddPolyline(tick, 3, mark, 0, std::max(2.f, 3.f * k));
            }
        } else {
            draw->AddCircle(c, s, edge, 24, std::max(1.5f, 2.f * k));
            if (look.on) draw->AddCircleFilled(c, s * .55f, mark, 20);
        }
        float from = pad * .7f;
        if (look.place) {   // its arrows, faded at the list's ends
            for (const int d : {-1, 1}) {
                const ImVec2 m{vx + (d < 0 ? 19.f : 51.f) * k, cy};
                const ImU32 col = Color(lit ? Ink : White, a * ((d < 0 ? look.place > 1 : look.place < look.count) ? .9f : .25f));
                const ImVec2 point{m.x, m.y + static_cast<float>(d) * tip}, one{m.x - tip, m.y - static_cast<float>(d) * tip * .6f}, two{m.x + tip, one.y};
                if (d < 0) draw->AddTriangleFilled(point, two, one, col);
                else draw->AddTriangleFilled(one, two, point, col);
            }
            from = 72.f * k;
        }
        if (!value.empty()) {
            const float room = vw - from - pad - s * 2.f - 8.f * k;
            const std::string v = Shrink(Bold, &vpx, 15.f * k, value, room);
            Look::Text(draw, Bold, vpx, {vx + from, cy - vpx * .5f}, lit ? ink : Color(Dim, a), v.c_str());
        }
        break;
    }
    case Kind::Arrows: {
        const ImU32 col = lit ? ink : Color(White, .8f * a);
        Arrow(draw, {vx + 14.f * k, cy}, tip, -1, col);
        Arrow(draw, {q.x - 14.f * k, cy}, tip, 1, col);
        say(vw - 52.f * k, vx + vw * .5f, lit ? ink : plain);
        break;
    }
    case Kind::Progress: {
        const ImVec2 bar{vx + 12.f * k, q.y - 11.f * k};
        const float bw = vw - 24.f * k, bh = 5.f * k;
        draw->AddRectFilled(bar, {bar.x + bw, bar.y + bh}, lit ? Color(Ink, .25f) : Color(Line, .5f), bh * .5f);
        if (look.part > 0.f) draw->AddRectFilled(bar, {bar.x + std::max(bh, bw * std::min(look.part, 1.f)), bar.y + bh}, lit ? ink : Color(Yellow), bh * .5f);
        vpx = 18.f * k;
        const std::string v = Shrink(Bold, &vpx, 13.f * k, value, bw);
        const ImVec2 z = Measure(Bold, vpx, v.c_str());
        Look::Text(draw, Bold, vpx, {vx + (vw - z.x) * .5f, p.y + 4.f * k}, lit ? ink : Color(White), v.c_str());
        break;
    }
    default:
        if (!value.empty()) say(vw - 24.f * k, vx + vw * .5f, lit ? ink : Color(look.waiting || look.changed ? Yellow : Dim, a), look.wide ? 13.f : 15.f);
        else if (look.kind == Kind::Action) Arrow(draw, {q.x - 14.f * k, cy}, tip, 1, lit ? ink : Color(White, .8f * a));
        break;
    }
    ImGui::PopID();
    return did;
}

} // namespace

void Begin(const char* id, bool fresh) {
    take_first |= fresh;
    any_row = false;
    here.clear();
    indent = disabled_depth = disabled_from = 0;
    holding = held_long = false;
    said_focus = said_hover = said_first = {};
    if (page != id || fresh) {   // another page: the choice placed afresh, its first row's explanation, a slide in
        page = id;
        said_shown = {};
        shown = false;
        page_time = 0.f;
        typing = 0;
    }
    page_time += ImGui::GetIO().DeltaTime;
    if (fresh) ImGui::NavMoveRequestCancel();
    float slide = 1.f - std::min(page_time / .16f, 1.f);
    slide *= slide * slide;   // (the last of it slow)
    const ImVec2 room = ImGui::GetContentRegionAvail();
    ImGui::PushID(id);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + slide * 40.f * k);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (1.f - slide * .8f));
    ImGui::BeginChild("##rows", {room.x * .56f, room.y}, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoScrollbar);
    if (fresh) ImGui::SetScrollY(0.f);
    rows_width = ImGui::GetContentRegionAvail().x - 5.f * k;   // (the choice's plate is a little larger than its row)
    ImGui::SetCursorPosY(5.f * k);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 7.f * k});
    layers.Split(ImGui::GetWindowDrawList(), 3);
    layers.SetCurrentChannel(ImGui::GetWindowDrawList(), LayerWords);
    has_target = false;
}

void End() {
    while (disabled_depth > 0) EndDisabled();
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImDrawList* draw = window->DrawList;
    // the choice: a red row, a yellow plate on its value's side
    layers.SetCurrentChannel(draw, LayerChoice);
    const float e = Ease();
    if (has_target) {
        if (!shown) {   // (a page's first: there at once)
            shown = true;
            choice_y = target_y, choice_h = target_h, choice_x = target_x, choice_split = target_split;
            choice_alpha = 1.f;
        }
        choice_y += (target_y - choice_y) * e;
        choice_h += (target_h - choice_h) * e;
        choice_x += (target_x - choice_x) * e;
        choice_split += (target_split - choice_split) * e;
        choice_alpha += (1.f - choice_alpha) * e;
    } else {
        choice_alpha -= choice_alpha * e;
    }
    popped_time += ImGui::GetIO().DeltaTime;
    if (shown && choice_alpha > .02f) {
        const float x = window->Pos.x + choice_x, y = window->Pos.y + choice_y - window->Scroll.y;
        const float right = window->Pos.x + rows_width, vx = right - choice_split, round = 7.f * k;
        draw->AddRectFilled({x, y}, {vx + round, y + choice_h}, Color(Red, choice_alpha), round, ImDrawFlags_RoundCornersLeft);
        const float pop = 1.f + .07f * std::pow(std::max(0.f, 1.f - popped_time / .14f), 2.f);
        const ImVec2 c{vx + choice_split * .5f, y + choice_h * .5f}, half{choice_split * .5f * pop, choice_h * .5f * pop + k};
        const auto plate = [&](float o, const ImVec4& color) {
            draw->AddRectFilled({c.x - half.x - o, c.y - half.y - o}, {c.x + half.x + o, c.y + half.y + o}, Color(color, choice_alpha), round + o);
        };
        plate(3.f * k, Ink);
        plate(1.6f * k, White);
        const int start = draw->VtxBuffer.Size;
        plate(0.f, Yellow);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(draw, start, draw->VtxBuffer.Size, {0.f, c.y}, {0.f, c.y + half.y}, Color(Yellow), Color(YellowLow));
    }
    layers.Merge(draw);
    // the scroll mark, along the rows' left: as long as the part shown
    if (window->ScrollMax.y > 0.f) {
        const float x = window->Pos.x + 3.f * k, top = window->Pos.y + 4.f * k, length = window->Size.y - 8.f * k;
        const float part = window->Size.y / (window->Size.y + window->ScrollMax.y), at = window->Scroll.y / window->ScrollMax.y;
        draw->AddRectFilled({x, top}, {x + 3.f * k, top + length}, Color(Line, .5f), 2.f * k);
        const float from = top + length * (1.f - part) * at;
        draw->AddRectFilled({x, from}, {x + 3.f * k, from + length * part}, Color(Yellow), 2.f * k);
    }
    take_first = false;   // (a page without rows)
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    lost = g.NavCursorVisible && !g.NavIdIsAlive && g.ActiveId == 0 && !typing ? lost + 1 : 0;
    if (lost >= 2 && !here.empty()) {
        const auto far = [](const Here& h) { return std::fabs(h.y - target_y) + (h.off ? 1e6f : 0.f); };
        back_to = std::min_element(here.begin(), here.end(), [&](const Here& a, const Here& b) { return far(a) < far(b); })->id;
        lost = 0;
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    // the card: what the row with the cursor is, else the one under the mouse, else the last one shown
    const bool cursor = ImGui::GetCurrentContext()->NavCursorVisible;
    if (cursor && !said_focus.name.empty()) said_shown = said_focus;
    else if (!said_hover.name.empty()) said_shown = said_hover;
    else if (said_shown.name.empty()) said_shown = said_first;
    ImGui::SameLine(0.f, 0.f);
    const ImVec2 p = ImGui::GetCursorScreenPos(), room = ImGui::GetContentRegionAvail();
    if (!said_shown.text.empty() && room.x > 120.f * k) {
        const float x0 = p.x + 21.f * k, x1 = p.x + room.x, y0 = p.y + room.y * .10f, y1 = p.y + room.y, round = 10.f * k;
        draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled({x0, y0}, {x1, y1}, Color(Card), round);
        draw->AddRectFilled({x0, y0}, {x1, y0 + 6.f * k}, Color(Red), round, ImDrawFlags_RoundCornersTop);
        draw->AddRect({x0, y0}, {x1, y1}, Color(Line), round, 0, std::max(1.f, 1.3f * k));
        const float pad = 22.f * k, width = x1 - x0 - pad * 2.f;
        float y = y0 + 20.f * k;
        const float title = 28.f * k;
        Look::Text(draw, Bold, title, {x0 + pad, y}, Color(White), said_shown.name.c_str(), width);
        y += Measure(Bold, title, said_shown.name.c_str(), width).y + 9.f * k;
        // (20 pixels, down to 15 for long words; longer ones scroll: the right stick, the wheel over them, or by themselves)
        const char* const words = said_shown.text.c_str();
        const float space = y1 - 14.f * k - y;
        float px = 20.f * k, height = 0.f;
        for (;; px -= k) {
            height = Measure(SemiBold, px, words, width).y;
            if (height <= space || px <= 15.f * k) break;
        }
        static std::string scrolled;
        static float scroll = 0.f, still = 0.f;
        if (scrolled != said_shown.name) scrolled = said_shown.name, scroll = still = 0.f;
        if (height > space) {
            const ImGuiIO& io = ImGui::GetIO();
            const float most = height - space, was = scroll;
            if (ImGui::IsMouseHoveringRect({x0, y0}, {x1, y1}, false)) scroll -= io.MouseWheel * px * 3.f;
            scroll += (ImGui::GetKeyData(ImGuiKey_GamepadRStickDown)->AnalogValue - ImGui::GetKeyData(ImGuiKey_GamepadRStickUp)->AnalogValue) *
                      io.DeltaTime * px * 18.f;
            if (scroll != was) still = -6.f;   // (moved by hand: left there for a while)
            else if ((still += io.DeltaTime) > 4.f) scroll += io.DeltaTime * px * .9f;
            if (scroll > most && still > 4.f) still = -4.f, scroll = most;   // (at its end for a moment, then from the top)
            else if (scroll >= most && still > 0.f && was >= most) scroll = 0.f;
            scroll = std::clamp(scroll, 0.f, most);
            const float x = x1 - 9.f * k, at = y + space * scroll / height;
            draw->AddRectFilled({x, y}, {x + 3.f * k, y + space}, Color(Line, .5f), 2.f * k);
            draw->AddRectFilled({x, at}, {x + 3.f * k, at + space * space / height}, Color(Yellow), 2.f * k);
        }
        draw->PushClipRect({x0, y}, {x1, y1 - 10.f * k}, true);
        Look::Text(draw, SemiBold, px, {x0 + pad, y - scroll}, Color(White, .94f), words, width);
        draw->PopClipRect();
    }
    ImGui::Dummy(room);
    ImGui::PopStyleVar();
    ImGui::PopID();
}

void Section(const char* title) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float px = 23.f * k;
    if (ImGui::GetCursorPosY() > 6.f * k) ImGui::Dummy({0.f, 6.f * k});
    const ImVec2 p = ImGui::GetCursorScreenPos(), z = Measure(Bold, px, title);
    const float x = p.x + Gutter() + 4.f * k, right = p.x + rows_width, y = std::floor(p.y + z.y * .55f);
    Look::Text(draw, Bold, px, {x, p.y}, Color(Yellow), title);
    if (x + z.x + 14.f * k < right) draw->AddLine({x + z.x + 14.f * k, y}, {right, y}, Color(Line, .8f), std::max(1.f, 1.2f * k));
    ImGui::Dummy(z);
}

bool Switch(const char* label, bool* value, bool standard, const char* explained) {
    if (!Row(label, {}, explained, {.kind = Kind::Switch, .on = *value, .changed = *value != standard}).step) return false;
    *value = !*value;
    return true;
}

bool Choice(const char* label, int* value, const char* const* names, int count, int standard, const char* explained) {
    const int now = std::clamp(*value, 0, count - 1);
    const Did did = Row(label, names[now], explained, {.kind = count > 1 ? Kind::Arrows : Kind::Plain, .changed = now != standard});
    if (!did.step || count < 2) return false;
    *value = (now + (did.step == 2 ? 1 : did.step) + count) % count;
    return true;
}

bool Number(const char* label, float* value, float low, float high, float step, float standard, const char* format, const char* explained) {
    char text[48];
    std::snprintf(text, sizeof text, format, static_cast<double>(*value));
    const float near = step * .01f;
    const Did did = Row(label, text, explained, {.kind = Kind::Arrows, .changed = std::fabs(*value - standard) > near, .number = true});
    float to = *value;
    if (did.drag >= 0.f) to = low + std::round(did.drag * (high - low) / step) * step;
    else if (did.step) to = std::round(*value / step) * step + (did.step == 2 ? step : static_cast<float>(did.step) * step);
    else return false;
    if (did.step == 2 && to > high + near) to = low;   // (chosen past the top: the bottom; left and right stop at the ends)
    to = std::clamp(to, low, high);
    if (std::fabs(to - *value) <= near * .1f) return false;
    *value = to;
    return true;
}

bool Number(const char* label, int* value, int low, int high, int step, int standard, const char* format, const char* explained) {
    char text[48];
    std::snprintf(text, sizeof text, format, *value);
    const Did did = Row(label, text, explained, {.kind = Kind::Arrows, .changed = *value != standard, .number = true});
    int to = *value;
    if (did.drag >= 0.f) {
        to = low + static_cast<int>(std::lround(did.drag * static_cast<float>(high - low) / static_cast<float>(step))) * step;
    } else if (did.step == 2) {
        to = *value >= high ? low : *value + step;
    } else if (did.step) {
        const int by = step * (held_long && high - low > 40 * step ? 5 : 1);
        to = did.step > 0 ? (*value / by + 1) * by : ((*value + by - 1) / by - 1) * by;   // (to the next whole step)
    } else {
        return false;
    }
    to = std::clamp(to, low, high);
    if (to == *value) return false;
    *value = to;
    return true;
}

bool Action(const char* label, const std::string& value, const char* explained) {
    return Row(label, value, explained, {.kind = Kind::Action}).step == 2;
}
bool Check(const char* label, bool on, const std::string& value, const char* explained) {
    return Row(label, value, explained, {.kind = Kind::Check, .on = on}).step == 2;
}
bool Radio(const char* label, bool on, const std::string& value, const char* explained) {
    return Row(label, value, explained, {.kind = Kind::Radio, .on = on}).step == 2 && !on;
}
int Item(const char* label, bool on, int place, int count, const char* explained) {
    const std::string value = place ? std::to_string(place) + " of " + std::to_string(count) : std::string{};
    return Row(label, value, explained, {.kind = Kind::Check, .on = on, .place = place, .count = count}).step;
}
void Info(const char* label, const std::string& value, const char* explained) {
    Row(label, value, explained, {});
}
bool Binding(const char* label, const std::string& value, bool waiting, const char* explained) {
    return Row(label, value, explained, {.kind = Kind::Plain, .wide = true, .waiting = waiting}).step == 2;
}
void Progress(const char* label, float part, const std::string& value, const char* explained) {
    Row(label, value, explained, {.kind = Kind::Progress, .part = part});
}

bool Text(const char* label, char* text, std::size_t size, const char* hint, const char* explained, int lines, ImGuiInputTextFlags flags) {
    const std::string scope(label, ImGui::FindRenderedTextEnd(label));
    ImGui::PushID(label);
    const ImGuiID row = ImGui::GetID("##row"), field = ImGui::GetID("##field");
    ImGui::PopID();
    if (typing != field) {
        std::string value = *text ? text : hint;   // (its first line; all of it on the card)
        value = value.substr(0, value.find('\n'));
        std::string words = explained;
        if (*text && (lines > 1 || std::strlen(text) > 24)) words += std::string("\n\nNow: ") + text;
        if (Row(label, value, words.c_str(), {.kind = Kind::Plain, .changed = *text != 0, .wide = lines > 1 || size > 64}).step != 2) return false;
        typing = field;
        typing_focus = 2;
        typed = text;
        return false;
    }
    // a field now: beside its name, or under it when it has several lines
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float w;
    const ImVec2 p = Next(&w);
    const float h = RowHeight(), round = 7.f * k;
    const bool under = lines > 1;
    const float all = under ? h + ImGui::GetTextLineHeight() * static_cast<float>(lines) + 20.f * k : h;
    const float vw = under ? w : ValueWidth(w, size > 64), vx = p.x + w - vw;
    layers.SetCurrentChannel(draw, LayerFills);
    draw->AddRectFilled(p, {p.x + w, p.y + all}, Color(Red), round);
    const ImVec2 a{under ? p.x + 5.f * k : vx, under ? p.y + h : p.y + 2.f * k}, b{p.x + w - (under ? 5.f : 2.f) * k, p.y + all - (under ? 5.f : 2.f) * k};
    draw->AddRectFilled(a, b, Color(Yellow), round);
    layers.SetCurrentChannel(draw, LayerWords);
    float px = 25.f * k;
    const std::string name = Shrink(Bold, &px, 17.f * k, scope, (under ? w : vx - p.x) - 30.f * k);
    Look::Text(draw, Bold, px, {p.x + 18.f * k, p.y + (h - px) * .5f}, Color(White), name.c_str());
    ImGui::PushID(label);
    ImGui::PushStyleColor(ImGuiCol_Text, Ink);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4{Ink.x, Ink.y, Ink.z, .55f});
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4{});
    for (const ImGuiCol c : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_ChildBg}) ImGui::PushStyleColor(c, ImVec4{});
    if (typing_focus > 0) {
        --typing_focus;
        ImGui::SetKeyboardFocusHere();
    }
    bool done = false;
    if (under) {
        ImGui::SetCursorScreenPos(a);
        ImGui::InputTextMultiline("##field", text, size, {b.x - a.x, b.y - a.y}, flags | ImGuiInputTextFlags_NoHorizontalScroll);
    } else {
        ImGui::SetCursorScreenPos({a.x, p.y + (h - ImGui::GetFrameHeight()) * .5f});
        ImGui::SetNextItemWidth(b.x - a.x);
        done = ImGui::InputTextWithHint("##field", hint, text, size, flags | ImGuiInputTextFlags_EnterReturnsTrue);
    }
    // Leaving keeps what was typed: ImGui's Escape (and a controller's B, the way out of several lines) puts back what the
    // field held before, which would throw a written report away
    const bool active = ImGui::IsItemActive();
    if (active) typed = text;
    else if (typing_focus == 0 && typed != text) std::snprintf(text, size, "%s", typed.c_str());
    ImGui::PopStyleColor(7);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy({w, all});
    any_row = true;
    said_focus = said_hover = {scope, explained};
    has_target = false;
    shown = false;
    busy_frame = ImGui::GetFrameCount();
    if (done || (typing_focus == 0 && !active)) {
        typing = 0;
        back_to = row;
    }
    return true;
}

void Levels(const float level[2], const float mark[2], float lot) {
    float w;
    const ImVec2 p = Place(&w);
    const float vw = ValueWidth(w, false), x0 = p.x + w - vw + 14.f * k, x1 = p.x + w - 14.f * k, bar = 5.f * k, gap = 3.f * k;
    ImDrawList* const draw = ImGui::GetWindowDrawList();
    for (int c = 0; c < 2; ++c) {
        const float y = p.y - 2.f * k + static_cast<float>(c) * (bar + gap), to = x0 + (x1 - x0) * level[c], split = x0 + (x1 - x0) * lot;
        draw->AddRectFilled({x0, y}, {x1, y + bar}, Color(RowValue), bar * .5f);
        if (to > x0 + 1.f) draw->AddRectFilled({x0, y}, {std::min(to, split), y + bar}, Color(Yellow), bar * .5f);
        if (to > split) draw->AddRectFilled({split, y}, {to, y + bar}, Color(Red), bar * .5f);
        if (mark[c] > 0.f) {
            const float mx = x0 + (x1 - x0) * mark[c], half = std::max(1.f, 1.3f * k);
            draw->AddRectFilled({mx - half, y}, {mx + half, y + bar}, Color(mark[c] >= lot ? Red : White));
        }
    }
    Placed(bar * 2.f + gap);
}
void Words(const std::string& text, Tone tone) {
    float w;
    const ImVec2 p = Next(&w);
    const float px = 20.f * k, pad = 6.f * k;
    const ImVec4& color = tone == Tone::Good ? Look::Good : tone == Tone::Bad ? Look::Bad : tone == Tone::Warn ? Look::Warn : Dim;
    const ImVec2 z = Measure(SemiBold, px, text.c_str(), w - pad * 2.f);
    Look::Text(ImGui::GetWindowDrawList(), SemiBold, px, {p.x + pad, p.y}, Color(color), text.c_str(), w - pad * 2.f);
    ImGui::Dummy({w, z.y + 3.f * k});
}

void BeginDisabled(bool disabled) {
    if (disabled) ++disabled_depth;
    disabled_from = disabled_from << 1 | (disabled ? 1 : 0);   // (which of them did)
}
void EndDisabled() {
    if (disabled_from & 1) --disabled_depth;
    disabled_from >>= 1;
}
void Indent(int step) { indent = std::max(0, indent + step); }
bool Holding() { return holding; }
bool Busy() { return typing != 0 || busy_frame >= ImGui::GetFrameCount() - 1; }
void KeepBack() { busy_frame = ImGui::GetFrameCount(); }

ImVec2 Place(float* width) {
    placed_at = ImGui::GetCursorScreenPos();
    return Next(width);
}
void Placed(float height) {
    ImGui::SetCursorScreenPos(placed_at);
    ImGui::Dummy({rows_width, height});
    any_row = true;
}
void Explain(const char* name, const char* text, bool chosen, bool hovered) {
    if (take_first) {   // (the page's first is this part)
        take_first = false;
        TakeCursor(ImGui::GetItemID());
    }
    if (chosen) said_focus = {name, text};
    if (hovered) said_hover = {name, text};
}

} // namespace NL::Rows
