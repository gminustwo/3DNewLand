// Controller vibration (#17). The 3DS has none, so Super Mario 3D Land never asks for it: it comes from what the game
// does, as strong as the game makes it.
// - The camera's shakes (a ground pound's landing, Thwomps, Bowser, explosions): the game shakes its camera by shifting
//   the world's projection a little (pica_sw.c pica_world_aspect finds it in each world draw's uniforms and hands its
//   shift here, nl_rumble_lens). The shake is how far the shift moves from one picture of the world to the next: a steady
//   shift (stereoscopic 3D's eyes; the hit-stop when Mario is hurt, which holds the shake where it was for a second) is
//   none, and in stereoscopic 3D only its moves up and down count. Measured (2026-12-09, 1-1): a ground pound's landing
//   moves it 0.016, then 0.009, 0.014, ... over 0.4 s (each across as much as down); Mario hurt, 0.016 at the hit, the
//   rest of that shake after the hit-stop.
// - Pulses from the game's code (nl_rumble_pulse): a life taken (0x138c38, screen.cpp), Mario hurt.
// The main thread asks for the motors' strengths each frame (nl_rumble_motors, video.c), which hands them to the pad used
// last. Nothing while the settings menu is open or the game is not in play (a menu, a cutscene keeps its shakes).
// Settings: Vibration on or off and its strength (PlayerSettings::rumble, rumble_strength). PWR_NL_RUMBLELOG=1 logs the
// shift and the motors whenever they change.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "nl.h"
#include "nl/presentation.h"

namespace {
std::atomic<float> lens_x{0.f}, lens_y{0.f};   // the world projection's shift last found (renderer): down the screen, across
std::atomic<unsigned> lens_seq{0};             // bumped with each new value
struct Pulse {
    std::atomic<float> low{0.f}, high{0.f};    // motor strengths 0..1
    std::atomic<double> until{0.0};            // the clock (s) it ends at
};
Pulse pulse;
double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
int Log() {
    static const int on = std::getenv("PWR_NL_RUMBLELOG") != nullptr;
    return on;
}
}  // namespace

extern "C" void nl_rumble_lens(float down, float across) {
    lens_x.store(down, std::memory_order_relaxed);
    lens_y.store(across, std::memory_order_relaxed);
    lens_seq.fetch_add(1, std::memory_order_relaxed);
}

// a pulse of these strengths (0..1) for ms milliseconds, from any thread; a stronger one in progress stays
extern "C" void nl_rumble_pulse(float low, float high, int ms, const char* why) {
    const double now = Now(), until = now + ms / 1000.0;
    if (now < pulse.until.load(std::memory_order_relaxed) &&
        pulse.low.load(std::memory_order_relaxed) + pulse.high.load(std::memory_order_relaxed) > low + high) {
        return;
    }
    pulse.low.store(low, std::memory_order_relaxed);
    pulse.high.store(high, std::memory_order_relaxed);
    pulse.until.store(until, std::memory_order_relaxed);
    if (Log()) std::fprintf(stderr, "[input] rumble pulse: %s (%.2f, %.2f, %d ms)\n", why, low, high, ms);
}

// Mario's death: as it begins (screen.cpp's hook), else when his life is taken (0x138c38, the end of the death's scene
// about a second later: a death the first did not see)
extern "C" void nl_rumble_death(int life_taken) {
    static std::atomic<double> began{-1e9};
    const double now = Now();
    if (life_taken && now - began.load(std::memory_order_relaxed) < 5.0) return;
    if (!life_taken) began.store(now, std::memory_order_relaxed);
    nl_rumble_pulse(1.f, 1.f, 450, life_taken ? "Mario's life taken" : "Mario died");
}

// The motors' strengths now (0..65535 each; main thread, once a frame): `play` when the game is in play
extern "C" void nl_rumble_motors(int play, int stereo, unsigned* low, unsigned* high) {
    namespace P = NL::Presentation;
    const double now = Now();
    // the shake: the shift's move since the world's last different shift (held 0.1 s, then fading)
    static double last, moved_at;
    static float px, py, shake;
    static unsigned seen;
    const double dt = last > 0 ? std::min(now - last, 0.1) : 0.0;
    last = now;
    const float x = lens_x.load(std::memory_order_relaxed), y = stereo ? 0.f : lens_y.load(std::memory_order_relaxed);
    const unsigned seq = lens_seq.load(std::memory_order_relaxed);
    if (seq != seen && (x != px || y != py)) {   // (a world drawn since, its camera shifted otherwise)
        const float s = std::hypot(x - px, y - py);
        if (seen && s >= shake) { shake = s; moved_at = now; }
        px = x; py = y;
    }
    seen = seq;
    if (now - moved_at > 0.1) shake *= static_cast<float>(std::exp(-dt / 0.06));
    const float strength = P::rumble.load(std::memory_order_relaxed) ? P::rumble_strength.load(std::memory_order_relaxed) : 0.f;
    // a shift of SHAKE_FULL (in the projection's units) or more: the motors at full; below SHAKE_MIN: nothing
    constexpr float ShakeMin = 0.002f, ShakeFull = 0.03f;
    const float sk = std::clamp((shake - ShakeMin) / (ShakeFull - ShakeMin), 0.f, 1.f);
    float lo = sk, hi = sk * 0.6f;
    if (now < pulse.until.load(std::memory_order_relaxed)) {
        lo = std::max(lo, pulse.low.load(std::memory_order_relaxed));
        hi = std::max(hi, pulse.high.load(std::memory_order_relaxed));
    }
    if (!play) lo = hi = 0.f;
    lo = std::clamp(lo * strength, 0.f, 1.f);
    hi = std::clamp(hi * strength, 0.f, 1.f);
    *low = static_cast<unsigned>(lo * 65535.f + .5f);
    *high = static_cast<unsigned>(hi * 65535.f + .5f);
    if (Log()) {
        static unsigned plo = ~0u, phi = ~0u;
        static float lx = 1e9f, ly = 1e9f;
        if (*low != plo || *high != phi || x != lx || y != ly) {
            std::fprintf(stderr, "[input] rumble: shift %.4f %.4f shake %.4f -> motors %u %u%s\n", x, y, shake, *low, *high,
                         play ? "" : " (not in play)");
            plo = *low; phi = *high; lx = x; ly = y;
        }
    }
}
