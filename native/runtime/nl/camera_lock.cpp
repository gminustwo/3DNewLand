// "Camera keeps to Mario" (3dnewland, #51). Each frame of a course the game moves its camera first (CameraDirector::update)
// and Mario after it, so a picture shows him where he is now with the camera where he was: as he runs he is a step ahead of
// the middle, and as he stops the camera catches up. With the setting on, the camera's step for the next frame is made at
// the end of this one, once everything has moved, and left out as the next frame starts: the same steps in the same order,
// and nothing in the game sees another camera than it would have, but the picture has the camera that goes with it.
// Off in an online session: both sides' games go through the same steps at the same moments there.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "nl.h"
#include "nl/presentation.h"
#include "cpu.h"
#include "release.h"

extern "C" unsigned g_pica_ui_frame;   // pica.c: the pictures the game has finished

namespace {

namespace P = NL::Presentation;

GameAddrOnce PlayCourse{0x27753c}, PlayHouse{0x2775d0};   // StageScene's and KinopioHouseScene's updatePlay: the camera, then all actors...
GameAddrOnce Counters{0x277630};                          // ...then the counters (CounterHolder::update): everyone has moved
GameAddrOnce Camera{0x27768c};                            // CameraDirector::update
GameAddrOnce PlayerPos{0x27a5c4};
constexpr uint32_t LookAt = 0x40;                         // a camera's point looked at (sead::LookAtCamera)
constexpr uint32_t Started = 0x40;                        // its flag: a camera was started, to be taken without easing

enum { None, Playing, Moving };   // a play frame has begun; its camera's step is over
int phase;
uint32_t director;                // the scene's, in this frame
uint32_t stepped;                 // whose next step is made already (0: none's)...
unsigned made;                    // ...and the picture it was made in
bool again;                       // the step made here

bool Wanted() { return P::camera_lock.load(std::memory_order_relaxed) && !nl_coop_holding(); }

void PlayHook(CPU*) { phase = Playing; }

uint32_t Run(CPU* c, uint32_t function, uint32_t r0) {
    const CPU at = *c;
    again = true;
    c->r[0] = r0;
    c->r[13] = (at.r[13] - 0x40) & ~7u;
    c->r[14] = EXIT_MAGIC;
    c->r[15] = function;
    c->thumb = 0;
    rt_run(c);
    const uint32_t r = c->r[0];
    *c = at;
    again = false;
    return r;
}

void CameraHook(CPU* c) {
    if (again) return;
    const bool ahead = stepped == c->r[0] && g_pica_ui_frame - made <= 2 && !rd8(c->r[0] + Started);
    stepped = 0;
    if (phase == Playing) { phase = Moving; director = c->r[0]; }
    if (!ahead) return;
    c->r[15] = c->r[14] & ~1u;
    c->thumb = c->r[14] & 1;
}

void CountersHook(CPU* c) {
    if (phase != Moving) return;
    phase = None;
    if (Wanted()) {
        Run(c, Camera, director);
        stepped = director;
        made = g_pica_ui_frame;
    }
    static const bool tell = std::getenv("PWR_NL_CAMERA_TELL") != nullptr;   // (a test) what the camera looks at, from Mario
    if (!tell) return;
    const uint32_t mario = Run(c, PlayerPos, 0), look = rd32(director + 4) + LookAt;
    const auto at = [](uint32_t a) { const uint32_t v = rd32(a); float f; std::memcpy(&f, &v, 4); return f; };
    std::fprintf(stderr, "camera: Mario %.1f %.1f %.1f, looks at %.1f %.1f %.1f from him, stands at %.1f %.1f %.1f\n", at(mario), at(mario + 4), at(mario + 8),
                 at(look) - at(mario), at(look + 4) - at(mario + 4), at(look + 8) - at(mario + 8), at(look - 12), at(look - 8), at(look - 4));
}

}  // namespace

extern "C" void nl_camera_lock_install(void) {
    if (!PlayCourse || !PlayHouse || !Counters || !Camera || (rd32(Camera) & 0xFFFF0000u) != 0xE92D0000u) {
        std::fprintf(stderr, "nl: the camera's step is not where it was expected: \"Camera keeps to Mario\" does nothing\n");
        return;
    }
    if (!rt_add_call_hook(PlayCourse, PlayHook) || !rt_add_call_hook(PlayHouse, PlayHook) || !rt_add_call_hook(Camera, CameraHook) ||
        !rt_add_call_hook(Counters, CountersHook)) std::fprintf(stderr, "nl: no room for the camera's hooks\n");
}
