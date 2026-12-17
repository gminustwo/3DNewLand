// Co-op: a second player in a course, Luigi beside Mario (PWR_NL_COOP=1; a prototype: his pad is a test script).
//
// The game has one player: an object its stage makes, sets up (its initSpecial) and registers with the application
// (Register), which everything else asks for through one accessor (GetPlayer). Here a second one is made the same way
// right before the first is registered, with who = 1 so the game's own choice of model (IsLuigi) gives him Luigi's.
// The stage then runs both as it runs any actor. Whatever a player's own code asks while it runs (the accessor, the
// pad, IsLuigi) is answered for that player: its functions run nested, with `who` and the pad set for it.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "cpu.h"
#include "nl.h"
extern "C" {
#include "kernel.h"
}

namespace {

constexpr uint32_t Register = 0x276868;
// Where a course's setup registers its player: the call returns there, r6 is the scene, and its stack's +0x38 is what the
// player was set up with. (The title's returns to 0x125aa8, a Toad House's to 0x17f3b4; a third to 0x31b0f4: alone there.)
constexpr uint32_t CourseRegisters = 0x12355c, CourseInfo = 0x38;
constexpr uint32_t GetPlayer = 0x189158, IsLuigi = 0x277ce4;
constexpr uint32_t New = 0x2932a8, Construct = 0x2768a4, InitInfo = 0x27687c, GetTrans = 0x280284;
constexpr uint32_t PlayerSize = 0x15c, InitSpecial = 0x60;           // (its place in the class's table)
constexpr uint32_t GetPad = 0x24edd0;                                // a port's pad (its buttons and sticks)
constexpr uint32_t Movement = 0x132a58, Control = 0x1326fc, AttackSensor = 0x130430, ReceiveMsg = 0x1302c4;

uint32_t player1, player2;
bool twin;              // (a test, PWR_NL_COOP=2: the second player is the same brother as the first)
thread_local int who;   // whose code this thread runs: 0 the game's player, 1 the second

bool Valid(uint32_t a) { return a >= 0x00100000 && !(a & 3) && k_region_state(a) != 0; }

// One of the game's functions, run to its end from a hook; the CPU is put back, its r0 is the answer.
uint32_t Run(CPU* c, uint32_t function, uint32_t r0, uint32_t r1 = 0, uint32_t r2 = 0, uint32_t room = 0x40) {
    const CPU at = *c;
    c->r[0] = r0; c->r[1] = r1; c->r[2] = r2;
    c->r[13] = (at.r[13] - room) & ~7u;
    c->r[14] = EXIT_MAGIC;
    c->r[15] = function;
    c->thumb = 0;
    rt_run(c);
    const uint32_t r = c->r[0];
    *c = at;
    return r;
}

float Float(uint32_t a) { const uint32_t v = rd32(a); float f; std::memcpy(&f, &v, 4); return f; }
void SetFloat(uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); wr32(a, v); }

// ---- the second player's pad: the game's pad object changed while his code runs, and put back ----
constexpr uint32_t PadWords = 0x160 / 4, PadIdle = 0x108 / 4;   // (PadIdle: frames since the last button)
void PadTell(uint32_t pad) {   // (finding its fields: PWR_NL_COOP_PADLOG=1, the words that changed)
    static const bool on = std::getenv("PWR_NL_COOP_PADLOG") != nullptr;
    static uint32_t last[PadWords];
    static int told;
    if (!on || !pad || told >= 80) return;
    char line[1024]; int n = 0;
    for (uint32_t i = 0; i < PadWords; ++i) {
        const uint32_t now = rd32(pad + 4 * i);
        if (now == last[i]) continue;
        last[i] = now;
        if (i != PadIdle && n < 900) n += std::snprintf(line + n, sizeof line - n, " +%x=%08x", 4 * i, now);
    }
    if (!n) return;
    ++told;
    std::fprintf(stderr, "[coop] pad:%s\n", line);
}

// A player's own function: run nested as that player, then back to its caller.
void AsPlayer(CPU* c) {
    const uint32_t self = c->r[0];
    if (!player2) return;
    const int want = self == player2 ? 1 : self == player1 ? 0 : who;
    if (want == who) return;
    const int before = who;
    const CPU at = *c;
    who = want;
    c->r[14] = EXIT_MAGIC;
    rt_run(c);
    who = before;
    const uint32_t r0 = c->r[0], r1 = c->r[1];
    *c = at;
    c->r[0] = r0; c->r[1] = r1;
    c->r[15] = at.r[14] & ~1u;
    c->thumb = at.r[14] & 1;
}

