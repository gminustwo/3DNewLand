// Copyright 2026 3DNewLand
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

// The launcher's start screen (menu_look.h, NL::Clean): one button that is whatever comes next (choose the game, build
// its native code, play), the game files and saves behind it, a newer release. The settings are menu_settings.cpp's.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include <imgui.h>
#include <imgui_internal.h>
#include "dump.h"   // (native/runtime: the game file's release)
#include "nl/button_glyphs.h"
#include "nl/menu_look.h"
#include "nl/overlay.h"

namespace NL {
namespace {

using namespace Clean;
using Look::Color;
using Look::Measure;
using Action = OverlayAction::Kind;
using Code = LauncherSnapshot::Code;
using Update = LauncherSnapshot::Update;
using Saves = LauncherSnapshot::Saves;
using Sync = LauncherSnapshot::Sync;
using Place = LauncherSnapshot::Place;

/// A direction pressed this frame (held: again and again), taken from ImGui's own way through the buttons
bool Pressed(ImGuiID owner, std::initializer_list<ImGuiKey> keys) {
    bool pressed = false;
    for (const ImGuiKey key : keys) {
        pressed |= ImGui::IsKeyPressed(key);
        ImGui::SetKeyOwner(key, owner);
    }
    return pressed;
}
bool Up(ImGuiID owner) { return Pressed(owner, {ImGuiKey_UpArrow, ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp}); }
bool Down(ImGuiID owner) { return Pressed(owner, {ImGuiKey_DownArrow, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown}); }
bool Left(ImGuiID owner) { return Pressed(owner, {ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft}); }
bool Right(ImGuiID owner) { return Pressed(owner, {ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight}); }

void Focus(ImGuiID id) {
    ImGui::SetFocusID(id, ImGui::GetCurrentWindow());
    ImGui::SetNavCursorVisible(true);
}

/// A newly shown page's first button takes the cursor: for some frames, as ImGui's own first pick comes a frame late
int hold_focus = 0;
void FocusFirst(ImGuiID id) {
    if (hold_focus <= 0) return;
    --hold_focus;
    if (ImGui::GetFocusID() == id) hold_focus = 0;
    else Focus(id);
}

bool GoesBack() {
    if (ImGui::IsAnyItemActive() || ImGui::GetIO().WantTextInput) return false;
    return ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
           ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false);
}

std::string Percent(float part) {
    return std::to_string(static_cast<int>(std::clamp(part, 0.f, 1.f) * 100.f)) + "%";
}

/// What is wrong with the saves, that the game waits for ("" nothing)
std::string SavesTrouble(const LauncherSnapshot& l) {
    if (l.keep_lost) return "The folder your saves are kept in isn't there now, so the game waits. See Game files.";
    if (l.sync == Sync::Conflict) return "This device and another both changed the save. Choose one in Game files.";
    return {};
}

/// The cards of the game files' page, one under the other
class Cards {
public:
    Cards(float left, float wide) : x(left), width(wide), draw(ImGui::GetWindowDrawList()) {}

