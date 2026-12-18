// The player's settings for 3dnewland: the emulator-based build's PlayerSettings (src/nl/overlay.h) in the same file
// and keys (user/nl/settings.ini [General], written by the launcher and the overlay), held by the same overlay
// (overlay_host.cpp) and published to the same shared state (src/nl/presentation.h, cheats.h, frame_rate.h).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "dump.h"
#include "ini.h"
#include "log.h"
#include "nl.h"
#include "nl/cheats.h"
#include "nl/frame_rate.h"
#include "nl/overlay.h"
#include "nl/presentation.h"

namespace NL {

void PlayerSettings::Load(const std::string& path) {
    const NlIni::File file(path);
    const auto flag = [&](const char* key, bool& value) { value = file.Bool("General", key, value); };
    const auto number = [&](const char* key, float& value) {
        value = static_cast<float>(file.Number("General", key, value));
    };
    flag("widescreen", widescreen);
    flag("ultrawide", ultrawide);
    ultrawide = ultrawide && widescreen;   // it widens the 16:9 view: never on without it (the Display tab keeps to that)
    flag("fill_16_10", fill_16_10);
    fill_16_10 = fill_16_10 && widescreen;   // the same: it keeps 16:9's width
    flag("aspect_4_3", aspect_4_3);
    number("camera_zoom", camera_zoom);
    camera_zoom = std::clamp(camera_zoom, CameraZoomMin, CameraZoomMax);
    flag("wide_culling", wide_culling);
    number("hud_scale", hud_scale);
    number("hud_opacity", hud_opacity);
    flag("show_minimap", show_minimap);
    number("minimap_size", minimap_size);
    number("minimap_opacity", minimap_opacity);
    number("minimap_brightness", minimap_brightness);
    flag("show_counters", show_counters);
    flag("show_abilities", show_abilities);
    flag("hud_within_16_9", hud_within_16_9);
    flag("show_hud", show_hud);
    for (std::size_t i = 0; i < hud_place.size(); i++) {   // (#19: the HUD tab's grid)
        const int v = static_cast<int>(file.Number("General", HudKeys[i], hud_place[i]));
        if (v >= Presentation::HudHidden && v < Presentation::HudPlaces) hud_place[i] = v;
    }
    number("panel_scale", panel_scale);
    flag("fit_pause", fit_pause);
    number("menu_backdrop", menu_backdrop);
    flag("control_hints", control_hints);
    number("menu_scale", menu_scale);
    flag("show_fps", show_fps);
    frame_rate = static_cast<int>(file.Number("General", "frame_rate", frame_rate));
    if (std::find(FrameRate::Choices.begin(), FrameRate::Choices.end(), frame_rate) == FrameRate::Choices.end()) {
        frame_rate = 60;
    }
    number("bloom", bloom);
    bloom = std::clamp(bloom, 0.f, 1.f);
    flag("hdr", hdr);
    number("hdr_peak", hdr_peak);
    number("hdr_paper", hdr_paper);
    flag("fxaa", fxaa);
    flag("smooth_packs", smooth_packs);
    number("brightness", brightness);
    number("contrast", contrast);
    number("saturation", saturation);
    brightness = std::clamp(brightness, .5f, 1.5f);
    contrast = std::clamp(contrast, .5f, 1.5f);
    saturation = std::clamp(saturation, .5f, 1.5f);
    stereo = std::clamp(static_cast<int>(file.Number("General", "stereo", stereo)), 0, static_cast<int>(StereoNames.size()) - 1);
    number("stereo_depth", stereo_depth);
    stereo_depth = std::clamp(stereo_depth, StereoDepthMin, 1.f);
    flag("stereo_swap", stereo_swap);
    flag("fog", fog);
    flag("touch_controls", touch_controls);
    flag("rumble", rumble);
    number("rumble_strength", rumble_strength);
    rumble_strength = std::clamp(rumble_strength, RumbleStrengthMin, RumbleStrengthMax);
    flag("unlock_galleries", unlock_galleries);
    flag("unlock_fusion_mode", unlock_fusion_mode);
    flag("unlock_hard_mode", unlock_hard_mode);
    flag("fusion_suit", fusion_suit);
    flag("infinite_energy", infinite_energy);
    flag("stop_timer", stop_timer);
    flag("infinite_lives", infinite_lives);
    flag("invincible", invincible);
    flag("infinite_missiles", infinite_missiles);
    flag("infinite_aeion", infinite_aeion);
    damage_taken = Cheats::DamageChoice(Cheats::DamageTakenChoices,
                                        static_cast<int>(file.Number("General", "damage_taken", damage_taken)));
    damage_dealt = Cheats::DamageChoice(Cheats::DamageDealtChoices,
                                        static_cast<int>(file.Number("General", "damage_dealt", damage_dealt)));
    language = static_cast<int>(file.Number("General", "language", language));
    if (std::none_of(Languages.begin(), Languages.end(), [&](const Language& l) { return l.value == language; })) {
        language = 1;   // English
    }
    flag("two_players", two_players);
    flag("online_direct", online_direct);
    online_name = file.String("General", "online_name", online_name);
    flag("online_public", online_public);
    flag("discord_presence", discord_presence);
    flag("randovania_lan", randovania_lan);
    flag("original_3ds", original_3ds);
    flag("skip_launcher", skip_launcher);
    flag("custom_video", custom_video);
    custom_resolution =std::clamp(static_cast<int>(file.Number("General", "custom_resolution", custom_resolution)), 0, 10);
    custom_aniso = AnisoChoice(static_cast<int>(file.Number("General", "custom_aniso", custom_aniso)));
    flag("custom_fsr", custom_fsr);
    flag("custom_wide_culling", custom_wide_culling);
    flag("custom_power_saving", custom_power_saving);
    custom_frame_rate = static_cast<int>(file.Number("General", "custom_frame_rate", custom_frame_rate));
    if (std::find(FrameRate::Choices.begin(), FrameRate::Choices.end(), custom_frame_rate) == FrameRate::Choices.end()) {
        custom_frame_rate = 60;
    }
}

void PlayerSettings::Save(const std::string& path) const {
    NlIni::File file(path);
    const auto flag = [&](const char* key, bool value) { file.SetBool("General", key, value); };
    const auto number = [&](const char* key, double value) { file.SetNumber("General", key, value); };
    flag("widescreen", widescreen);
    flag("ultrawide", ultrawide);
    flag("fill_16_10", fill_16_10);
    flag("aspect_4_3", aspect_4_3);
    number("camera_zoom", camera_zoom);
    flag("wide_culling", wide_culling);
    number("hud_scale", hud_scale);
    number("hud_opacity", hud_opacity);
    flag("show_minimap", show_minimap);
    number("minimap_size", minimap_size);
    number("minimap_opacity", minimap_opacity);
    number("minimap_brightness", minimap_brightness);
    flag("show_counters", show_counters);
    flag("show_abilities", show_abilities);
    flag("hud_within_16_9", hud_within_16_9);
    flag("show_hud", show_hud);
    for (std::size_t i = 0; i < hud_place.size(); i++) number(HudKeys[i], hud_place[i]);
    number("panel_scale", panel_scale);
    flag("fit_pause", fit_pause);
    number("menu_backdrop", menu_backdrop);
    flag("control_hints", control_hints);
    number("menu_scale", menu_scale);
    flag("show_fps", show_fps);
    number("frame_rate", frame_rate);
    number("bloom", bloom);
    flag("hdr", hdr);
    number("hdr_peak", hdr_peak);
    number("hdr_paper", hdr_paper);
    flag("fxaa", fxaa);
    flag("smooth_packs", smooth_packs);
    number("brightness", brightness);
    number("contrast", contrast);
    number("saturation", saturation);
    number("stereo", stereo);
    number("stereo_depth", stereo_depth);
    flag("stereo_swap", stereo_swap);
    flag("fog", fog);
    flag("touch_controls", touch_controls);
    flag("rumble", rumble);
    number("rumble_strength", rumble_strength);
    flag("unlock_galleries", unlock_galleries);
    flag("unlock_fusion_mode", unlock_fusion_mode);
    flag("unlock_hard_mode", unlock_hard_mode);
    flag("fusion_suit", fusion_suit);
    flag("infinite_energy", infinite_energy);
    flag("stop_timer", stop_timer);
    flag("infinite_lives", infinite_lives);
    flag("invincible", invincible);
    flag("infinite_missiles", infinite_missiles);
    flag("infinite_aeion", infinite_aeion);
    number("damage_taken", damage_taken);
    number("damage_dealt", damage_dealt);
    number("language", language);
    flag("two_players", two_players);
    flag("online_direct", online_direct);
    file.SetString("General", "online_name", online_name);
    flag("online_public", online_public);
    flag("discord_presence", discord_presence);
    flag("randovania_lan", randovania_lan);
    flag("original_3ds", original_3ds);
    flag("skip_launcher", skip_launcher);
    flag("custom_video", custom_video);
    number("custom_resolution", custom_resolution);
    number("custom_aniso", custom_aniso);
    flag("custom_fsr", custom_fsr);
    number("custom_frame_rate", custom_frame_rate);
    flag("custom_wide_culling", custom_wide_culling);
    flag("custom_power_saving", custom_power_saving);
    if (!file.Save()) std::fprintf(stderr, "nl: could not write %s\n", path.c_str());
}

} // namespace NL

