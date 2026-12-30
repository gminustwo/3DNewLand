// Copyright 2026 3DNewLand
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

// The settings (menu_look.h, menu_rows.h): the tabs along the top and their pages, over the game (F1, Back + Start) and
// on the start screen (menu_start.cpp).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <imgui.h>
#include <imgui_internal.h>
#include "nl/button_glyphs.h"
#include "nl/coop_net.h"
#include "nl/frame_rate.h"
#include "nl/menu_look.h"
#include "nl/menu_rows.h"
#include "nl/overlay.h"
#include "nl/presentation.h"

extern "C" void dsp_levels(float peak[2], float rms[2]);   // the sound going out since the last look (native/runtime/dsp.c)

namespace NL {
namespace {

using Rows::Tone;
using Kind = OverlayAction::Kind;

const PlayerSettings Standard;   // (what a new player has: a value that differs is yellow)

double Now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

/// A video preset's internal resolution, within what the menu offers.
int PresetResolution(const VideoPreset& preset, const EmulatorSettings& e) {
    return std::clamp(preset.resolution, 1, std::max(e.max_resolution, 1));
}

/// The video preset (VideoPresets) the Display tab's settings make, or -1: Custom.
int VideoPresetOf(const PlayerSettings& p, const EmulatorSettings& e) {
    for (std::size_t i = 0; i < VideoPresets.size(); ++i) {
        const auto& preset = VideoPresets[i];
        const bool rate = preset.frame_rate <= 30 ? p.frame_rate == preset.frame_rate
                                                  : p.frame_rate >= preset.frame_rate;
        // power-saving waits count only for the preset that turns them on (Minimum); the others leave them
        if (rate && e.resolution == PresetResolution(preset, e) &&
            (!e.aniso_option || e.aniso == preset.aniso) &&
            (!e.performance_options ||
             (e.fsr == preset.fsr && p.wide_culling != preset.only_3ds_view &&
              (!preset.power_saving || e.power_saving)))) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void ApplyVideoPreset(const VideoPreset& preset, PlayerSettings& p, EmulatorSettings& e) {
    e.resolution = PresetResolution(preset, e);
    if (e.aniso_option) {
        e.aniso = preset.aniso;
    }
    if (e.performance_options) {
        e.fsr = preset.fsr;
        p.wide_culling = !preset.only_3ds_view;
        e.power_saving = e.power_saving || preset.power_saving;
    }
    if (preset.frame_rate <= 30 || p.frame_rate < preset.frame_rate) {
        p.frame_rate = preset.frame_rate;
    }
}

/// What a video preset sets, for the Video preset row's explanation.
std::string VideoPresetNote(const VideoPreset& preset, const EmulatorSettings& e) {
    std::string note = std::string(ResolutionNames[PresetResolution(preset, e)]) + " internal resolution";
    if (e.aniso_option) {
        const auto aniso = std::find(AnisoChoices.begin(), AnisoChoices.end(), preset.aniso);
        note += preset.aniso > 1 ? std::string(", ") + AnisoNames[aniso - AnisoChoices.begin()] +
                                       " anisotropic filtering"
                                 : ", no anisotropic filtering";
    }
    if (e.performance_options) {
        note += preset.fsr ? ", FSR 1 upscaling" : ", linear upscaling";
    }
    note += ", " + std::to_string(preset.frame_rate) + " FPS (a faster rate you chose stays)";
    if (e.performance_options && preset.only_3ds_view) {
        note += "; only the 3DS's view drawn";
    }
    if (preset.power_saving) note += "; power-saving waits";
    return note + ".";
}

/// The buttons of the device in use, as Look::ButtonCap draws them
std::string Button(const char* token) {
    return ButtonGlyphs::Keys(token);
}
void TabButtons(std::string* left, std::string* right) {
    const std::string both = Button("{Tabs}");
    const std::size_t mid = both.find(" / ");
    *left = both.substr(0, mid);
    *right = mid == std::string::npos ? std::string{} : both.substr(mid + 3);
}

/// A gamepad combo's capture (Quick save, Quick load) counting down to when it takes what is held. `until` is on the
/// host's clock (steady_clock, seconds).
int ComboSeconds(double until) {
    return std::max(0, static_cast<int>(std::ceil(until - Now())));
}

/// Whose pictures the HUD has: the game's own, or Super Mario 3D World's from the player's copy (nl/world_hud.h)
void HudPictures(std::array<int, 4>& from, bool& changed) {
    Rows::Section("From Super Mario 3D World");
    const int have = Presentation::hud_worlds.load(std::memory_order_relaxed);
    if (!have) {
        Rows::Words("The letters, the numbers, the stars and Mario's and Luigi's faces can be Super Mario 3D World's, from your own copy of it (Switch or "
                    "Wii U). Add it on the start screen: Game files.");
        return;
    }
    static constexpr const char* one[] = {"3D Land", "3D World"};
    static constexpr const char* both[] = {"3D Land", "3D World (Switch)", "3D World (Wii U)"};
    static constexpr struct { const char *name, *explained; } parts[] = {
        {"Text", "The letters of the game's titles, menus and messages. Those 3D World doesn't have stay 3D Land's, and so do the buttons."},
        {"Numbers, coin and clock", "The coins, the time and the lives in a course, with 3D World's coin, clock and crown."},
        {"Star Medals", "3D World has no Star Medals: its Green Stars take their place, dotted while not found yet."},
        {"Mario's and Luigi's faces", "The faces beside the lives and in the menus."},
    };
    for (std::size_t i = 0; i < from.size(); ++i) {
        const bool two = have == (1 << 1 | 1 << 2);
        int now = two ? from[i] : from[i] != 0;
        if (Rows::Choice(parts[i].name, &now, two ? both : one, two ? 3 : 2, 1, parts[i].explained)) {
            from[i] = two || !now ? now : have == 1 << 2 ? 2 : 1;
            changed = true;
        }
    }
}

/// The HUD tab's grid (#19; from A Link Between Screens, where the user had it made): the view in small, with its corners
/// and the middles of its top and bottom edges, each holding the HUD's pieces placed there, a button each, and a Hidden
/// tray under it. A piece is picked up (its button), then put down where it goes (any place; the tray leaves it out);
/// pieces in one place stack from its edge in HudPiece order. With a pad: the D-pad moves between them, A picks up and
/// puts down, B puts it back. Returns whether a place changed.
bool HudGrid(std::array<int, 6>& place) {
    using namespace Look;
    static constexpr std::array<const char*, 6> names{"Coins", "Stored item", "Time", "Course", "Star Medals", "Lives"};
    static constexpr const char* explained =
        "Choose a piece, then the place it goes; Hidden leaves it out. Pieces in one place stack from the edge. The "
        "stored item still drops with its button while it's hidden, and the time still runs.";
    constexpr int pieces = static_cast<int>(names.size());
    static int moving = -1;      // the piece picked up (-1: none)
    static int focus_next = -9;  // the button to focus as the grid next draws: a place (0-5), the tray (-1), a piece (10 + i)
    static int drawn = -1;       // the frame it last drew: a piece still picked up as the tab was left is put back
    if (drawn != ImGui::GetFrameCount() - 1) moving = -1, focus_next = -9;
    drawn = ImGui::GetFrameCount();
    bool changed = false;
    if (moving >= 0) {
        Rows::KeepBack();   // (B, Esc: the piece back where it was, the menu stays)
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            focus_next = 10 + moving;
            moving = -1;
        }
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float w;
    const ImVec2 at = Rows::Place(&w);
    const float h = std::round(w * 9.f / 19.f), line = std::max(1.f, 1.3f * k), round = 7.f * k;
    draw->AddRectFilled(at, {at.x + w, at.y + h}, Color(RowValue), round);
    draw->AddRect(at, {at.x + w, at.y + h}, Color(Line), round, 0, line);
    const auto middle = [&](float px, const ImVec4& color, const char* text) {
        const ImVec2 z = Measure(Bold, px, text);
        Look::Text(draw, Bold, px, {at.x + (w - z.x) * .5f, at.y + (h - z.y) * .5f}, Color(color), text);
    };
    middle(20.f * k, moving >= 0 ? Yellow : Dim, moving >= 0 ? "Where does it go?" : "The view");
    const float pad = std::round(8.f * k), cw = (w - pad * 4.f) / 3.f, ch = std::round(h * .41f);
    const float gap = std::round(4.f * k), chip = std::min(27.f * k, (ch - 5.f * gap) / 4.f);
    const auto cell = [&](int c) {
        const ImVec2 a{at.x + pad + static_cast<float>(c % 3) * (cw + pad), c < 3 ? at.y + pad : at.y + h - pad - ch};
        return ImRect(a, {a.x + cw, a.y + ch});
    };
    // an invisible button whose cursor is drawn here: 0 nothing, 1 the cursor or the mouse on it, 2 chosen
    const auto button = [&](int id, const ImRect& r, int focus) {
        ImGui::SetCursorScreenPos(r.Min);
        ImGui::PushID(id);
        ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4{});
        const bool hit = ImGui::InvisibleButton("##hud", r.GetSize(), ImGuiButtonFlags_EnableNav);
        ImGui::PopStyleColor();
        // (the focus moved on to the button that now does what comes next)
        if (focus_next == focus) { ImGui::FocusItem(); focus_next = -9; }
        const bool cursor = ImGui::GetCurrentContext()->NavCursorVisible;
        const bool on = ImGui::IsItemFocused() && cursor, over = ImGui::IsItemHovered();
        Rows::Explain("Where the HUD goes", explained, on, over);
        ImGui::PopID();
        return hit ? 2 : on || (over && !cursor) ? 1 : 0;
    };
    // a piece's button (or, while one is picked up, its label), in its place
    const auto piece = [&](int i, ImVec2 pos, float width) {
        const ImRect r(pos, {pos.x + width, pos.y + chip});
        int state = 0;
        if (moving < 0) {
            state = button(100 + i, r, 10 + i);
            if (state == 2) {
                moving = i;
                focus_next = place[static_cast<std::size_t>(i)];
            }
        }
        const bool lit = state || i == moving;
        draw->AddRectFilled(r.Min, r.Max, Color(lit ? Red : Look::Row), 5.f * k);
        draw->AddRect(r.Min, r.Max, Color(lit ? Yellow : Line), 5.f * k, 0, lit ? 2.f * k : line);
        float px = 18.f * k;
        const std::string text = Shrink(Bold, &px, 11.f * k, names[static_cast<std::size_t>(i)], width - 10.f * k);
        const ImVec2 z = Measure(Bold, px, text.c_str());
        Look::Text(draw, Bold, px, {(r.Min.x + r.Max.x - z.x) * .5f, (r.Min.y + r.Max.y - z.y) * .5f}, Color(White), text.c_str());
    };
    // a place (or the tray, -1) while a piece is picked up: a button that puts it there
    const auto target = [&](int to, const ImRect& r) {
        const int state = button(200 + to, r, to);
        if (state == 2) {
            changed |= place[static_cast<std::size_t>(moving)] != to;
            place[static_cast<std::size_t>(moving)] = to;
            focus_next = 10 + moving;
            moving = -1;
        }
        draw->AddRectFilled(r.Min, r.Max, Color(Yellow, state ? .35f : .08f), 5.f * k);
        draw->AddRect(r.Min, r.Max, Color(state ? White : Yellow, state ? 1.f : .6f), 5.f * k, 0, state ? 2.5f * k : line);
    };
    const bool picked = moving >= 0;
    for (int c = 0; c < 6; c++) {
        const ImRect r = cell(c);
        if (picked) target(c, r);
        else draw->AddRect(r.Min, r.Max, Color(Line, .5f), 5.f * k, 0, 1.f);
        // its pieces, stacked from the view's edge (the top's down, the bottom's up)
        int n = 0;
        for (int i = 0; i < pieces; i++) {
            if (place[static_cast<std::size_t>(i)] != c) continue;
            const float y = c < 3 ? r.Min.y + gap + static_cast<float>(n) * (chip + gap)
                                  : r.Max.y - gap - chip - static_cast<float>(n) * (chip + gap);
            piece(i, {r.Min.x + gap, y}, cw - 2.f * gap);
            n++;
        }
    }
    // the tray: the pieces left out
    const float tray_h = chip + 2.f * gap, tray_y = at.y + h + pad, px = 20.f * k;
    const ImVec2 label = Measure(Bold, px, "Hidden");
    Look::Text(draw, Bold, px, {at.x + 4.f * k, tray_y + (tray_h - label.y) * .5f}, Color(Dim), "Hidden");
    const ImRect tray({at.x + label.x + 16.f * k, tray_y}, {at.x + w, tray_y + tray_h});
    if (picked) target(-1, tray);
    else draw->AddRect(tray.Min, tray.Max, Color(Line, .5f), 5.f * k, 0, 1.f);
    const float tw = (tray.GetWidth() - gap * static_cast<float>(pieces + 1)) / static_cast<float>(pieces);
    float x = tray.Min.x + gap;
    for (int i = 0; i < pieces; i++) {
        if (place[static_cast<std::size_t>(i)] != -1) continue;
        piece(i, {x, tray.Min.y + gap}, tw);
        x += tw + gap;
    }
    Rows::Placed(tray.Max.y - at.y);
    return changed;
}

} // namespace

/// "Restart the game" where a setting waits for it, with a row that does it
void Overlay::RestartRow(const char* why) {
    Rows::Words(why, Tone::Good);
    Rows::Indent(1);
    if (Rows::Action((std::string("Restart now##") + why).c_str(), {}, "Starts the game again. What you haven't saved in the game, or with Quick save, is lost.")) {
        Act(Kind::Restart);
        SetVisible(false);
    }
    Rows::Indent(-1);
}

/// Under the Volume row, while the game runs: what its sound is doing now, as Polterscreen's menu shows it. The left and
/// right channels as heard (after the volume), each a bar to its loudness (RMS: up at once, down at 1.5 of the scale a
/// second) with a mark at its loudest of the last 1.5 s, from -48 dB at the left to 0 at the right, red
/// from -6 dB.
static void VolumeMeter() {
    static float level[2], hold[2], held[2];
    float peak[2], rms[2];
    dsp_levels(peak, rms);
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.f, .1f);
    const auto scale = [](float v) { return v > 1e-5f ? std::clamp(1.f + 20.f * std::log10(v) / 48.f, 0.f, 1.f) : 0.f; };
    for (int c = 0; c < 2; c++) {
        const float r = scale(rms[c]), p = scale(peak[c]);
        level[c] = r >= level[c] ? r : std::max(r, level[c] - dt * 1.5f);
        if (p >= hold[c]) { hold[c] = p; held[c] = 1.5f; }
        else if ((held[c] -= dt) <= 0.f) hold[c] = std::max(p, hold[c] - dt * .8f);
    }
    Rows::Levels(level, hold, 1.f - 6.f / 48.f);
}

void Overlay::PageGame(Edit& m) {
    PlayerSettings& p = m.player;
    const LauncherSnapshot& l = m.launcher;
    if (!l.active) {
        if (Rows::Action("Resume", {}, "Back to the game.")) SetVisible(false);
        const auto quick = [&](const char* label, Kind kind, int i, const char* what) {
            const std::string& combo = m.controls.combos[i];
            const std::string text = std::string(what) + " On the keyboard it's " + (i ? "F8" : "F5") + ", on a gamepad " +
                                     (combo.empty() ? "nothing yet" : combo) + ": the Controls page's Shortcuts change that.";
            if (Rows::Action(label, combo, text.c_str())) {
                Act(kind);
                SetVisible(false);
            }
        };
        Rows::BeginDisabled(!m.emulator.quick_saves);
        quick("Quick save", Kind::QuickSave, 0, "Keeps the game exactly as it is now, in place of the last quick save.");
        quick("Quick load", Kind::QuickLoad, 1, "Goes back to the last quick save.");
        Rows::EndDisabled();
        if (Rows::Action("Restart", {}, "Starts the game again, from its title.")) {
            Act(Kind::Restart);
            SetVisible(false);
        }
        if (l.quit_to_launcher &&   // started by a launcher's process: Quit ends the program, this goes back to it
            Rows::Action("Quit to the start screen", {}, "Ends the game and opens the start screen: your game files, saves and updates are there.")) {
            Act(Kind::QuitToLauncher);
            SetVisible(false);
        }
        if (Rows::Action("Quit", {}, "Ends the game and closes 3DNewLand.")) Act(Kind::Quit);
        SyncRows(l);
    }
    Rows::Section(l.active ? "The game" : "Settings");
    if (l.active) {
        // The game reads the language when it starts: on the start screen only
        const auto languages = LanguagesOf(g_release);   // (the game file's release: the launcher's CheckGame, dump.h)
        std::array<const char*, 16> names{};
        int language = 0, standard = 0;
        const int count = static_cast<int>(std::min(languages.size(), names.size()));
        const int playing = LanguageFor(g_release, p.language);
        for (int i = 0; i < count; ++i) {
            names[static_cast<std::size_t>(i)] = languages[static_cast<std::size_t>(i)].name;
            if (languages[static_cast<std::size_t>(i)].value == playing) language = i;
            if (languages[static_cast<std::size_t>(i)].value == LanguageFor(g_release, -1)) standard = i;
        }
        if (Rows::Choice("Language", &language, names.data(), count, standard,
                         count > 1 ? "The game's text." : "The game's text: this release of the game has no other.")) {
            p.language = languages[static_cast<std::size_t>(language)].value;
            m.player_changed = true;
        }
    }
    m.emulator_changed |= Rows::Number("Volume", &m.emulator.volume, 0, 100, 5, 100, "%d%%", "The game's music and sounds.");
    if (!l.active) VolumeMeter();
    // 3dnewland's 3DS mode (PlayerSettings::original_3ds): on the start screen its setting, in the game what the game
    // started with (Presentation::original)
    m.player_changed |= Rows::Switch("3DS mode", &p.original_3ds, false,
                                     "The game as the 3DS shows it: both screens, the top one above the touch screen, in the 3DS's 5:3 "
                                     "view, with the game's own HUD and menus on the touch screen: the mouse (or a touch screen) is the "
                                     "stylus. Your video and texture settings still apply; widescreen, 4:3 mode and the HUD page wait "
                                     "while it's on.");
    if (!l.active && p.original_3ds != Presentation::original.load(std::memory_order_relaxed)) {
        RestartRow(p.original_3ds ? "Restart the game to play in 3DS mode." : "Restart the game to leave 3DS mode.");
    }
#if !defined(__ANDROID__) && !defined(__SWITCH__)   // (the Switch's game cannot go back to the start screen)
    if (l.active) {
        std::string explained = "From the next start, 3DNewLand goes straight into the game. Quit to the start screen in the game's menu "
                                "comes back here; so does an update waiting, or the game failing to start or crashing.";
        if (!l.direct.empty()) explained += "\n\nTo do that only now and then, start " + l.direct + " in the program's folder.";
        m.player_changed |= Rows::Switch("Skip the start screen", &p.skip_launcher, false, explained.c_str());
    }
#endif
#ifndef __ANDROID__
    // Discord Rich Presence (runtime/nl/discord.cpp), on and off at once
    m.player_changed |= Rows::Switch("Discord Rich Presence", &p.discord_presence, true,
                                     "Your Discord profile shows that you're playing, the course or world map you're on and your Star "
                                     "Medals. It needs the Discord app open on this computer.");
#endif
    if (!l.discord.empty() &&   // the project's Discord server
        Rows::Action("Join the Mario Recomps Discord", {}, "Opens the invite in your browser: chat and news. Bug reports go on GitHub Issues, "
                                                           "from the Report page.")) {
        Act(Kind::LauncherDiscord);
    }
}

// Two players on this computer, or online with a friend (runtime/nl/coop.cpp, coop_net.c)
void Overlay::PageCoop(Edit& m) {
    PlayerSettings& p = m.player;
    CoopNetStatus net;
    coop_net_status(&net);
    const bool online = net.phase != NET_OFF;
    Rows::Section("On this computer");
    Rows::BeginDisabled(online);
    m.player_changed |= Rows::Switch("Two players here", &p.two_players, false,
                                     "Mario and Luigi play the courses together, from the next course you enter. The second player has the "
                                     "second controller; with one controller, the second player has it and the first one the keyboard.\n\n"
                                     "Who falls, or is left behind, floats in a bubble beside the other: jump to come back. Hold L and R "
                                     "together to go into a bubble yourself, for a hard jump or to catch up; that costs no life. The course "
                                     "starts again only when both are out. The picture is 16:9 with two players.");
    m.player_changed |= Rows::Switch("Power-ups for both", &p.share_items, true,
                                     "A power-up one brother takes is the other's too, unless he already has one of his own. Off: only who "
                                     "takes it has it. Online, the host's choice counts for both of you.");
    m.player_changed |= Rows::Switch("Bounce off each other", &p.coop_bounce, true,
                                     "Landing on the other brother's head bounces you off it, higher with the jump button held. Off: you fall "
                                     "through each other. Online, the host's choice counts for both of you.");
    Rows::EndDisabled();
    Rows::Section("Online");
    if (!net.available) {
        Rows::Info("Online", "Not in this build", "This copy of 3DNewLand was built without online play.");
        return;
    }
    const auto name_row = [&] {
        char name[33];
        std::snprintf(name, sizeof name, "%s", p.online_name.c_str());
        if (Rows::Text("Your name", name, sizeof name, "Player", "Your friend sees your room under this name, and so does the public list.") && p.online_name != name) {
            p.online_name = name;
            m.player_changed = true;
        }
    };
    const auto public_row = [&] {
        m.player_changed |= Rows::Switch("In the public list", &p.online_public, false,
                                         "On: anyone with the same version of 3DNewLand sees the rooms you host under your name, and can "
                                         "join them without the code. Off: only a friend you give the code to can join.");
    };
    if (m.launcher.active) {
        Rows::Words("With a friend, by a room code or the public list. Start the game, then open this page in its menu (F1, or Back + "
                    "Start) to host a game or join one.");
        name_row();
        public_row();
    } else if (!online) {
        name_row();
        public_row();
        if (Rows::Action("Host: a friend joins my game", {}, "You are player 1. Your friend joins wherever you are, and plays the courses with "
                                                             "you from the next one you enter. You get a room code to give them.")) {
            coop_net_host();
        }
        static char code[16];
        Rows::Text("Friend's room code", code, sizeof code, "six letters and digits", "The code your friend's copy shows when they host a game.",
                   1, ImGuiInputTextFlags_CharsUppercase);
        const char* const joining = "You are player 2. Your own game waits, with your place in it and your saves as they are, and comes back when "
                                    "you leave.";
        Rows::BeginDisabled(std::strlen(code) < 6);
        if (Rows::Action("Join my friend's game", {}, joining)) coop_net_join(code);
        Rows::EndDisabled();
        if (net.seeking) {
            if (Rows::Action("Looking for a public room...###anyroom", "Cancel", "Joins the first room it finds. Choose to stop looking.")) coop_net_leave();
        } else if (Rows::Action("Join any public room###anyroom", {}, joining)) {
            coop_net_join_any();
        }
        if (net.text[0]) Rows::Words(net.text, Tone::Warn);
        Rows::Section("Public rooms");
        CoopNetRoom rooms[20];
        const int found = coop_net_rooms(rooms, 20);
        if (!found) Rows::Words("None right now. Rooms of the same version of 3DNewLand, with the same release of the game and the same game mods, show here.");
        for (int i = 0; i < found; ++i) {
            char label[80], players[32];
            std::snprintf(label, sizeof label, "%s's room###room%d", rooms[i].name, i);
            std::snprintf(players, sizeof players, "%d of %d players", rooms[i].players, rooms[i].max);
            Rows::BeginDisabled(rooms[i].players >= rooms[i].max);
            if (Rows::Action(label, players, joining)) coop_net_join(rooms[i].code);
            Rows::EndDisabled();
        }
    } else {
        if (net.host && net.code[0]) {
            Rows::Info("Your room code", net.code, "Give it to your friend: they type it on this page of their own copy, the same version as yours.");
        }
        if (net.phase == NET_PLAYING) {
            Rows::Info("Playing", net.host ? "Player 1 (the host)" : "Player 2",
                       net.host ? "The maps and menus are yours; your friend can pause too. Save states wait until the session ends."
                                : "The maps and menus are your friend's; you can pause too. Save states wait until the session ends.");
            char line[48];
            std::snprintf(line, sizeof line, "%s, %d ms", net.relayed ? "Private relay" : "Direct", net.ping_ms);
            Rows::Info("Connection", line, "How your two copies reach each other, and how long a message takes there and back.");
        } else if (net.phase == NET_SENDING && net.progress > 0.f) {
            Rows::Progress(net.host ? "Sending the game" : "Receiving the game", net.progress, std::to_string(static_cast<int>(net.progress * 100.f)) + "%",
                           "Player 2 plays on with the host's game as it is now.");
        } else {
            Rows::Words(net.text[0] ? net.text : "...");
        }
        if (Rows::Action(net.phase == NET_PLAYING ? "Leave the session###leave" : "Cancel###leave", {},
                         net.host ? "Your game goes on, alone." : "Your own game comes back as it was.")) {
            coop_net_leave();
        }
    }
    Rows::BeginDisabled(online);
    bool relay_only = !p.online_direct;
    if (Rows::Switch("Private relay only", &relay_only, true,
                     "On: everything goes through the relay, and neither of you can see the other's internet address. Off: straight to "
                     "each other when that works, which can be a little quicker. Both of you need the same setting.")) {
        p.online_direct = !relay_only;
        m.player_changed = true;
    }
    Rows::EndDisabled();
}

void Overlay::PageDisplay(Edit& m) {
    PlayerSettings& p = m.player;
    EmulatorSettings& e = m.emulator;
    const LauncherSnapshot& l = m.launcher;
    // (3DS mode sets the rows about the view's shape: they wait while it is on)
    const bool original = l.active ? p.original_3ds : Presentation::original.load(std::memory_order_relaxed);
    const auto on_off = [&](const char* label, bool& value, bool standard, const char* explained) {
        const bool changed = Rows::Switch(label, &value, standard, explained);
        m.player_changed |= changed;
        return changed;
    };

    Rows::Section("Picture");
    if (e.deck_preset) {
        // msr2ds measured on a Steam Deck OLED (2026-11-03, Samus Returns): 3x, the Deck's own 720p, left 40% of the GPU
        // spare at 60 FPS; Super Mario 3D Land on a Deck is not measured yet.
        const bool in_use = e.resolution == 3 && e.vsync && p.frame_rate == 60;
        if (Rows::Action("Set up for Steam Deck", in_use ? "In use" : "",
                         "3x internal resolution (the Deck's 720p), 60 FPS and V-Sync. For even frames, set the Deck's refresh rate to "
                         "60 Hz (Quick Access menu, Performance).")) {
            e.resolution = 3;
            e.vsync = true;
            p.frame_rate = 60;
            m.emulator_changed = m.player_changed = true;
        }
    }
    {   // Minimum, Medium, High, Ultra, or Custom: the player's own values, brought back once a preset replaced them
        std::array<const char*, VideoPresets.size() + 1> names{};
        for (std::size_t i = 0; i < VideoPresets.size(); ++i) names[i] = VideoPresets[i].name;
        constexpr int custom = static_cast<int>(VideoPresets.size());
        names[VideoPresets.size()] = "Custom";
        const int now = VideoPresetOf(p, e);
        int preset = now < 0 ? custom : now;
        const std::string explained =
            now >= 0 ? VideoPresetNote(VideoPresets[static_cast<std::size_t>(now)], e)
                     : "The internal resolution, frame rate and the rest as you set them below. They are kept when you choose a preset: "
                       "Custom brings them back.";
        if (Rows::Choice("Video preset", &preset, names.data(), now < 0 || p.custom_video ? custom + 1 : custom, 1, explained.c_str())) {
            if (preset < custom) {
                ApplyVideoPreset(VideoPresets[static_cast<std::size_t>(preset)], p, e);
            } else {
                e.resolution = std::clamp(p.custom_resolution, 0, e.max_resolution);
                if (e.aniso_option) e.aniso = AnisoChoice(p.custom_aniso);
                if (e.performance_options) {
                    e.fsr = p.custom_fsr;
                    p.wide_culling = p.custom_wide_culling;
                    e.power_saving = p.custom_power_saving;
                }
                p.frame_rate = p.custom_frame_rate;
            }
            m.emulator_changed = m.player_changed = true;
        }
    }
    const int resolutions = std::clamp(e.max_resolution + 1, 2, static_cast<int>(ResolutionNames.size()));
    m.emulator_changed |= Rows::Choice("Internal resolution", &e.resolution, ResolutionNames.data(), resolutions, 4,
                                       "How finely the game is drawn before it's fitted to the window, in steps of the 3DS's 240 lines. Higher is "
                                       "sharper and asks more of the graphics card.");
    if (e.aniso_option) {
        int aniso = static_cast<int>(std::find(AnisoChoices.begin(), AnisoChoices.end(), AnisoChoice(e.aniso)) - AnisoChoices.begin());
        if (Rows::Choice("Anisotropic filtering", &aniso, AnisoNames.data(), static_cast<int>(AnisoNames.size()), 0,
                         "Keeps the ground and walls sharp where you see them at a slant. It costs little.")) {
            e.aniso = AnisoChoices[static_cast<std::size_t>(aniso)];
            m.emulator_changed = true;
        }
    }
    if (e.performance_options) {
        static constexpr const char* names[] = {"FSR 1 (sharper)", "Linear (lighter)"};
        int filter = e.fsr ? 0 : 1;
        if (Rows::Choice("Upscaling", &filter, names, 2, 0, "How the picture is fitted to the window's size: FSR 1 sharpens it on the way, linear is "
                                                            "one plain stretch.")) {
            e.fsr = filter == 0;
            m.emulator_changed = true;
        }
    }
    if (e.bloom_option) {   // 3dnewland's picture: anti-aliasing, texture packs' filtering, the game's fog (#51, #13)
        on_off("Anti-aliasing (FXAA)", p.fxaa, false, "Smooths the game's jagged edges, before the picture is scaled to the window. A higher internal "
                                                      "resolution smooths them too, at a higher cost.");
        on_off("Smooth texture packs", p.smooth_packs, false, "A texture pack's textures filtered smoothly, also where the game shows its own with "
                                                              "sharp pixels.");
        on_off("Distance fog", p.fog, true, "The haze the game puts over the far parts of a level. Off: they stay clear.");
    }

    Rows::Section("Frame rate");
    {
        const auto& choices = FrameRate::Choices;
        int rate = std::min(static_cast<int>(std::find(choices.begin(), choices.end(), p.frame_rate) - choices.begin()),
                            static_cast<int>(FrameRateNames.size()) - 1);
        if (Rows::Choice("Frame rate", &rate, FrameRateNames.data(), static_cast<int>(FrameRateNames.size()), 1,
                         "The game runs at 30; the pictures in between are made here, so that everything moves smoothly. \"Your display's\" "
                         "is the refresh rate of the display the game is on.") &&
            rate < static_cast<int>(choices.size())) {
            p.frame_rate = choices[static_cast<std::size_t>(rate)];
            m.player_changed = true;
        }
    }
    m.emulator_changed |= Rows::Switch("V-Sync", &e.vsync, true, "Each picture waits for the display's next refresh: no torn pictures.");
    on_off("Show FPS", p.show_fps, false, "The frames shown each second, at the top of the picture.");

    Rows::Section("Screen");
    m.emulator_changed |= Rows::Switch("Fullscreen", &e.fullscreen, false, "The whole screen instead of a window. F11 changes it too.");
    if (original) {
        Rows::Words(l.active ? "3DS mode is on (Game page): it shows the 3DS's 5:3 view, so the shape of the view waits until it's off."
                             : "In 3DS mode (Game page): it shows the 3DS's 5:3 view, so the shape of the view waits until it's off.", Tone::Warn);
    }
    Rows::BeginDisabled(original);
    Rows::BeginDisabled(p.aspect_4_3);   // (4:3 mode has the 3DS's width: these wait while it is on)
    // Ultrawide widens the 16:9 view: on, it turns Widescreen on; Widescreen off turns it off
    if (on_off("Widescreen (16:9)", p.widescreen, true, "Shows more of the level at the sides, in place of bars. Off: the 3DS's 5:3 view.")) {
        p.ultrawide = p.ultrawide && p.widescreen;
        p.fill_16_10 = p.fill_16_10 && p.widescreen;
    }
    if (e.ultrawide_option) {
        if (on_off("Ultrawide (up to 32:9)", p.ultrawide, true, "In play, a window wider than 16:9 shows more of the level. It needs Widescreen (16:9), "
                                                                "which it turns on.")) {
            p.widescreen = p.widescreen || p.ultrawide;
        }
        // #38: the same below 16:9, down to 16:10
        if (on_off("Fill 16:10 screens", p.fill_16_10, true, "In play, a window taller than 16:9, down to 16:10 (Steam Deck, most laptops, a Mac in "
                                                             "fullscreen), shows more of the level above and below instead of bars. It needs "
                                                             "Widescreen (16:9), which it turns on.")) {
            p.widescreen = p.widescreen || p.fill_16_10;
        }
    }
    Rows::EndDisabled();
    if (e.ultrawide_option) {
        on_off("4:3 mode", p.aspect_4_3, false, "A 4:3 view: the 3DS's width with a quarter more of the level above and below. It fills a 4:3 screen, with "
                                                "bars at the sides of a wider one. Widescreen, ultrawide and Fill 16:10 wait while it's on.");
    }
    m.player_changed |= Rows::Switch("Camera keeps to Mario", &p.camera_lock, false,
                                     "The game moves its camera before Mario: as he runs he is a little ahead of it, and as he stops it catches up. On, it "
                                     "stays right with him. Off while you play online.");
    // (#13) Samus Returns' Camera zoom: here the course camera's field of view (nl/camera_fov.cpp)
    m.player_changed |= Rows::Number("Camera zoom", &p.camera_zoom, CameraZoomMin, CameraZoomMax, .05f, 1.f, "%.2f",
                                     "The camera in a course: below 1 it takes in more around Mario (0.70 the widest), above 1 it comes closer. 1 is "
                                     "the game's own.");
    Rows::EndDisabled();
    // (while its row is stepped or dragged the menu keeps its size: it would move away under the mouse)
    m.player_changed |= Rows::Number("Menu size", &p.menu_scale, .7f, 1.3f, .05f, 1.f, "%.2f", "How large this menu's rows and words are.");

    if (e.bloom_option) {   // (#25)
        Rows::Section("Color");
        const auto percent = [&](const char* label, float& value, const char* explained) {
            int v = static_cast<int>(std::lround(value * 100.f));
            if (Rows::Number(label, &v, 50, 150, 5, 100, "%d%%", explained)) {
                value = static_cast<float>(v) / 100.f;
                m.player_changed = true;
            }
        };
        percent("Brightness", p.brightness, "How bright the game's picture is.");
        percent("Contrast", p.contrast, "How far its light and dark parts are apart.");
        percent("Saturation", p.saturation, "How strong its colors are.");
        if ((p.brightness != 1.f || p.contrast != 1.f || p.saturation != 1.f) &&
            Rows::Action("Colors as the game draws them", {}, "Brightness, contrast and saturation back to 100%.")) {
            p.brightness = p.contrast = p.saturation = 1.f;
            m.player_changed = true;
        }
    }
    if (e.hdr_option) {
        Rows::Section("HDR");
        bool hdr = p.hdr && e.hdr_option == 2;
        Rows::BeginDisabled(e.hdr_option < 2);
        if (Rows::Switch("HDR", &hdr, false, e.hdr_option < 2 ? "Turn on Use HDR in Windows' display settings first."
                                                              : "Brighter highlights and deeper colors on a display with HDR.")) {
            p.hdr = hdr;
            m.player_changed = true;
        }
        Rows::EndDisabled();
        if (hdr) {
            // (#18) the highlights' default: 2.5x paper white, up to the display's peak (video.c hdr_peak_default,
            // HDR_HIGHLIGHTS_OVER_PAPER); down to 100 nits: at paper white or below, no whites brighter than paper white
            constexpr float highlights_over_paper = 2.5f;
            const float paper_now = p.hdr_paper > 0.f ? p.hdr_paper : e.display_paper;
            const auto peak_for = [&](float paper) { return static_cast<int>(std::min(e.display_peak, highlights_over_paper * paper)); };
            int peak = static_cast<int>(p.hdr_peak > 0.f ? p.hdr_peak : static_cast<float>(peak_for(paper_now)));
            if (Rows::Number("Highlights", &peak, 100, 4000, 25, p.hdr_peak > 0.f ? -1 : peak, "%d nits",
                             "How bright the game's whitest parts get (clouds, white clothes, lights, glows, the course's HUD). Lower it if whites "
                             "look too bright or washed out; at paper white or below, nothing is brighter than paper white.")) {
                p.hdr_peak = static_cast<float>(peak);
                m.player_changed = true;
            }
            int paper = static_cast<int>(paper_now);
            if (Rows::Number("Paper white", &paper, 80, 500, 10, p.hdr_paper > 0.f ? -1 : paper, "%d nits",
                             "The brightness of everything but the highlights, and of these menus.")) {
                p.hdr_paper = static_cast<float>(paper);
                m.player_changed = true;
            }
            // 2026-11-15, the user: a reset to the defaults (0: the display's peak up to 1000 nits, and the brightness
            // Windows gives SDR content)
            if (p.hdr_peak > 0.f || p.hdr_paper > 0.f) {
                char note[224];
                std::snprintf(note, sizeof note,
                              "Highlights at %d nits (2.5 times paper white, up to the display's peak and 1000), paper white at %d nits "
                              "(Windows' SDR content brightness).",
                              peak_for(e.display_paper), static_cast<int>(e.display_paper));
                if (Rows::Action("Reset HDR to the defaults", {}, note)) {
                    p.hdr_peak = p.hdr_paper = 0.f;
                    m.player_changed = true;
                }
            }
        }
    }
    if (e.stereo_option) {   // stereoscopic 3D (#17), the presenter's (video.c) with Vulkan only
        const bool vulkan = e.renderer_active != 2;
        Rows::Section("3D");
        Rows::BeginDisabled(!vulkan);
        m.player_changed |= Rows::Choice(
            "Stereoscopic 3D", &p.stereo, StereoNames.data(), static_cast<int>(StereoNames.size()), 0,
            !vulkan ? "Needs Vulkan: set Graphics API to Automatic or Vulkan, then restart."
                    : "The game's own 3D, as a 3DS shows it with its 3D slider up, for 3D TVs, Acer SpatialLabs displays and VR headsets. Half width "
                      "squeezes each eye into half the screen (3D TVs, SpatialLabs). Full width gives each eye half the window at its own shape (VR "
                      "players, a window twice as wide).");
        Rows::EndDisabled();
        if (p.stereo && vulkan) {
            int depth = static_cast<int>(std::lround(p.stereo_depth * 100.f));
            if (Rows::Number("3D depth", &depth, static_cast<int>(StereoDepthMin * 100.f), 100, 5, 100, "%d%%", "The 3DS's 3D slider.")) {
                p.stereo_depth = static_cast<float>(depth) / 100.f;
                m.player_changed = true;
            }
            on_off("Swap eyes", p.stereo_swap, false, "The right eye's picture on the left, for cross-eyed viewing or a display that takes the eyes the "
                                                      "other way round.");
        }
    }
    if (e.performance_options) {
        Rows::Section("For slower computers");
        m.emulator_changed |= Rows::Switch("Power-saving waits", &e.power_saving, PowerSavingDefault(),
                                           "While the game waits (for the next frame, for the graphics), it sleeps instead of checking in a loop: more of a "
                                           "slow processor for the game, and on a handheld or laptop more power for the graphics. On by default with 4 "
                                           "processor threads or fewer.");
        // on lightens the load, as the row above: the setting kept is wide_culling, its opposite
        bool only_3ds = !p.wide_culling;
        if (Rows::Switch("Draw only the 3DS's view", &only_3ds, false,
                         "With widescreen or ultrawide, the game draws only what the 3DS's own screen would show, so enemies, coins and blocks at the "
                         "sides appear as they come within it: fewer draws. A taller view (4:3 mode, Fill 16:10) then keeps the 3DS's framing.")) {
            p.wide_culling = !only_3ds;
            m.player_changed = true;
        }
        static constexpr const char* sizes[] = {"Full", "Half", "Quarter"};
        int size = e.texture_detail >= 4 ? 2 : e.texture_detail >= 2 ? 1 : 0;
        if (Rows::Choice("Texture pack size", &size, sizes, 3, 0,
                         "Texture pack images are shrunk as they load, never below the game's own size: less graphics memory (half: a quarter of it, "
                         "quarter: a sixteenth) and less to upload, for graphics with 2 GB or less. Applies when the game starts.")) {
            e.texture_detail = size == 2 ? 4 : size == 1 ? 2 : 1;
            m.emulator_changed = true;
        }
        if (!l.active && e.texture_detail != e.texture_detail_running) RestartRow("Restart the game to load the packs at this size.");
        if (e.renderer_option) {
            static constexpr const char* apis[] = {"Automatic", "Vulkan", "OpenGL"};
            m.emulator_changed |= Rows::Choice("Graphics API", &e.renderer, apis, 3, 0,
                                               e.renderer_active == 2
                                                   ? "In use: OpenGL, for graphics without Vulkan 1.3 (no HDR with it). Automatic uses Vulkan where it can."
                                                   : "Automatic uses Vulkan where the graphics have Vulkan 1.3, else OpenGL 3.3 (no HDR with it).");
            if (!l.active && e.renderer != e.renderer_running) RestartRow("Restart the game to use the other graphics API.");
        }
    }
}

void Overlay::PageHud(Edit& m) {
    PlayerSettings& p = m.player;
    const bool original = m.launcher.active ? p.original_3ds : Presentation::original.load(std::memory_order_relaxed);
    if (original) {
        Rows::Words("In 3DS mode (Game page) the HUD and the menus are where the 3DS has them, on the touch screen: the places and sizes here are for the "
                    "single screen, and wait until it's off.", Tone::Warn);
    }
    Rows::BeginDisabled(original);
    Rows::Section("In a course");
    // (#19) each piece of a course's HUD hidden or moved, as A Link Between Screens' HUD tab: all of them here
    m.player_changed |= Rows::Switch("Show the HUD", &p.show_hud, true,
                                     "The coins, the stored item, the time, the course's number, the Star Medals and the lives in a course. Off: the "
                                     "picture alone. The world map and the menus keep theirs.");
    if (!original && p.show_hud) {
        m.player_changed |= HudGrid(p.hud_place);
        if (Rows::Action("Default places", {}, "Every piece back where the game has it.")) {
            p.hud_place = Standard.hud_place;
            m.player_changed = true;
        }
        m.player_changed |= Rows::Number("HUD size", &p.hud_size, .5f, 1.5f, .05f, 1.f, "%.2f",
                                         "How large the coins, the time and the rest of a course's HUD are, times the game's own size.");
    }
    if (m.emulator.ultrawide_option) {
        m.player_changed |= Rows::Switch("HUD within 16:9", &p.hud_within_16_9, false,
                                         "In a view wider than 16:9 (21:9, 32:9), the coins, the time and the rest of the game's HUD keep to the edges of "
                                         "its middle 16:9 instead of the window's.");
    }
    Rows::EndDisabled();
    HudPictures(m.player.hud_from, m.player_changed);
    Rows::BeginDisabled(original);
    Rows::Section("The game's menus");
    m.player_changed |= Rows::Number("Size", &p.panel_scale, .5f, 1.f, .05f, 1.f, "%.2f",
                                     "The file select, the pause menu and the game's other menus and notices, which the 3DS shows on its touch screen, are "
                                     "drawn in the middle of the view: their height there.");
    m.player_changed |= Rows::Number("Dim the game behind", &p.menu_backdrop, 0.f, 1.f, .05f, .5f, "%.2f", "How much the game behind those menus is darkened.");
    Rows::EndDisabled();
}

void Overlay::PageControls(Edit& m) {
    PlayerSettings& p = m.player;
    const ControlsSnapshot& c = m.controls;
    Rows::Section("Layout");
    Rows::BeginDisabled(!c.controller_connected);
    if (Rows::Action("Default gamepad buttons", c.controller_connected ? "" : "No gamepad", "Puts the gamepad's buttons back as they come: each control where the 3DS "
                                                                                   "has it.")) {
        Act(Kind::GamepadLayout);
    }
    Rows::EndDisabled();
    if (Rows::Action("Default keyboard keys", {}, "Puts the keys back as they come.")) Act(Kind::KeyboardLayout);
    if (c.right_stick_option) {
        bool on = c.right_stick_dpad;
        if (Rows::Switch("Camera on the right stick", &on, true, "The right stick turns the camera, which is on the 3DS's D-pad; the gamepad's D-pad moves "
                                                                 "Mario, as the left stick does.")) {
            Act(Kind::RightStickDpad, on ? 1 : 0);
        }
    }
    if (c.menu_layout_option) {
        bool on = c.menu_confirm_right;
        if (Rows::Switch("Nintendo menu layout", &on, false, "In menus, the button bound to the game's A below confirms, as on a 3DS, instead of the bottom one "
                                                             "(A on an Xbox controller, Cross on a PlayStation one).")) {
            Act(Kind::MenuConfirmRight, on ? 1 : 0);
        }
    }
    if (c.trigger_option) {   // (#35): shown at once, kept when let go
        static int press_kept = -1, dead_kept = -1;
        int press = c.trigger_press, dead = c.stick_deadzone;
        if (Rows::Number("Trigger press point", &press, 10, 90, 5, 50, "%d%%", "How far a trigger is pulled before it counts as pressed.")) {
            std::scoped_lock lock{mutex};
            controls.trigger_press = press_kept = press;
        }
        if (Rows::Number("Stick dead zone", &dead, 0, 30, 1, 5, "%d%%", "How far the left stick moves before Mario does. More for a worn stick that moves "
                                                                        "him by itself.")) {
            std::scoped_lock lock{mutex};
            controls.stick_deadzone = dead_kept = dead;
        }
        if (!Rows::Holding()) {
            if (press_kept >= 0) Act(Kind::TriggerPress, std::exchange(press_kept, -1));
            if (dead_kept >= 0) Act(Kind::StickDeadzone, std::exchange(dead_kept, -1));
        }
    }
    // (#1) the touch controls: phones and tablets (Android; elsewhere only for a test)
#ifndef __ANDROID__
    static const bool touch_here = std::getenv("PWR_NL_TOUCH_CONTROLS") != nullptr;
#else
    constexpr bool touch_here = true;
#endif
    if (touch_here) {
        Rows::Section("Touch");
        m.player_changed |= Rows::Switch("Touch controls", &p.touch_controls, true,
                                         "The 3DS's buttons and circle pad drawn over the game, to play with your fingers. They go away while a controller "
                                         "is used and come back at a touch.");
        Rows::BeginDisabled(!p.touch_controls);   // (#39)
        static constexpr const char* looks[] = {"Dark", "White"};
        int look = p.touch_white ? 1 : 0;
        if (Rows::Choice("Touch buttons", &look, looks, 2, 0, "Dark with colored letters, or white with black letters.")) {
            p.touch_white = look == 1;
            m.player_changed = true;
        }
        Rows::EndDisabled();
    }
    // (#17) vibration made from the game's shakes and hits (nl/rumble.cpp)
    Rows::Section("Vibration");
    m.player_changed |= Rows::Switch("Vibration", &p.rumble, true,
                                     "The controller shakes when the game's camera does (a ground pound's landing, Mario hurt, a Thwomp, Bowser, "
                                     "explosions), as strongly as it does, and when Mario loses a life.");
    Rows::BeginDisabled(!p.rumble);
    int strength = static_cast<int>(p.rumble_strength * 100.f + .5f);
    if (Rows::Number("Strength", &strength, static_cast<int>(RumbleStrengthMin * 100.f), static_cast<int>(RumbleStrengthMax * 100.f), 5, 100, "%d%%",
                     "How strongly it shakes. 100% follows the game's own shaking.")) {
        p.rumble_strength = static_cast<float>(strength) / 100.f;
        m.player_changed = true;
    }
    Rows::EndDisabled();

    const auto bind_row = [&](const ControlsSnapshot::Row& row) {
        const bool combo = row.id >= ControlsSnapshot::ComboRow, waiting = c.capturing == row.id;
        const std::string label = row.label + "##" + std::to_string(row.id);
        std::string value = row.binding;
        const char* explained = combo ? "A key, and gamepad buttons held together. Choose it, then hold the buttons until the count ends."
                                      : "Choose it, then press the button, trigger or key you want.";
        if (row.id == ControlsSnapshot::ComboRow + 2) {
            explained = "Shows the game's own textures or the packs', at once. Choose it, then hold a button or several until the count ends; hold nothing "
                        "to have none.";
        }
        if (waiting) {
            value = combo ? "Hold the buttons: " + std::to_string(ComboSeconds(c.combo_until)) : "Press a button or key...";
            explained = combo ? "What is held when the count ends is taken. Esc cancels." : "The next button, trigger or key you press is taken. Esc cancels.";
        }
        if (Rows::Binding(label.c_str(), value, waiting, explained)) Act(waiting ? Kind::CancelBind : Kind::Bind, row.id);
    };
    Rows::Section("Buttons");
    for (const auto& row : c.rows) {
        if (row.id < 99) bind_row(row);
        else if (row.id == 100) Rows::Info(row.label.c_str(), "The left stick", "Moves Mario. On the keyboard, the arrow keys do too.");
    }
    Rows::Section("Shortcuts");
    for (const auto& row : c.rows) {
        if (row.id >= ControlsSnapshot::ComboRow) bind_row(row);
    }
    // What does what on the device in use (ButtonGlyphs::Keys)
    Rows::Section("In play");
    const auto told = [&](const char* label, const char* keys, const char* explained) {
        Rows::Binding((std::string(label) + "##told").c_str(), Button(keys), false, explained);
    };
    const u32 device = ButtonGlyphs::device.load();
    const bool pad = device == ButtonGlyphs::Xbox || device == ButtonGlyphs::PlayStation || device == ButtonGlyphs::Nintendo;
    told("Move", "{Stick}", "Mario walks, or swims.");
    told("Jump", "{A} or {B}", "Hold it to jump higher. In the air with a Super Leaf's tail, hold it to float down.");
    told("Run", "Hold {Y} or {X}", "The same button throws a fireball or a boomerang and swings the tail.");
    told("Crouch", "{L} or {R}, {ZL} or {ZR}", "In the air, a ground pound; while running, a roll or a long jump.");
    told("Stored item", "{Select}", "Drops the item kept in reserve.");
    if (pad && c.right_stick_dpad) told("Camera", "The right stick", "The gamepad's D-pad moves Mario, as the left stick.");
    else if (device == ButtonGlyphs::Keyboard) told("Camera", "The D-pad's keys", "Left and right, bound above, or drag with the right mouse button.");
    if (pad) told("Menus", "{Choose} chooses, {Back} goes back", "Whatever the buttons above do in play.");
    told("Settings", "{Close}", "Opens and closes this menu.");
    told("Fast-forward", pad ? "Hold the right stick's click" : "Hold G", "The game runs as fast as it can while it's held.");
    told("Fullscreen", "F11", "Alt + Enter too.");
}

ModsSnapshot Overlay::ModsCopy() {
    std::scoped_lock lock{mutex};
    return mods;
}

bool Overlay::ModsTabShown() const {
    return was_visible && (!launcher_active.load() || screen == Screen::Settings) && (tab == TabMods || tab == TabTextures);
}

void Overlay::ChangeMods(OverlayAction::Kind kind, int value,
                         const std::function<void(ModsSnapshot&)>& edit) {
    std::scoped_lock lock{mutex};
    edit(mods);
    actions.push_back({kind, emulator, value});
}

void Overlay::ModRows(const ModsSnapshot& snapshot, std::vector<ModsSnapshot::Entry> ModsSnapshot::*list,
                      OverlayAction::Kind toggle, OverlayAction::Kind up, OverlayAction::Kind down) {
    const auto& entries = snapshot.*list;
    const int count = static_cast<int>(entries.size());
    for (int i = 0; i < count; ++i) {
        const auto& entry = entries[static_cast<std::size_t>(i)];
        std::string explained = entry.detail;
        if (count > 1) explained += "\n\nLeft and right move it up and down the list: where two of them overlap, the one above wins.";
        // (by name, so the cursor stays with an entry as it moves)
        switch (Rows::Item(entry.name.c_str(), entry.enabled, count > 1 ? i + 1 : 0, count, explained.c_str())) {
        case 2:
            ChangeMods(toggle, i, [list, i](ModsSnapshot& s) { auto& on = (s.*list)[static_cast<std::size_t>(i)].enabled; on = !on; });
            break;
        case -1:
            ChangeMods(up, i, [list, i](ModsSnapshot& s) { std::swap((s.*list)[static_cast<std::size_t>(i)], (s.*list)[static_cast<std::size_t>(i - 1)]); });
            break;
        case 1:
            ChangeMods(down, i, [list, i](ModsSnapshot& s) { std::swap((s.*list)[static_cast<std::size_t>(i)], (s.*list)[static_cast<std::size_t>(i + 1)]); });
            break;
        }
    }
}

void Overlay::PageMods(Edit&) {
    const ModsSnapshot s = ModsCopy();
    Rows::Section("Game mods");
    if (s.restart_needed) RestartRow("Restart the game to load the changes.");
    ModRows(s, &ModsSnapshot::mods, Kind::GameMod, Kind::GameModUp, Kind::GameModDown);
    if (s.mods.empty()) Rows::Words("No mods yet.");
    const std::string folder = "Put each mod in its own folder in " + s.mod_folder + ". Mods are taken as 3DS emulators take them (romfs, exefs, code patches) "
                               "and load when the game starts.";
#if !defined(__ANDROID__) && !defined(__SWITCH__)   // (the Android app's folder: reached from a PC over USB)
    if (Rows::Action("Open the mods folder", {}, folder.c_str())) Act(Kind::GameModsFolder);
#else
    Rows::Info("The mods folder", {}, folder.c_str());
#endif
    // AlonBorodAHub's 60 FPS patch made into a mod here (launcher.cpp: downloaded from its GitHub, the executable header
    // from the player's own game file)
    if (s.fps60_option) {
        Rows::Section("60 FPS patch");
        const char* const explained = "The game draws 60 frames a second (its play stays at 30); the Display page's frame rate fills in between. A preview by "
                                      "AlonBorodAHub, downloaded from its GitHub (3 KB). Save states made with it on load only with it on.";
        if (s.fps60_state == 1) {
            Rows::Progress("Installing", -1.f, s.fps60_note, explained);
        } else if (Rows::Action("By AlonBorodAHub###fps60", s.fps60_installed ? "Install again" : "Install", explained)) {
            Act(Kind::Fps60Install, 1);
        }
        if (s.fps60_state == 2 || s.fps60_state == 3) Rows::Words(s.fps60_note, s.fps60_state == 2 ? Tone::Good : Tone::Bad);
    }
}

void Overlay::PageTextures(Edit&) {
    const ModsSnapshot s = ModsCopy();
    Rows::Section("Texture packs");
    if (s.restart_needed) RestartRow("Restart the game to load the changes.");
    ModRows(s, &ModsSnapshot::packs, Kind::TexturePack, Kind::TexturePackUp, Kind::TexturePackDown);
    if (s.packs.empty()) Rows::Words("No texture packs yet.");
    const std::string folder = "Put each pack in its own folder in " + s.folder + ". Packs load when the game starts.";
#if !defined(__ANDROID__) && !defined(__SWITCH__)
    if (Rows::Action("Open the texture packs folder", {}, folder.c_str())) Act(Kind::ModsFolder);
#else
    Rows::Info("The texture packs folder", {}, folder.c_str());
#endif
    if (s.texture_options) {
        bool preload = s.preload;
        if (Rows::Switch("Preload textures", &preload, false, "Loads every texture of the packs when the game starts.")) {
            ChangeMods(Kind::PreloadTextures, preload ? 1 : 0, [preload](ModsSnapshot& t) { t.preload = preload; });
        }
    }
    Rows::Section("Make a pack");
    Rows::BeginDisabled(!s.dump_option);
    bool dump = s.dump;
    if (Rows::Switch("Dump game textures", &dump, false, "Saves the game's textures as it draws them, in user/dump/textures: what a texture pack is made from.")) {
        ChangeMods(Kind::DumpTextures, dump ? 1 : 0, [dump](ModsSnapshot& t) { t.dump = dump; });
    }
    Rows::EndDisabled();
    if (s.dump && !s.dump_folder.empty()) {   // (#64) how many so far, and their folder
        const std::string count = std::to_string(s.dumped);
#ifndef __ANDROID__
        if (Rows::Action("Open the dumped textures folder", count, "Textures dumped so far in this session, as the game draws them.")) Act(Kind::DumpFolder);
#else
        Rows::Info("Dumped so far", count, "Textures dumped in this session, as the game draws them.");
#endif
    }
}

void Overlay::PageCheats(Edit& m) {
    PlayerSettings& p = m.player;
    Rows::Section("Mario");
    m.player_changed |= Rows::Switch("Invincible", &p.invincible, false,
                                     "Enemies, spikes and other hits don't hurt Mario: he keeps his suit and his life. Falling into a pit, lava or poison "
                                     "still costs a life (Infinite lives keeps the count).");
    m.player_changed |= Rows::Switch("Infinite lives", &p.infinite_lives, false,
                                     "Mario loses no life when he falls, is hit or runs out of time: the count stays where it is.");
    Rows::Section("The course");
    m.player_changed |= Rows::Switch("Stop the timer", &p.stop_timer, false,
                                     "A course's timer stays at its full time while this is on: it never runs down or out. Turned on partway through a "
                                     "course, the timer fills back up; time a clock adds is kept.");
}

// Save sync with the player's own save server (native/runtime/nl/save_sync.cpp), shown only while it is on: what it did
// last and, when this device and another both changed the save, its two answers, each asked again before it is done. The
// question's rows take the IDs of the two they replace, the yes the one chosen, so a pad's focus stays on it: chosen
// twice, it is done. (The start screen's is on its Game files page.)
void Overlay::SyncRows(const LauncherSnapshot& l) {
    using Sync = LauncherSnapshot::Sync;
    if (l.sync != Sync::Conflict) sync_confirm = 0;
    if (l.sync == Sync::Off) return;
    Rows::Section("Save sync");
    Rows::Words(l.sync_text, l.sync == Sync::Synced ? Tone::Good
                             : l.sync == Sync::Conflict || l.sync == Sync::Failed ? Tone::Bad
                             : l.sync == Sync::Offline ? Tone::Warn : Tone::Plain);
    if (l.sync == Sync::Offline || l.sync == Sync::Failed) {
        if (Rows::Action("Try again###sync_a", {}, "Asks the save server again.")) Act(Kind::LauncherSyncRetry);
        return;
    }
    if (l.sync != Sync::Conflict) return;
    const std::string both = "This device's save: changed " + (l.sync_local_when.empty() ? std::string("since the last sync") : l.sync_local_when) +
                             ". The server's: " + l.sync_server + ".";
    if (sync_confirm == 0) {
        if (Rows::Action("Keep this device's save###sync_a", {}, both.c_str())) sync_confirm = 1;
        if (Rows::Action("Use the server's save###sync_b", {}, both.c_str())) sync_confirm = 2;
        return;
    }
    const bool keep = sync_confirm == 1;
    const std::string question = keep ? "It goes to the server as the newest; the other stays in the server's history."
                                 : l.sync_booted ? "It replaces this device's at the game's next start."
                                                 : "This device's is replaced (a copy is kept in user/save-sync/backups).";
    const auto yes = [&] {
        if (!Rows::Action(keep ? "Yes, keep this device's###sync_a" : "Yes, use the server's###sync_b", {}, question.c_str())) return;
        Act(keep ? Kind::LauncherSyncKeep : Kind::LauncherSyncUseServer);
        sync_confirm = 0;
    };
    const auto no = [&] {
        if (Rows::Action(keep ? "Cancel###sync_b" : "Cancel###sync_a", {}, question.c_str())) sync_confirm = 0;
    };
    Rows::Words(question, Tone::Warn);
    if (keep) yes(), no();
    else no(), yes();
}

// The Report page (launcher.cpp's bug reports section): the repository's bug report form, asked here and sent to GitHub
// Issues with the log of the play session the player chooses. Sending signs them in to GitHub with a code; the log goes
// up first, and no report goes without it.
void Overlay::PageReport(Edit& m) {
    using Report = LauncherSnapshot::Report;
    const LauncherSnapshot& l = m.launcher;

    if (!l.report_option) {   // no app to sign in with in this build, or no curl: the form on GitHub
        Rows::Section("Report a bug");
#ifdef __ANDROID__
        const char* const how = "Opens 3DNewLand's bug report form (GitHub Issues) in your browser. Attach the log of the play session where the problem "
                                "happened: the logs are in the user folder's logs folder (Android/data/io.github.gminustwo.newland/files/user/logs).";
#elif defined(__SWITCH__)
        const char* const how = "Bug reports go on 3DNewLand's GitHub Issues (github.com/gminustwo/3DNewLand/issues), with the log of the play session where "
                                "the problem happened: switch/3dnewland/user/logs on the SD card, each named by its date and time.";
#else
        const char* const how = "Opens 3DNewLand's bug report form (GitHub Issues) in your browser, and the logs folder: drag the log of the play session "
                                "where the problem happened into the form's Session log box.";
#endif
        if (Rows::Action("Open the bug report form", {}, how)) Act(Kind::LauncherReportWebForm);
        Rows::Section("The sessions' logs");
        if (l.report_logs.empty()) Rows::Words("No logs yet: each start of the game writes one.");
        for (const auto& log : l.report_logs) {
            Rows::Info((log.when + "##" + log.name).c_str(), log.ended_badly ? "Ended badly" : "",
                       (log.detail + ".\n\n" + log.name + "\n\nEach start of the game writes its own log, named by its date and time; the newest 10 are "
                        "kept.").c_str());
        }
        return;
    }

    if (l.report == Report::SigningIn) {
        Rows::Section("Sign in to GitHub");
        std::string page = l.report_code_page;
        if (page.rfind("https://", 0) == 0) page.erase(0, 8);
        const std::string how = "Enter this code on GitHub's page, which opened in your browser. On a phone or another computer: open " + page +
                                " and enter it there. Sign in with your GitHub account (a free one is enough) and allow 3DNewLand bug reports: it may open "
                                "issues on 3DNewLand and make a gist for your log, nothing else. The report goes out under your GitHub name, so you see the "
                                "replies. " + (l.active ? "3DNewLand keeps the sign-in until it closes." : "The game keeps the sign-in until it closes.");
        Rows::Info("Your code", l.report_code.empty() ? "..." : l.report_code, how.c_str());
        if (Rows::Action("Open the page again", {}, how.c_str())) Act(Kind::LauncherReportCodePage);
        if (Rows::Action("Copy the code", {}, how.c_str())) Act(Kind::LauncherReportCopyCode);
        if (Rows::Action("Cancel", {}, "Your report stays as you wrote it.")) Act(Kind::LauncherReportCancel);
        return;
    }
    if (l.report == Report::Sending) {
        Rows::Section("Sending");
        Rows::Progress("The report", -1.f, l.report_note, "The log goes up first, then the issue that links it.");
        return;
    }
    if (l.report == Report::Sent) {
        Rows::Section("Sent");
        Rows::Words(l.report_note, Tone::Good);
        if (Rows::Action("Open the issue", {}, "On the issue's page you can add screenshots or a clip, and answer questions about it.")) Act(Kind::LauncherReportOpenIssue);
        if (Rows::Action("Write another report", {}, "One problem per report, please.")) {
            Act(Kind::LauncherReportNew);
            report_title.fill(0);
            report_what.fill(0);
            report_where.fill(0);
            report_setup.fill(0);
            report_media.fill(0);
            report_own_dump = report_log_checked = false;
            report_log.clear();
        }
        return;
    }

    // Idle, or Failed: the form's fields
    Rows::Section("Your report");
    const bool failed = l.report == Report::Failed && !l.report_note.empty();
    if (failed) {   // (at the top: the page shows from there again)
        Rows::Words(l.report_note, Tone::Bad);
        if (Rows::Action("Open the bug report form on GitHub instead", {}, "What you wrote here stays here: copy it over.")) Act(Kind::LauncherReportWebForm);
    } else if (!l.report_note.empty()) {
        Rows::Words(l.report_note);
    }
    Rows::Text("Title", report_title.data(), report_title.size(), "Not filled in",
               "A few words: what went wrong, and where. A bug report for 3DNewLand's GitHub Issues, sent with the log of the play session where the problem "
               "happened. One problem per report, please.");
    Rows::Text("What happened?", report_what.data(), report_what.size(), "Not filled in", "What you saw or heard, and what you expected instead. Esc when it's done.", 5);
    Rows::Text("Where and how", report_where.data(), report_where.size(), "Not filled in",
               "The area (or a menu, a cutscene, the start screen) and the moment. Does it happen every time? The steps to get there help a lot. Esc when it's done.", 5);
    Rows::Text("Your setup", report_setup.data(), report_setup.size(), "If you can",
               "Your controller and whether you start 3DNewLand through Steam, your display and aspect ratio, the frame rate, texture packs or game mods. Your PC, "
               "graphics, controllers and settings are in the log already. Esc when it's done.", 4);
    Rows::Text("Screenshots or video", report_media.data(), report_media.size(), "Links to them", "Or add them on the issue's page once it is sent.");

    Rows::Section("The session's log");
    const LauncherSnapshot::SessionLog* chosen = nullptr;   // by its file name; the newest when none was chosen
    for (const auto& log : l.report_logs) {
        if (log.name == report_log) chosen = &log;
    }
    if (!chosen && !l.report_logs.empty()) chosen = &l.report_logs.front();
    if (!chosen) Rows::Words("No logs yet: each start of the game writes one.");
    for (const auto& log : l.report_logs) {
        const std::string about = log.detail + ".\n\n" +
            (l.active ? "Each start of the game writes its own log, named by when it started (the newest 10 are kept). Choose the one from the session where the "
                        "problem happened, not a later start."
                      : "Each start of the game writes its own log. This session's is first: it goes up as it is now. For a problem in an earlier session, choose "
                        "that one.");
        if (Rows::Radio((log.when + "##" + log.name).c_str(), &log == chosen, log.ended_badly ? "Ended badly" : "", about.c_str())) report_log = log.name;
    }
#ifndef __ANDROID__
    if (Rows::Action("Open the logs folder", {}, "The logs as files: read what is sent.")) Act(Kind::LauncherReportLogsFolder);
#endif

    Rows::Section("Before you send it");
    if (Rows::Check("My own dump of the game", report_own_dump, {}, "I'm playing my own decrypted dump of the game.")) report_own_dump = !report_own_dump;
    if (Rows::Check("The log is from that session", report_log_checked, {},
                    "The log above is from the play session where the problem happened, not from a later start of the game: I checked its date and time.")) {
        report_log_checked = !report_log_checked;
    }
    std::vector<const char*> missing;
    if (!chosen) missing.push_back("a log");
    if (!report_title[0]) missing.push_back("a title");
    if (!report_what[0]) missing.push_back("what happened");
    if (!report_where[0]) missing.push_back("where and how");
    if (!report_own_dump || !report_log_checked) missing.push_back("both checks");
    std::string explained = "The report and the log go on GitHub, where anyone can read them. The log names no account, and it writes your home folder as ~ or "
                            "%USERPROFILE%.";
    if (!missing.empty()) {
        std::string needs = "To send it: ";
        for (std::size_t i = 0; i < missing.size(); ++i) {
            needs += (i == 0 ? "" : i + 1 == missing.size() ? " and " : ", ") + std::string(missing[i]);
        }
        explained = needs + ".\n\n" + explained;
    } else if (!l.report_signed_in) {
        explained = "GitHub's sign-in page opens with a code to enter: the report then goes out under your GitHub name.\n\n" + explained;
    }
    Rows::BeginDisabled(!missing.empty());
    if (Rows::Action(l.report_signed_in ? "Send the report###send" : "Sign in to GitHub and send###send", {}, explained.c_str()) && missing.empty() && chosen) {
        std::string fields = chosen->name;
        for (const char* text : {report_title.data(), report_what.data(), report_where.data(), report_setup.data(), report_media.data()}) {
            fields += '\x1f';
            fields += text;
        }
        Act(Kind::LauncherReportSend, 0, fields);
    }
    Rows::EndDisabled();
}

/// The bar of tabs, the open page and the buttons along the bottom. False once it is to close.
bool Overlay::DrawSettings(Edit& m, bool appearing) {
    using namespace Look;
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 size = io.DisplaySize;
    const LauncherSnapshot& l = m.launcher;
    const bool busy = Rows::Busy() || m.controls.capturing >= 0;   // (text being typed: Q and E are letters then)
    Look::Apply(ImGui::GetStyle(), k);

    // It fades in over what is behind it (0.12 s)
    static double opened = 0.0;
    if (appearing) opened = Now();
    const float fade = std::clamp(static_cast<float>((Now() - opened) / .12), 0.f, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
    ImDrawList* back = ImGui::GetBackgroundDrawList();
    if (l.active) back->AddRectFilled({0.f, 0.f}, size, Color(Rgb(0x2A180D)));   // (no game behind it)
    back->AddRectFilledMultiColor({0.f, 0.f}, size, Color(Backdrop), Color(Backdrop, .75f), Color(Backdrop, .75f), Color(Backdrop));

    const float box = std::min(1280.f * k, size.x), x0 = (size.x - box) * .5f, x1 = x0 + box, bar = 46.f * k;
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##settings", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // The bar, its polka dots, its white edge
    draw->AddRectFilled({0.f, 0.f}, {size.x, bar}, Color(RedBar));
    draw->PushClipRect({0.f, 0.f}, {size.x, bar}, true);
    const float dots = 22.f * k;
    for (int j = 0; static_cast<float>(j) * dots * .87f < bar + dots; ++j) {
        for (int i = -1; static_cast<float>(i) * dots < size.x + dots; ++i) {
            draw->AddCircleFilled({static_cast<float>(i) * dots + (j & 1 ? dots * .5f : 0.f), static_cast<float>(j) * dots * .87f + 5.f * k}, 3.6f * k,
                                  Color(RedDot, .75f), 12);
        }
    }
    draw->PopClipRect();
    draw->AddRectFilled({0.f, bar}, {size.x, bar + 3.f * k}, Color(White));

    // The tabs: the open one on a white plate that slides to it, the buttons that change them at their ends
    static constexpr const char* names[TabCount] = {"Game", "Co-op", "Display", "HUD", "Controls", "Mods", "Textures", "Cheats", "Report"};
    const int count = l.report_tab ? TabCount : TabCount - 1;
    if (tab >= count) tab = 0;
    const int was = tab;
    if (!busy) {
        const auto pressed = [](std::initializer_list<ImGuiKey> keys) {
            return std::any_of(keys.begin(), keys.end(), [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); });
        };
        if (pressed({ImGuiKey_GamepadL1, ImGuiKey_Q, ImGuiKey_PageUp})) tab = (tab + count - 1) % count;
        if (pressed({ImGuiKey_GamepadR1, ImGuiKey_E, ImGuiKey_PageDown})) tab = (tab + 1) % count;
    }
    std::string left, right;
    TabButtons(&left, &right);
    const float cap = 24.f * k, cap_gap = 14.f * k, pad = 14.f * k, gap = 2.f * k, plate = 32.f * k;
    const float lw = ButtonCap(draw, {}, cap, left, false), rw = ButtonCap(draw, {}, cap, right, false);
    const float room = box - lw - rw - cap_gap * 2.f - 24.f * k;
    float px = 22.f * k, total = 0.f, widths[TabCount], places[TabCount];
    for (;; px -= k) {   // (all of them on the bar: smaller words if need be)
        total = -gap;
        for (int i = 0; i < count; ++i) total += (widths[i] = Measure(Bold, px, names[i]).x + pad * 2.f) + gap;
        if (total <= room || px <= 10.f * k) break;
    }
    float x = (x0 + x1 - total) * .5f;
    const float y = (bar - plate) * .5f;
    ButtonCap(draw, {x - cap_gap - lw, (bar - cap) * .5f}, cap, left);
    ButtonCap(draw, {x + total + cap_gap, (bar - cap) * .5f}, cap, right);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    for (int i = 0; i < count; ++i) {
        places[i] = x;
        ImGui::SetCursorScreenPos({x, 0.f});
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##tab", {widths[i], bar})) tab = i;
        if (ImGui::IsItemHovered() && i != tab) draw->AddRectFilled({x, y}, {x + widths[i], y + plate}, Color(White, .18f), plate * .5f);
        ImGui::PopID();
        x += widths[i] + gap;
    }
    ImGui::PopItemFlag();
    static float plate_x = -1.f, plate_w = 0.f, plate_k = 0.f;   // (in the box's units, so that a resized window doesn't send it sliding)
    const float want_x = (places[tab] - x0) / k, want_w = widths[tab] / k;
    if (appearing || plate_k != k) plate_x = want_x, plate_w = want_w, plate_k = k;
    plate_x += (want_x - plate_x) * Ease();
    plate_w += (want_w - plate_w) * Ease();
    const float plate_at = x0 + plate_x * k;
    draw->AddRectFilled({plate_at, y}, {plate_at + plate_w * k, y + plate}, Color(White), plate * .5f);
    for (int i = 0; i < count; ++i) {
        const ImVec2 z = Measure(Bold, px, names[i]);
        const bool on = i == tab && std::fabs(plate_at - places[i]) < widths[i] * .5f;
        Look::Text(draw, Bold, px, {places[i] + pad, y + (plate - z.y) * .5f}, Color(on ? RedBar : White), names[i]);
    }

    // The open page
    const bool fresh = appearing || tab != was || page_fresh;
    page_fresh = false;
    const float top = bar + 28.f * k, bottom = size.y - 50.f * k;
    ImGui::SetCursorScreenPos({x0 + 36.f * k, top});
    ImGui::BeginChild("##page", {box - 72.f * k, bottom - top}, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    Rows::Begin(names[tab], fresh);
    TouchPage();
    switch (tab) {
    case TabGame: PageGame(m); break;
    case TabCoop: PageCoop(m); break;
    case TabDisplay: PageDisplay(m); break;
    case TabHud: PageHud(m); break;
    case TabControls: PageControls(m); break;
    case TabMods: PageMods(m); break;
    case TabTextures: PageTextures(m); break;
    case TabCheats: PageCheats(m); break;
    case TabReport:
        if (fresh) Act(Kind::LauncherReportLogs);   // (the logs as they are now)
        PageReport(m);
        break;
    }
    Rows::End();
    ImGui::EndChild();

    // The buttons along the bottom, over a shade
    bool close = false;
    const ImVec4 shade = Rgb(0x0E0602);
    back->AddRectFilledMultiColor({0.f, size.y - 76.f * k}, {size.x, size.y - 46.f * k}, Color(shade, 0.f), Color(shade, 0.f), Color(shade, .88f), Color(shade, .88f));
    back->AddRectFilled({0.f, size.y - 46.f * k}, size, Color(shade, .88f));
    struct Prompt { std::string a, b; const char* label; };
    const Prompt prompts[] = {{"up", "down", "Choose"}, {"left", "right", "Change"}, {left, right, "Tabs"}, {Button("{Back}"), {}, l.active ? "Back" : "Close"}};
    const float lpx = 20.f * k, py = size.y - 12.f * k - cap;
    x = x1 - 36.f * k;
    for (int i = static_cast<int>(std::size(prompts)) - 1; i >= 0; --i) {
        const Prompt& p = prompts[i];
        const float aw = ButtonCap(draw, {}, cap, p.a, false), bw = p.b.empty() ? 0.f : 4.f * k + ButtonCap(draw, {}, cap, p.b, false);
        const ImVec2 z = Measure(Bold, lpx, p.label);
        const float w = z.x + 8.f * k + aw + bw;
        x -= w;
        Look::Text(draw, Bold, lpx, {x, py + (cap - z.y) * .5f}, Color(White), p.label);
        ButtonCap(draw, {x + z.x + 8.f * k, py}, cap, p.a);
        if (!p.b.empty()) ButtonCap(draw, {x + z.x + 12.f * k + aw, py}, cap, p.b);
        if (i + 1 == static_cast<int>(std::size(prompts))) {   // (a click on it closes)
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            ImGui::SetCursorScreenPos({x - 6.f * k, py - 6.f * k});
            close = ImGui::InvisibleButton("##close", {w + 12.f * k, cap + 12.f * k});
            ImGui::PopItemFlag();
        }
        x -= 26.f * k;
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // Video settings that make no preset are the player's own (set by hand, the Steam Deck button, an older version's
    // settings.ini): kept, so the Video preset row's Custom brings them back after a preset replaced them
    PlayerSettings& p = m.player;
    const EmulatorSettings& e = m.emulator;
    if (VideoPresetOf(p, e) < 0 &&
        (!p.custom_video || p.custom_resolution != e.resolution || p.custom_aniso != e.aniso ||
         p.custom_fsr != e.fsr || p.custom_frame_rate != p.frame_rate ||
         p.custom_wide_culling != p.wide_culling || p.custom_power_saving != e.power_saving)) {
        p.custom_video = true;
        p.custom_resolution = e.resolution;
        p.custom_aniso = e.aniso;
        p.custom_fsr = e.fsr;
        p.custom_frame_rate = p.frame_rate;
        p.custom_wide_culling = p.wide_culling;
        p.custom_power_saving = e.power_saving;
        m.player_changed = true;
    }

    // Back out with B (the bottom face button), Start, Back or Escape when nothing is being typed or moved
    if (!busy && !Rows::Busy() && !ImGui::IsAnyItemActive()) {
        for (const ImGuiKey key : {ImGuiKey_GamepadFaceDown, ImGuiKey_Escape, ImGuiKey_GamepadBack, ImGuiKey_GamepadStart}) {
            close |= ImGui::IsKeyPressed(key, false);
        }
    }
    return !close;
}

} // namespace NL