    /// `side`: its one button is at the right of its words (SideButton)
    void Begin(bool side, Icon icon, const char* title, const std::string& state = {}, const ImVec4& color = TextDim) {
        aside = side ? 168.f * s : 0.f;
        layers.Split(draw, 2);
        layers.SetCurrentChannel(draw, 1);
        top = ImGui::GetCursorScreenPos().y;
        y = top + 18.f * s;
        const float px = 19.f * s;
        Clean::DrawIcon(draw, icon, {x + 30.f * s, y + px * .55f}, 20.f * s, Color(TextDim));
        Look::Text(draw, Look::Bold, px, {Inner(), y}, Color(Clean::Text), title);
        y += px * 1.25f + 4.f * s;
        if (!state.empty()) Say(state, color, Look::SemiBold, 16.f);
    }
    /// Words over the card's width
    void Say(const std::string& words, const ImVec4& color = TextDim, Look::Face face = Look::Regular, float size = 15.f) {
        if (words.empty()) return;
        const float px = size * s, wrap = Room();
        Look::Text(draw, face, px, {Inner(), y}, Color(color), words.c_str(), wrap);
        y += Measure(face, px, words.c_str(), wrap).y + 5.f * s;
    }
    void Bar(float part) {
        y += 4.f * s;
        Clean::Bar(draw, {Inner(), y}, Room(), part);
        y += 14.f * s;
    }
    /// A button after the last one of its row, or on the next row
    bool Button(const char* id, const char* label, bool enabled = true, Kind kind = Kind::Secondary, Icon icon = Icon::None) {
        const float px = 16.f * s, h = 38.f * s;
        float w = std::max(110.f * s, Measure(Look::SemiBold, px, label).x + 32.f * s + (icon == Icon::None ? 0.f : px * 1.6f));
        w = std::min(w, Room());
        if (along > 0.f && along + w > Room()) Row();
        if (along == 0.f) y += 6.f * s;
        const bool hit = Clean::Button(id, label, {Inner() + along, y}, {w, h}, kind, icon, enabled, px);
        Made(enabled);
        along += w + 8.f * s;
        return hit;
    }
    /// The card's only button, after its words
    bool SideButton(const char* id, const char* label, bool enabled = true) {
        y = std::max(y, top + 58.f * s);
        const float w = 150.f * s, h = 38.f * s;
        const bool hit = Clean::Button(id, label, {x + width - 18.f * s - w, std::floor((top + y + 14.f * s - h) * .5f)}, {w, h}, Kind::Secondary, Icon::None, enabled, 16.f * s);
        Made(enabled);
        return hit;
    }
    /// The next button goes under the last ones
    void Row() {
        if (along > 0.f) y += 38.f * s + 2.f * s;
        along = 0.f;
    }
    /// A text field over the card's width
    bool Field(const char* id, const char* hint, char* text, std::size_t size) {
        Row();
        y += 4.f * s;
        ImGui::SetCursorScreenPos({Inner(), y});
        ImGui::SetNextItemWidth(Room());
        ImGui::InputTextWithHint(id, hint, text, size);
        ids.push_back(ImGui::GetItemID());
        y += ImGui::GetFrameHeight() + 4.f * s;
        return ImGui::IsItemDeactivatedAfterEdit();
    }
    void End() {
        Row();
        y += 14.f * s;
        layers.SetCurrentChannel(draw, 0);
        Clean::Card(draw, {x, top}, {x + width, y});
        layers.Merge(draw);
        // the cursor came to one of its buttons: all of the card in view, for the page's first and last what is around them too
        const ImGuiID now = ImGui::GetCurrentContext()->NavCursorVisible ? ImGui::GetFocusID() : 0;
        if (now != 0 && std::find(ids.begin(), ids.end(), now) != ids.end() && now != scrolled_to) {
            scrolled_to = now;
            const bool first = cards == 0;
            ImGui::ScrollToRect(ImGui::GetCurrentWindow(), {{x, first ? top - 60.f * s : top - 12.f * s}, {x + width, y + 12.f * s}}, ImGuiScrollFlags_KeepVisibleEdgeY);
        }
        ids.clear();
        ++cards;
        ImGui::SetCursorScreenPos({x, top});
        ImGui::Dummy({width, y - top + 12.f * s});
    }
    ImGuiID First() const { return first_id; }   ///< The page's first button

private:
    void Made(bool enabled) {
        ids.push_back(ImGui::GetItemID());
        if (first_id == 0 && enabled) first_id = ImGui::GetItemID();
    }
    float Inner() const { return x + 52.f * s; }
    float Room() const { return width - 52.f * s - 20.f * s - aside; }
    float x, width, top = 0.f, y = 0.f, along = 0.f, aside = 0.f;
    ImDrawList* draw;
    ImDrawListSplitter layers;
    ImGuiID first_id = 0;
    int cards = 0;
    std::vector<ImGuiID> ids;   // the card's buttons
    static inline ImGuiID scrolled_to = 0;
};

} // namespace

/// The program's icon and name, top left
static void Brand() {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    Look::DrawIcon(draw, {24.f * s, 25.f * s}, std::round(30.f * s));
    Look::Text(draw, Look::Bold, 19.f * s, {62.f * s, 40.f * s - 19.f * s * .6f}, Color(Clean::Text), "3DNewLand");
}
/// The way back, top right
static bool BackButton() {
    return RoundButton("##back", Icon::Back, {ImGui::GetIO().DisplaySize.x - 60.f * s, 22.f * s}, 36.f * s, "Back");
}