namespace {
std::string settings_path;
}

extern "C" int nl_settings_load(const char* path) {
    settings_path = path ? path : "";
    std::FILE* f = path ? std::fopen(path, "rb") : nullptr;
    if (f) std::fclose(f);
    NL::PlayerSettings p;
    if (f) p.Load(settings_path);
    NL::GetOverlay().SetPlayerSettings(p);   // publishes them (presentation, extras, frame rate)
    std::fprintf(stderr, "nl: settings %s%s (extras %#x)\n", path ? path : "(none)", f ? "" : " not found, defaults",
                 NL::Cheats::enabled.load());
    if (f) log_settings_file(path);   // all of them, for the log (log.c)
    return f ? 0 : -1;
}

extern "C" int nl_settings_frame_rate(void) {
    return NL::GetOverlay().GetPlayerSettings().AsPlayed().frame_rate;
}

extern "C" int nl_settings_randovania_lan(void) {   // (soc.c: read when the game's server binds)
    return NL::GetOverlay().GetPlayerSettings().randovania_lan;
}

extern "C" int nl_settings_wide_culling(void) {
    return NL::GetOverlay().GetPlayerSettings().AsPlayed().wide_culling;
}

// main.c: 4:3 mode as the game starts (not in 3DS mode): its window opens 4:3
extern "C" int nl_settings_aspect_4_3(void) {
    return NL::GetOverlay().GetPlayerSettings().AsPlayed().aspect_4_3;
}