void MovementHook(CPU* c) {
    const uint32_t self = c->r[0];
    if (self == player1 && who == 0) PadTell(Run(c, GetPad, 0));
    static int frames;
    if (player2 && self == player2 && who == 0 && ++frames % 60 == 1 && frames < 1800) {
        const uint32_t a = Run(c, GetTrans, player1), b = Run(c, GetTrans, player2);
        if (Valid(a) && Valid(b))
            std::fprintf(stderr, "[coop] frame %d: Mario at %.0f %.0f %.0f, Luigi at %.0f %.0f %.0f\n", frames, Float(a), Float(a + 4),
                         Float(a + 8), Float(b), Float(b + 4), Float(b + 8));
    }
    AsPlayer(c);
}

void RegisterHook(CPU* c) {
    if (who) return;
    player1 = c->r[0];
    player2 = 0;
    const bool course = c->r[14] == CourseRegisters;
    std::fprintf(stderr, "[coop] a scene's player registered from %08x%s\n", c->r[14], course ? "" : ": he stays alone");
    if (!course || !Valid(player1)) return;
    const uint32_t stage = c->r[6], info = c->r[13] + CourseInfo;
    const uint32_t named = Valid(stage) ? rd32(stage + 0x20) : 0, name = Valid(named) ? rd32(named + 8) : 0;
    const uint32_t made = Run(c, New, PlayerSize, stage);
    if (!Valid(made)) { std::fprintf(stderr, "[coop] no memory for a second player\n"); return; }
    who = 1;
    Run(c, Construct, made, name);
    const uint32_t mine = (c->r[13] - 0x20) & ~7u;   // (12 bytes of the stack: the player's own setup)
    const CPU at = *c;
    c->r[13] = mine - 0x20;
    Run(c, InitInfo, mine);
    player2 = made;   // (the accessor answers with him from here on)
    Run(c, rd32(rd32(made) + InitSpecial), made, info, mine);
    *c = at;
    who = 0;
    const uint32_t trans = Run(c, GetTrans, made), property = rd32(rd32(made + 0x74));
    if (Valid(trans)) SetFloat(trans, Float(trans) + 100.0f);
    if (Valid(property)) SetFloat(property, Float(property) + 100.0f);
    std::fprintf(stderr, "[coop] a second player made: %08x beside %08x\n", made, player1);
}

// The scene's lists of what it updates and draws each have a fixed room, made for one player ("player [Movement]" holds
// 1): the rows a player's actors, shadows and silhouettes go into, doubled. {the row's room, as the game has it}
struct Room { uint32_t at, had; };
constexpr Room Rooms[] = {
    {0x3a916c, 1}, {0x3a917c, 8}, {0x3a918c, 8}, {0x3a919c, 32}, {0x3a91ac, 8},                  // updates: the player's
    {0x3a924c, 16}, {0x3a925c, 8}, {0x3a926c, 8}, {0x3a927c, 32}, {0x3a928c, 8},                 // silhouettes, shadows
    {0x3a941c, 8}, {0x3a943c, 32}, {0x3a944c, 16}, {0x3a94fc, 8},                                // draws: the same
    {0x3a952c, 8}, {0x3a953c, 8}, {0x3a954c, 32}, {0x3a955c, 8},
};
bool MoreRoom() {
    for (const Room& r : Rooms) if (rd32(r.at) != r.had) return false;
    for (const Room& r : Rooms) wr32(r.at, 2 * r.had);
    return true;
}

}  // namespace

extern "C" void nl_coop_install(void) {
    const char* on = std::getenv("PWR_NL_COOP");
    if (!on) return;
    twin = std::atoi(on) == 2;
    // bl to the application's getter after the push (Register, GetPlayer); the class's table has the functions hooked
    constexpr uint32_t Table = 0x3c6828;
    if (rd32(Table + 0x1c) != Movement || rd32(Table + 0x4c) != Control || rd32(Table + 0x30) != AttackSensor ||
        rd32(Table + 0x34) != ReceiveMsg || rd32(Register) != 0xE92D4010u || rd32(GetPlayer + 4) != 0xE92D4010u || !MoreRoom()) {
        std::fprintf(stderr, "[coop] the player's code is not where it was expected: no second player\n");
        return;
    }
    bool ok = rt_add_call_hook(Register, RegisterHook) && rt_add_call_hook(Movement, MovementHook);
    for (const uint32_t f : {Control, AttackSensor, ReceiveMsg}) ok = ok && rt_add_call_hook(f, AsPlayer);
    ok = ok && rt_add_call_hook(GetPlayer, [](CPU* c) {
        if (who && player2) { c->r[0] = player2; c->r[15] = c->r[14]; }
    });
    ok = ok && rt_add_call_hook(IsLuigi, [](CPU* c) {
        if (who && !twin) { c->r[0] = 1; c->r[15] = c->r[14]; }
    });
    std::fprintf(stderr, ok ? "[coop] on: a second player in every course\n" : "[coop] no room for its hooks\n");
}