void Overlay::StartHome(Edit& m, bool appearing) {
    const LauncherSnapshot& l = m.launcher;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (appearing) hold_focus = 30;

    // Top left the program, top right what is not the game's
    Brand();
    std::vector<ImGuiID> tops;   // from right to left
    float x = size.x - 24.f * s - 36.f * s;
    const auto round = [&](const char* id, Icon icon, const char* name) {
        const bool hit = RoundButton(id, icon, {x, 22.f * s}, 36.f * s, name);
        tops.push_back(ImGui::GetItemID());
        x -= 44.f * s;
        return hit;
    };
    if (round("##quit", Icon::Close, "Quit")) Act(Action::Quit);
    if (round("##settings", Icon::Gear, "Settings")) {
        screen = Screen::Settings;
        tab = TabGame;
    }
    if (!l.support.empty() && round("##support", Icon::Heart, "Buy Me a Coffee")) Act(Action::LauncherSupport);
    if (!l.discord.empty() && round("##discord", Icon::Discord, "Join the Mario Recomps Discord")) Act(Action::LauncherDiscord);
    if (l.update != Update::None) {
        const std::string label = l.update == Update::Working ? "Updating" + (l.update_progress >= 0.f ? " " + Percent(l.update_progress) : std::string("..."))
                                                              : "Update to " + l.update_version;
        const float px = 14.f * s, w = Measure(Look::SemiBold, px, label.c_str()).x + 46.f * s;
        if (Clean::Button("##update", label.c_str(), {x + 36.f * s - w, 22.f * s}, {w, 36.f * s}, Kind::Secondary, Icon::Download, true, px)) screen = Screen::Update;
        tops.push_back(ImGui::GetItemID());
    }

    // In the middle: the icon, the game, how things stand and the button for what comes next
    const float cx = size.x * .5f, wrap = 620.f * s;
    float y = size.y * .5f - 236.f * s;
    const float icon = std::round(168.f * s);
    Look::DrawGlow(draw, {cx, y + icon * .5f}, 330.f * s);
    Look::DrawIcon(draw, {cx - icon * .5f, y}, icon);
    y += icon + 18.f * s;
    y += Centered(draw, Look::Bold, 32.f * s, cx, y, Color(Clean::Text), "Super Mario 3D Land", wrap) + 4.f * s;

    enum class Next { Play, Choose, Code, Build, Cancel, Files } next = Next::Play;
    std::string status, label = "Play";
    ImVec4 color = TextDim;
    Icon mark = Icon::Play;
    bool enabled = true;
    float part = -2.f;   // (a bar under the button: how far; -1 unknown, -2 none)
    const std::string trouble = SavesTrouble(l);
    const auto choose = [&] {   // (without a file dialog the path is typed, on the game files' page)
        next = l.can_browse ? Next::Choose : Next::Files;
        label = l.can_browse ? "Choose the game" : "Game files";
        mark = l.can_browse ? Icon::Box : Icon::Folder;
    };
    if (l.pick) {
        status = l.pick == 1 ? "Copying the game file..." : "Copying the native code...";
        label = l.pick_progress >= 0.f ? Percent(l.pick_progress) : "Copying";
        mark = Icon::None;
        enabled = false;
        part = l.pick_progress;
    } else if (l.game.empty()) {
        choose();
        if (l.pick_bad[0]) status = l.pick_note[0], color = Bad;
        else status = l.game_note.empty() ? "Choose your own copy of the game: a decrypted .3ds, .cci, .cxi or .zcci." : l.game_note;
    } else if (!l.game_note.empty()) {
        choose();
        status = l.game_note;
        color = Bad;
    } else if (l.code == Code::Building) {
        next = Next::Cancel;
        status = l.code_note.empty() ? "Building the native code..." : l.code_note;
#ifdef __ANDROID__
        status += "\nYou can use other apps meanwhile.";
#endif
        label = "Cancel";
        mark = Icon::Close;
        part = l.progress;
    } else if (l.code != Code::Ready) {
        status = l.code == Code::Failed      ? "The native code could not be built. " + l.code_note
                 : l.code == Code::Outdated  ? "This version needs the native code built again. Your saves and settings stay."
                 : l.code == Code::OtherGame ? "The native code is from another release of the game: build it for this one."
                                             : "One thing left: the game's code, made into native code from your copy. Once, a few minutes.";
        if (l.code == Code::Failed) color = Bad;
        if (l.can_build) {
            next = Next::Build;
            label = l.code == Code::Missing ? "Build the native code" : "Rebuild the native code";
            mark = Icon::Wrench;
        } else {
            status = l.pick_bad[1] ? l.pick_note[1] : "The native code comes from a PC. Game files says how.";
            color = l.pick_bad[1] ? Bad : TextDim;
#ifdef __ANDROID__
            next = Next::Code;
            label = "Choose recomp-android...";
            mark = Icon::Folder;
#else
            next = Next::Files;
            label = "Game files";
            mark = Icon::Folder;
#endif
        }
    } else if (l.update == Update::Working) {
        status = "3DNewLand is being updated.";
        enabled = false;
    } else if (l.place == Place::Moving) {
        status = "The user folder is being moved.";
        enabled = false;
        part = l.place_progress;
    } else if (!l.can_play) {
        status = trouble.empty() ? "The game can't start yet. See Game files." : trouble;
        color = Bad;
        next = Next::Files;
        label = "Game files";
        mark = Icon::Folder;
    } else {
        status = trouble.empty() ? std::string("Running from your own copy (") + dump_release_name(g_release) + ")." : trouble;
        if (!trouble.empty()) color = Warn;
    }
    const float told = Centered(draw, Look::SemiBold, 16.f * s, cx, y, Color(color), status.c_str(), wrap);
    y += std::max(told, 20.f * s) + 26.f * s;

    float px = 18.f * s;
    const float bw = std::max(240.f * s, Measure(Look::SemiBold, px, label.c_str()).x + 84.f * s), bh = 52.f * s;
    // (one button whatever it does: the cursor stays on it)
    const bool go = Clean::Button("##next", label.c_str(), {cx - bw * .5f, y}, {bw, bh}, next == Next::Cancel ? Kind::Secondary : Kind::Primary, mark, enabled, px);
    const ImGuiID play = ImGui::GetItemID();
    FocusFirst(play);
    y += bh;
    if (part > -2.f) Clean::Bar(draw, {cx - 170.f * s, y + 16.f * s}, 340.f * s, part);
    y += part > -2.f ? 38.f * s : 20.f * s;
    const float fw = 132.f * s, fh = 36.f * s, gap = 10.f * s;
    if (Clean::Button("##files", "Game files", {cx - gap * .5f - fw, y}, {fw, fh}, Kind::Ghost, Icon::Folder)) screen = Screen::Files;
    const ImGuiID files = ImGui::GetItemID();
    if (Clean::Button("##mods", "Mods", {cx + gap * .5f, y}, {fw, fh}, Kind::Ghost, Icon::Leaf)) {
        screen = Screen::Settings;
        tab = TabMods;
    }
    const ImGuiID mods_button = ImGui::GetItemID();
    if (go) {
        switch (next) {
        case Next::Play: Act(Action::LauncherPlay); break;
        case Next::Choose: Act(Action::LauncherBrowse); break;
        case Next::Code: Act(Action::LauncherBrowseCode); break;
        case Next::Build: Act(Action::LauncherBuild); break;
        case Next::Cancel: Act(Action::LauncherCancel); break;
        case Next::Files: screen = Screen::Files; break;
        }
    }

    const ImVec2 z = Measure(Look::SemiBold, 14.f * s, l.version.c_str());
    Look::Text(draw, Look::SemiBold, 14.f * s, {size.x - 24.f * s - z.x, size.y - 20.f * s - z.y}, Color(TextFaint), l.version.c_str());

    // The ways between the buttons: the middle's down and up, the top's row from its settings
    const ImGuiID now = ImGui::GetFocusID();
    const auto top = std::find(tops.begin(), tops.end(), now);
    if (now != play && now != files && now != mods_button && top == tops.end()) return;
    const bool up = Up(now), down = Down(now), left = Left(now), right = Right(now);
    if (top != tops.end()) {
        if (left && top + 1 != tops.end()) Focus(*(top + 1));
        else if (right && top != tops.begin()) Focus(*(top - 1));
        else if (down) Focus(play);
    } else if (now == play) {
        if (up) Focus(l.update != Update::None ? tops.back() : tops[1]);
        else if (down) Focus(files);
    } else {
        if (up) Focus(play);
        else if (now == files && right) Focus(mods_button);
        else if (now == mods_button && left) Focus(files);
    }
}