// main.c, once the settings are read: 3DS mode when the player's setting has it. Published again as played
// (PlayerSettings::AsPlayed: the 3DS's 5:3 view); main.c then gives video.c the two screens. The player's own settings
// stay as they are, and are saved as they are; the video and texture settings apply as usual.
extern "C" int nl_original_3ds_start(void) {
    auto& overlay = NL::GetOverlay();
    const NL::PlayerSettings p = overlay.GetPlayerSettings();
    if (!p.original_3ds) return 0;
    NL::Presentation::original.store(true, std::memory_order_relaxed);
    overlay.SetPlayerSettings(p);   // (publishes them as played)
    std::fprintf(stderr, "nl: 3DS mode: both screens (top above bottom) in the 3DS's 5:3 view, the HUD on the touch "
                         "screen (widescreen, ultrawide, 16:10 and the camera zoom left off)\n");
    return 1;
}

extern "C" int nl_settings_language(void) {
    if (g_release == NL_JAPAN) return 0;   // the Japanese game: Japanese, its one language (the setting is the others')
    return NL::GetOverlay().GetPlayerSettings().language;
}

extern "C" int nl_settings_region(void) {
    if (g_release == NL_EUROPE) return 2;   // the European and Japanese games: their own region (cfg's codes)
    if (g_release == NL_JAPAN) return 0;
    const int language = nl_settings_language();
    for (const auto& l : NL::Languages) {
        if (l.value == language) return l.european ? 2 : 1;   // Europe, else the game's own (USA)
    }
    return 1;
}

extern "C" int nl_settings_save(void) {
    if (settings_path.empty()) return -1;
    char* before = log_read_text(settings_path.c_str());   // what this save changed, for the log (log.c)
    NL::GetOverlay().GetPlayerSettings().Save(settings_path);
    char* after = log_read_text(settings_path.c_str());
    log_settings_changes(before, after);
    std::free(before);
    std::free(after);
    return 0;
}

/// The renderer's view of the player's picture settings (pica_vk.c, video.c).
extern "C" float nl_bloom(void) {
    return 1.f;   // (3DNewLand: msr2ds's Bloom row is not offered, and its glow pass is Samus Returns': the game's own)
}

/// (#13) the game's distance fog drawn (pica_vk.c, pica_gl.c, pica_sw.c)
extern "C" int nl_fog(void) {
    return NL::Presentation::fog.load(std::memory_order_relaxed);
}

/// FXAA on the game's picture (video.c, video_gl.c)
extern "C" int nl_fxaa(void) {
    return NL::Presentation::fxaa.load(std::memory_order_relaxed);
}

/// Texture packs' textures filtered smoothly (pica_vk.c, pica_gl.c sampler_for)
extern "C" int nl_smooth_packs(void) {
    return NL::Presentation::smooth_packs.load(std::memory_order_relaxed);
}

/// The picture's brightness, contrast and saturation (1 = as drawn); 1 when all three are as drawn
extern "C" int nl_grade(float* v) {
    namespace P = NL::Presentation;
    v[0] = P::brightness.load(std::memory_order_relaxed);
    v[1] = P::contrast.load(std::memory_order_relaxed);
    v[2] = P::saturation.load(std::memory_order_relaxed);
    v[3] = 0.f;
    return v[0] == 1.f && v[1] == 1.f && v[2] == 1.f ? 0 : 1;
}

/// Stereoscopic 3D (#17): the mode (0 off), the 3DS's 3D slider and the eyes swapped (gsp.c, video.c)
extern "C" int nl_stereo(float* depth, int* swap) {
    namespace P = NL::Presentation;
    *depth = P::stereo_depth.load(std::memory_order_relaxed);
    *swap = P::stereo_swap.load(std::memory_order_relaxed);
    return P::stereo.load(std::memory_order_relaxed);
}

extern "C" int nl_hdr(float* peak, float* paper) {
    namespace P = NL::Presentation;
    *peak = P::hdr_peak.load(std::memory_order_relaxed);
    *paper = P::hdr_paper.load(std::memory_order_relaxed);
    return P::hdr.load(std::memory_order_relaxed);
}

extern "C" const char* nl_settings_file(void) {
    return settings_path.c_str();
}