void Overlay::StartUpdate(Edit& m, bool appearing) {
    const LauncherSnapshot& l = m.launcher;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (appearing) hold_focus = 30;
    Brand();
    if (BackButton() || GoesBack() || l.update == Update::None) screen = Screen::Start;
    const ImGuiID back = ImGui::GetItemID();
    const float cx = size.x * .5f, wrap = 560.f * s;
    float y = size.y * .5f - 130.f * s;
    Clean::DrawIcon(draw, Icon::Download, {cx, y}, 44.f * s, Color(TextDim));
    y += 44.f * s;
    y += Centered(draw, Look::Bold, 27.f * s, cx, y, Color(Clean::Text), ("3DNewLand " + l.update_version + " is available").c_str(), wrap) + 6.f * s;
    const bool failed = l.update == Update::Failed;
    y += Centered(draw, Look::SemiBold, 16.f * s, cx, y, Color(failed ? Bad : TextDim), l.update_note.c_str(), wrap) + 24.f * s;
    if (l.update == Update::Working) {
        Clean::Bar(draw, {cx - 170.f * s, y + 20.f * s}, 340.f * s, l.update_progress);
        FocusFirst(back);
        return;
    }
    const float bh = 46.f * s, gap = 12.f * s;
    ImGuiID first = 0;
    if (l.update_installable) {
        const float w = 190.f * s;
        if (Clean::Button("##now", failed ? "Try again" : "Update now", {cx - gap * .5f - w, y}, {w, bh}, Kind::Primary, Icon::Download)) Act(Action::LauncherUpdate);
        first = ImGui::GetItemID();
        if (Clean::Button("##new", "What's new", {cx + gap * .5f, y}, {w, bh}, Kind::Secondary)) Act(Action::LauncherUpdatePage);
    } else {
        const float w = 280.f * s;
        if (Clean::Button("##now", "Open the download page", {cx - w * .5f, y}, {w, bh}, Kind::Primary, Icon::Download)) Act(Action::LauncherUpdatePage);
        first = ImGui::GetItemID();
    }
    FocusFirst(first);
}

void Overlay::StartFiles(Edit& m, bool appearing) {
    const LauncherSnapshot& l = m.launcher;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (appearing) hold_focus = 30;
    Brand();
    if (BackButton()) screen = Screen::Start;

    const float width = std::min(740.f * s, size.x - 48.f * s), top = 78.f * s;
    ImGui::SetCursorScreenPos({0.f, top});
    // (the whole window's width: the wheel works beside the cards too)
    ImGui::BeginChild("##files", {size.x, size.y - top}, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    if (appearing) ImGui::SetScrollY(0.f);
    TouchPage();
    const float left = std::floor((size.x - width) * .5f), title = 27.f * s;
    Look::Text(ImGui::GetWindowDrawList(), Look::Bold, title, {left, ImGui::GetCursorScreenPos().y + 6.f * s}, Color(Clean::Text), "Your game files");
    ImGui::Dummy({1.f, 48.f * s});
    Cards card(left, width);

    // The game file: typed, or chosen with the file dialog
    const bool wrong = !l.game_note.empty();
    if (l.game != game_input_from) {
        game_input_from = l.game;
        std::snprintf(game_input.data(), game_input.size(), "%s", l.game.c_str());
    }
    card.Begin(l.can_browse, Icon::Box, "Your game",
               l.game.empty() ? "Not chosen yet" : wrong ? l.game_note : std::string("Super Mario 3D Land (") + dump_release_name(g_release) + ")",
               l.game.empty() ? TextDim : wrong ? Bad : Good);
    if (l.game.empty() && wrong && !l.pick_bad[0]) card.Say(l.game_note);
    if (card.Field("##game", "Super Mario 3D Land, a decrypted .3ds, .cci, .cxi or .zcci", game_input.data(), game_input.size())) {
        Act(Action::LauncherGame, 0, game_input.data());
    }
    // (the Android app's copies of what its picker chose: how far, then what came of it)
    const auto picked = [&](int which) {
        if (l.pick == which) card.Bar(l.pick_progress);
        else card.Say(l.pick_note[which - 1], l.pick_bad[which - 1] ? Bad : Good);
    };
    picked(1);
    if (l.can_browse && card.SideButton("##browse", l.game.empty() ? "Choose..." : "Change...", l.pick == 0 && l.code != Code::Building)) Act(Action::LauncherBrowse);
    card.End();

    // The native code: the game's code made from the game file, once
    static constexpr const char* states[] = {"Not built yet", "Ready", "Built by another version: build it again",
                                             "Building...", "The build failed", "Built from another release: build it again"};
    const bool usable = !l.game.empty() && !wrong;
    card.Begin(l.can_build, Icon::Wrench, "Native code", states[static_cast<int>(l.code)], l.code == Code::Ready ? Good : l.code == Code::Building ? Clean::Text : l.code == Code::Missing ? TextDim : Bad);
    card.Say(l.code_note);
    if (l.code == Code::Building) {
        card.Bar(l.progress);
        if (card.SideButton("##build", "Cancel")) Act(Action::LauncherCancel);
    } else if (l.can_build) {
#ifdef __ANDROID__
        card.Say("The game's code, made into native code from your game file, here on this device. Built once, in a few minutes, and again when a new "
                 "version needs it. You can use other apps meanwhile.");
        picked(2);
        if (l.code != Code::Ready && card.Button("##pc", "Choose one a PC built...", l.pick == 0)) Act(Action::LauncherBrowseCode);
#else
        card.Say("The game's code, made into native code from your game file. Built once, and again when a new version needs it.");
#endif
        if (card.SideButton("##build", l.code == Code::Missing ? "Build" : "Rebuild", usable && l.pick == 0)) Act(Action::LauncherBuild);
    } else {   // the Switch's comes from a PC (its Build for Android), and a phone's when the app has no build tools
#ifdef __SWITCH__
        if (l.code != Code::Ready) {
            card.Say("Build it on a PC: in 3DNewLand for Windows or Linux, choose the same game file and use Build for Android on this page (the Switch "
                     "runs the same code). Copy the recomp-android folder it makes (in its user/nl folder) to the SD card's switch/3dnewland/user/nl "
                     "folder, then start 3DNewLand again.");
        }
#else
        if (l.code != Code::Ready) {
            card.Say("Build it on a PC: in 3DNewLand for Windows or Linux, choose the same game file and use Build for Android on this page. Copy the "
                     "recomp-android folder it makes (in its user/nl folder) to this phone, into Download for example. Here, open it and tap Use this "
                     "folder.");
        }
        picked(2);
        if (l.code != Code::Ready && card.Button("##build", "Choose recomp-android...", l.pick == 0)) Act(Action::LauncherBrowseCode);
        // while the setup isn't done: the video that shows it, the PC's part and the phone's
        if ((l.code != Code::Ready || !usable) && card.Button("##guide", "How to install (video)")) Act(Action::LauncherAndroidGuide);
#endif
    }
    card.End();

    if (l.android_build && l.code != Code::Building) {   // the Android app's native code, built here for it
        card.Begin(true, Icon::Phone, "For a Switch or a phone");
        card.Say(l.android_note.empty() ? "The Android app builds its native code itself. For 3DNewLand on a Switch, or a phone that can't build it, this one "
                                          "does, from the same game file: a few minutes, then copied there."
                                        : l.android_note);
        if (card.SideButton("##android", "Build for Android", usable)) Act(Action::LauncherBuildAndroid);
        card.End();
    }

    // Saves from a 3DS (a Checkpoint or JKSM backup) or another emulator, in place of the ones here. The question's
    // buttons take the IDs of the two they replace, so a pad's focus stays on the first.
    if (l.saves == Saves::Confirm) {
        card.Begin(false, Icon::Save, "Saves", "Import the saves in " + l.saves_from + "?", Warn);
        card.Say(l.saves_detail);
        card.Say("They replace all three files here. The current ones are kept in user/nl/save-backups.");
        if (card.Button("##saves_a", "Import", true, Kind::Primary)) Act(Action::LauncherImportConfirm);
        if (card.Button("##saves_b", "Cancel")) Act(Action::LauncherImportCancel);
    } else {
        const bool searching = l.saves == Saves::Searching;
        card.Begin(false, Icon::Save, "Saves");
#if defined(__ANDROID__)
        card.Say("From a 3DS (a Checkpoint or JKSM backup) or another emulator (Azahar, Citra, Lime3DS): copy its save folder anywhere into the user folder "
                 "over USB, then Find saves.");
#elif defined(__SWITCH__)
        card.Say("From a 3DS (a Checkpoint or JKSM backup) or another emulator (Azahar, Citra, Lime3DS): copy its save folder anywhere into "
                 "switch/3dnewland/user on the SD card, then Find saves.");
#else
        card.Say(l.can_browse ? "From a 3DS (a Checkpoint or JKSM backup) or another emulator (Citra, Lime3DS, Azahar): choose the folder they are in."
                              : "From a 3DS or another emulator: copy its profile0, profile1 and profile2 folders into " + l.saves_folder + ".");
#endif
        card.Say(l.saves_note, l.saves == Saves::Done ? Good : l.saves == Saves::Failed ? Bad : TextDim);
#if defined(__ANDROID__) || defined(__SWITCH__)   // (no dialogs or folders to open: Find saves looks in the user folder)
        if (card.Button("##saves_a", "Find saves", !searching)) Act(Action::LauncherImportSaves);
#else
        if (l.can_browse && card.Button("##saves_a", "Import saves...", !searching)) Act(Action::LauncherImportSaves);
        if (card.Button("##saves_b", "Open the saves folder", !searching)) Act(Action::LauncherSavesFolder);
#endif
    }
    card.End();

    // Super Mario 3D World's letters, numbers, stars and faces for the HUD, from the player's copy of it
    {
        const bool nx = l.worlds & 1 << 1, wiiu = l.worlds & 1 << 2;
        card.Begin(false, Icon::Star, "HUD from Super Mario 3D World",
                   nx && wiiu ? "Added, from the Switch and the Wii U version" : nx ? "Added, from the Switch version" : wiiu ? "Added, from the Wii U version" : "Not added",
                   nx || wiiu ? Good : TextDim);
#if defined(__ANDROID__) || defined(__SWITCH__)
        card.Say("The HUD's letters, numbers, stars and faces as Super Mario 3D World has them. Add them in 3DNewLand on a PC from your own copy of that game, "
                 "then copy the 3d-world folder it makes (in its user/nl folder) into user/nl here.");
#else
        card.Say("The HUD's letters, numbers, stars and faces as Super Mario 3D World has them, from your own copy of that game. Choose for each part in "
                 "Settings, HUD.");
        if (!nx || !wiiu) {
            card.Say(nx     ? "The Wii U version can be added too: a .wua file, a .7z or .zip with it, or its extracted folder (with content in it)."
                     : wiiu ? "The Switch version can be added too: the folder with its extracted files (with romfs in it)."
                            : "Wii U: a .wua file, a .7z or .zip with it, or its extracted folder (with content in it). Switch (+ Bowser's Fury): the folder with "
                              "its extracted files (with romfs in it), or a port's that has them.");
        }
#endif
        card.Say(l.world_note, l.world_bad ? Bad : l.world_working ? Clean::Text : Good);
        // (the card's other buttons go away once pressed: a pad's cursor moves to its first, which is always there)
        static bool to_first = false;
        const bool move = std::exchange(to_first, false) && ImGui::GetCurrentContext()->NavCursorVisible;
        const auto first = [&](const char* label) {
            const bool hit = card.Button("##world_a", label);
            if (move) Focus(ImGui::GetItemID());
            return hit;
        };
        const auto other = [&](const char* id, const char* label) { return card.Button(id, label) && (to_first = true); };
        if (l.world_working) {
            card.Bar(-1.f);
            if (first("Cancel")) Act(Action::LauncherWorldCancel);
        } else {
            if (l.can_browse && first("Choose a file...")) Act(Action::LauncherWorldFile);
            if (l.can_browse && other("##world_b", "Choose a folder...")) Act(Action::LauncherWorldFolder);
            if (nx && other("##world_c", wiiu ? "Remove the Switch's" : "Remove")) Act(Action::LauncherWorldRemove, 0, "switch");
            if (wiiu && other("##world_d", nx ? "Remove the Wii U's" : "Remove")) Act(Action::LauncherWorldRemove, 0, "wiiu");
        }
        card.End();
    }

#ifndef __ANDROID__
    if ((l.can_browse || !l.keep_folder.empty()) && l.sync == Sync::Off) {   // (#38; the save server does the same)
        if (l.keep_confirm) {
            card.Begin(false, Icon::Folder, "Where the saves are kept", l.keep_detail, Warn);
            card.Say("Use them to go on from there. This computer's own stay in the user folder.");
            if (card.Button("##keep_a", "Use those saves", true, Kind::Primary)) Act(Action::LauncherKeepConfirm);
            if (card.Button("##keep_b", "Cancel")) Act(Action::LauncherKeepCancel);
        } else {
            card.Begin(false, Icon::Folder, "Where the saves are kept", l.keep_folder.empty() ? "In the user folder" : l.keep_folder, l.keep_lost ? Bad : Clean::Text);
            if (l.keep_lost) {
                card.Say("This folder isn't there now, so the game waits: without it, it would start a new save. Connect the drive or let the folder sync, or "
                         "choose another.", Bad);
            }
            card.Say("To go on from the same saves on several computers: choose, on each, a folder that Dropbox, Google Drive, OneDrive or Syncthing keeps the "
                     "same on all of them. Quit the game and let it finish syncing before you play on another one.");
            card.Say(l.keep_note, l.keep_bad ? Bad : Good);
            const bool free = l.saves != Saves::Searching;
            if (l.can_browse && card.Button("##keep_a", l.keep_folder.empty() ? "Choose another folder..." : "Choose another...", free)) Act(Action::LauncherKeepSaves);
            if (!l.keep_folder.empty() && card.Button("##keep_b", "Back to the user folder", free)) Act(Action::LauncherKeepBack);
        }
        card.End();
    }
#endif

    // Save sync with the player's own save server: what it did last and, when this device and another both changed the
    // save, its two answers, each asked again before it is done (menu_settings.cpp SyncRows is the game's)
    if (l.sync != Sync::Conflict) sync_confirm = 0;
    if (l.sync != Sync::Off) {
        card.Begin(false, Icon::Cloud, "Save sync", l.sync_text,
                   l.sync == Sync::Synced ? Good : l.sync == Sync::Conflict || l.sync == Sync::Failed ? Bad : l.sync == Sync::Offline ? Warn : Clean::Text);
        if (l.sync == Sync::Offline || l.sync == Sync::Failed) {
            if (card.Button("##sync_a", "Try again")) Act(Action::LauncherSyncRetry);
        } else if (l.sync == Sync::Conflict) {
            card.Say("This device's save: changed " + (l.sync_local_when.empty() ? std::string("since the last sync") : l.sync_local_when) + ".");
            card.Say("The server's: " + l.sync_server + ".");
            if (sync_confirm == 0) {
                if (card.Button("##sync_a", "Keep this device's save")) sync_confirm = 1;
                if (card.Button("##sync_b", "Use the server's save")) sync_confirm = 2;
            } else {
                const bool keep = sync_confirm == 1;
                card.Say(keep ? "It goes to the server as the newest; the other stays in the server's history."
                              : "This device's is replaced (a copy is kept in user/save-sync/backups).", Warn);
                const auto yes = [&] {
                    if (!card.Button(keep ? "##sync_a" : "##sync_b", keep ? "Yes, keep this device's" : "Yes, use the server's", true, Kind::Primary)) return;
                    Act(keep ? Action::LauncherSyncKeep : Action::LauncherSyncUseServer);
                    sync_confirm = 0;
                };
                const auto no = [&] {
                    if (card.Button(keep ? "##sync_b" : "##sync_a", "Cancel")) sync_confirm = 0;
                };
                if (keep) yes(), no();
                else no(), yes();
            }
        }
        card.End();
    }

    if (l.gpu_driver_option) {   // the Android app on an Adreno GPU: the system's Vulkan driver or one the player installed
        card.Begin(false, Icon::Chip, "GPU driver");
        card.Say("For the game: a driver package (.zip) made for emulators like Azahar and Eden, such as Mesa's Turnip. If the game closes or draws wrongly with "
                 "it, choose System driver.");
        card.Say(l.gpu_driver_note, l.gpu_driver_bad ? Bad : Good);
        const auto driver = [&](const std::string& id, const std::string& name) {
            const bool on = id == l.gpu_driver;
            if (card.Button(("##gpu_" + id).c_str(), name.c_str(), true, on ? Kind::Secondary : Kind::Ghost, on ? Icon::Check : Icon::None) && !on) {
                Act(Action::LauncherGpuDriver, 0, id);
            }
            card.Row();
        };
        driver({}, "System driver");
        for (const auto& d : l.gpu_drivers) driver(d.first, d.second);
        if (card.Button("##gpuinstall", "Install a driver...")) Act(Action::LauncherGpuDriverInstall);
        if (!l.gpu_driver.empty() && card.Button("##gpuremove", "Remove it")) Act(Action::LauncherGpuDriverRemove, 0, l.gpu_driver);
        card.End();
    }

    if (l.place_option) {   // the Android app: the user folder on the phone's storage or the SD card, and a move between them (#39)
        card.Begin(false, Icon::Folder, "User folder", l.place_on_sd ? "On the SD card" : "On the phone's storage", Clean::Text);
        if (l.place == Place::Confirm) {
            card.Say(l.place_note, Warn);
            if (card.Button("##place_a", "Move", true, Kind::Primary)) Act(Action::LauncherPlaceConfirm);
            if (card.Button("##place_b", "Cancel")) Act(Action::LauncherPlaceCancel);
        } else if (l.place == Place::Moving) {
            card.Bar(l.place_progress);
            card.Say(l.place_note);
        } else {
            if (!l.place_note.empty()) card.Say(l.place_note, l.place_bad ? Bad : Good);
            else if (!l.place_on_sd && !l.place_sd) card.Say("No SD card was found.");
            card.Say("Uninstalling the app deletes the user folder, on the SD card too: keep a copy of your saves.");
            if (card.Button("##place_a", l.place_on_sd ? "Move to the phone's storage" : "Move to the SD card", l.place_on_sd || l.place_sd)) {
                Act(Action::LauncherPlaceMove);
            }
        }
        card.End();
    }
#if !defined(__ANDROID__) && !defined(__SWITCH__)
    card.Begin(true, Icon::Folder, "User folder", l.folder, TextDim);
    card.Say("Your saves, settings, mods, texture packs and logs.");
    if (card.SideButton("##folder", "Open")) Act(Action::LauncherFolder);
    card.End();
#endif

    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const std::string words = l.version + ": the game's code runs as native code built from your own dump, on a small 3DS runtime of its own. Nothing of the game "
                                              "comes with this program." + (l.updates_by_recomplauncher ? " RecompLauncher keeps it up to date." : "");
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float high = Centered(draw, Look::Regular, 15.f * s, size.x * .5f, at.y + 6.f * s, Color(TextFaint), words.c_str(), width - 40.f * s);
        ImGui::Dummy({1.f, high + 24.f * s});
    }
    FocusFirst(card.First());
    ImGui::EndChild();
    if (GoesBack()) screen = Screen::Start;
}

void Overlay::DrawStart(Edit& m, bool appearing) {
    Clean::Apply(ImGui::GetStyle(), s);
    const ImGuiIO& io = ImGui::GetIO();
    // It fades in (0.12 s) over the start screen's own back
    static float shown_for = 1.f;
    shown_for = appearing ? 0.f : shown_for + io.DeltaTime;
    ImGui::GetBackgroundDrawList()->AddRectFilled({0.f, 0.f}, io.DisplaySize, Color(Clean::Back));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(shown_for / .12f, .05f, 1.f));
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushFont(Look::Font(Look::SemiBold, 16.f * s));
    ImGui::Begin("##start", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoScrollWithMouse);
    switch (screen) {
    case Screen::Files: StartFiles(m, appearing); break;
    case Screen::Update: StartUpdate(m, appearing); break;
    default: StartHome(m, appearing); break;
    }
    if (const ImGuiContext& g = *ImGui::GetCurrentContext(); g.NavCursorVisible && !g.NavIdIsAlive && g.ActiveId == 0 && hold_focus <= 0) hold_focus = 4;   // (its button is gone)
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar();
}

} // namespace NL
