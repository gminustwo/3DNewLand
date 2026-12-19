// Co-op: two players in a course, Mario and Luigi (the setting Two players; PWR_NL_COOP=1 for tests).
//
// The game has one player: an object its course makes, sets up (its initSpecial) and registers with the application
// (Register), which everything else asks for through one accessor (GetPlayer). Here a second one is made the same way
// right before the first is registered, with the game's own choice of model (IsLuigi) answered for the other brother.
// The scene then runs both as it runs any actor, its fixed lists given the room (Rooms). Who is meant when code asks for
// "the player": a player's own code, himself; any other actor, the nearer one in play; the scene, the interface and the
// camera's areas, the one still in play; the camera, the point between the two (its view widening as they part).
// A player who dies, or is left far behind, floats in a bubble by the other and comes back with a jump; the course starts
// again only when both are out.
//
// Everything a frame's outcome depends on is in the game's own memory (State, in the spare end of its constants' last
// page), so a save state has it, and two copies that start from one state and get the same inputs stay the same.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include "cpu.h"
#include "nl.h"
#include "same_math.h"
#include "nl/cheats.h"
#include "nl/overlay.h"
#include "nl/presentation.h"
extern "C" {
#include "kernel.h"
}

namespace {

// ---- the game (the North American game's addresses, the running release's wherever they are used: release.h) ----
GameAddrOnce Register{0x276868};
// Where a course's setup registers its player: the call returns there, r6 is the scene, and its stack's +0x38 is what the
// player was set up with. (The title's returns to 0x125aa8, a Toad House's to 0x17f3b4; a third to 0x31b0f4: alone there.)
GameAddrOnce CourseRegisters{0x12355c};
constexpr uint32_t CourseInfo = 0x38;
GameAddrOnce GetPlayerPos{0x27a5c4}, GetPlayer{0x189158}, IsLuigi{0x277ce4};
GameAddrOnce New{0x2932a8}, Construct{0x2768a4}, InitInfo{0x27687c}, PlayerTable{0x3c6828};
constexpr uint32_t PlayerSize = 0x15c, InitSpecial = 0x60;   // (+InitSpecial in the class's table)
GameAddrOnce ActorMovement{0x26df3c};   // what 258 of the 268 actor classes move by
GameAddrOnce Movement{0x132a58}, Control{0x1326fc}, AttackSensor{0x130430}, ReceiveMsg{0x1302c4};
GameAddrOnce TakeLife{0x138c38}, FatalHitTable{0x3cd9a8};
// A port's pad: GetPad answers with the recording the title's demo plays, and with none (0) in play, where the pad is the
// controllers' first (+4). Its fields: pressed now, let go now, held, the left stick (two floats, up to 1).
GameAddrOnce GetPad{0x24edd0}, Controllers{0x3e26bc};
constexpr uint32_t PadTrigger = 0, PadRelease = 4, PadHold = 0x10c, PadStick = 0x118, PadBytes = 0x130;
// A player's status object (+0x98) answers questions: the first, whether he is on the ground; the fifth, whether his death
// has begun. Its +8 is his action graph: the node he is in, whose +4 is the action.
constexpr uint32_t StatusAt = 0x98, OnGround = 0, Dying = 4, ActionSetup = 0x14, ActionTeardown = 0x18;

// The scene's lists of what it updates and draws each have a fixed room, made for one player ("player [Movement]" holds
// 1): the rows a player's actors, shadows and silhouettes go into, doubled. {the row's room, as the game has it}
struct Room { uint32_t at, had; };
constexpr Room Rooms[] = {
    {0x3a916c, 1}, {0x3a917c, 8}, {0x3a918c, 8}, {0x3a919c, 32}, {0x3a91ac, 8},                  // updates: the player's
    {0x3a924c, 16}, {0x3a925c, 8}, {0x3a926c, 8}, {0x3a927c, 32}, {0x3a928c, 8},                 // silhouettes, shadows
    {0x3a941c, 8}, {0x3a943c, 32}, {0x3a944c, 16}, {0x3a94fc, 8},                                // draws: the same
    {0x3a952c, 8}, {0x3a953c, 8}, {0x3a954c, 32}, {0x3a955c, 8},
};
bool MoreRoom() {   // (again after a save state is loaded: the game's constants are in it, as they were when it was made)
    for (const Room& r : Rooms) if (!Rel(r.at) || (rd32(Rel(r.at)) != r.had && rd32(Rel(r.at)) != 2 * r.had)) return false;
    for (const Room& r : Rooms) wr32(Rel(r.at), 2 * r.had);
    return true;
}

// ---- the state, in the game's memory ----
struct Player {
    uint32_t actor, pad, held;   // his object, his pad's (like the game's own), the buttons it held the frame before
    uint32_t normal;             // the action he is in when nothing happens: what a bubble puts him back to
    uint32_t bubble, dying, since, back;   // (back: the frame he last came out of a bubble)
};
struct State {
    uint32_t magic;
    Player p[2];
    uint32_t between;            // the point between the players (a vector of the game's)
    uint32_t frames, apart;      // the course's frames; how many of them the two have been far apart
    float share, widen;          // how much of the point between is the second player's; the camera's view, 1 the game's
    uint32_t buttons, circle;    // what the second player holds (HID's bits; the circle pad, x and y as 16 bits each)
    float last[2][3];            // where each player was as the frame before began (a pipe or a warp moves one far at once)
    uint32_t seen;               // last holds them
    uint32_t brothers;           // 1: the first player is Mario, 2: he is Luigi, 3: both the same (a test); 0: not known
};
// (every release's constants end before StateAt, in that same last page)
constexpr uint32_t StateAt = 0x3e0e60, StateEnd = 0x3e1000, Magic = 0x504F4F43;   // "COOP"
static_assert(StateAt + sizeof(State) <= StateEnd);
State& S() { return *reinterpret_cast<State*>(g_mem + StateAt); }
bool On() { return S().magic == Magic; }   // a course with two players

thread_local int who;            // whose code this thread runs: 0 the first player's (or no player's), 1 the second's
thread_local uint32_t asking;    // the actor whose code this thread runs (0: none, or a player)
thread_local bool moving;        // in a player's movement (run from here)
bool installed, twin;            // (twin: a test, PWR_NL_COOP=2: the second player is the same brother)
std::atomic<bool> wanted{false}; // two players in the courses entered from now on

// ---- memory and calls ----
extern "C" uint32_t g_text_hi;   // main.c: where the game's code ends
bool Code(uint32_t a) { return a >= 0x00100000 && a < g_text_hi && !(a & 3); }
bool Valid(uint32_t a) { return a >= 0x00100000 && !(a & 3) && k_region_state(a) != 0; }
float Float(uint32_t a) { const uint32_t v = rd32(a); float f; std::memcpy(&f, &v, 4); return f; }
void SetFloat(uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); wr32(a, v); }

// One of the game's functions, run to its end from a hook; the CPU is put back, its r0 is the answer.
uint32_t Run(CPU* c, uint32_t function, uint32_t r0 = 0, uint32_t r1 = 0, uint32_t r2 = 0) {
    const CPU at = *c;
    c->r[0] = r0; c->r[1] = r1; c->r[2] = r2;
    c->r[13] = (at.r[13] - 0x40) & ~7u;
    c->r[14] = EXIT_MAGIC;
    c->r[15] = function;
    c->thumb = 0;
    rt_run(c);
    const uint32_t r = c->r[0];
    *c = at;
    return r;
}
// The function just entered, run to its end from its own hook, then back to its caller with what it answered.
void RunThis(CPU* c) {
    const CPU at = *c;
    c->r[14] = EXIT_MAGIC;
    rt_run(c);
    const uint32_t r0 = c->r[0], r1 = c->r[1];
    *c = at;
    c->r[0] = r0; c->r[1] = r1;
    c->r[15] = at.r[14] & ~1u;
    c->thumb = at.r[14] & 1;
}
void Answered(CPU* c, uint32_t r0) {   // in place of the function just entered
    c->r[0] = r0;
    c->r[15] = c->r[14] & ~1u;
    c->thumb = c->r[14] & 1;
}

// ---- where the players are, and which one is meant ----
const char* Name(int p) { return p ? "player 2" : "player 1"; }
uint32_t Trans(uint32_t actor) {   // an actor's place: its pose keeper's first vector
    const uint32_t pose = Valid(actor) ? rd32(actor + 0x14) : 0;
    return Valid(pose) ? pose + 4 : 0;
}
uint32_t Property(int p) {   // a player's own: his place, front (+0xc), up (+0x18), speed (+0x24)
    const uint32_t held = rd32(S().p[p].actor + 0x74);
    return Valid(held) ? rd32(held) : 0;
}
float Apart(uint32_t a, uint32_t b) {   // the square of the distance between two actors
    const uint32_t p = Trans(a), q = Trans(b);
    if (!p || !q) return 1e30f;
    const float x = Float(p) - Float(q), y = Float(p + 4) - Float(q + 4), z = Float(p + 8) - Float(q + 8);
    return x * x + y * y + z * z;
}
bool InPlay(int p) { return !S().p[p].bubble && !S().p[p].dying; }
// The one the scene and the interface mean: the first in play, else the one not in a bubble.
int Lead() { return InPlay(0) ? 0 : InPlay(1) ? 1 : S().p[0].bubble ? 1 : 0; }
uint32_t Meant() {
    const uint32_t a = S().p[0].actor, b = S().p[1].actor;
    if (who) return b;
    if (moving) return a;
    if (asking && InPlay(0) && InPlay(1)) return Apart(asking, b) < Apart(asking, a) ? b : a;
    return Lead() ? b : a;
}
// The camera's own code asking where the player is (the helper its five classes share, and its states)
bool CameraAsks(uint32_t from) {
    struct Span { uint32_t lo, hi; };
    static constexpr Span Spans[] = {{0x25becc, 0x25c040}, {0x2529b4, 0x252ab0}, {0x2cfbb4, 0x2cfc10}, {0x36f9a0, 0x36fba0}, {0x263abc, 0x264040}};
    static const auto here = [] {   // (the running release's)
        std::array<Span, std::size(Spans)> at{};
        for (std::size_t i = 0; i < at.size(); ++i) at[i] = {Rel(Spans[i].lo), Rel(Spans[i].hi)};
        return at;
    }();
    for (const Span& s : here) if (from >= s.lo && from < s.hi) return true;
    return false;
}

// ---- the pads ----
uint32_t FirstPad() {
    const uint32_t all = rd32(Controllers), list = Valid(all) && rd32(all + 0xd0) ? rd32(all + 0xd8) : 0;
    const uint32_t first = Valid(list) ? rd32(list) : 0;
    return Valid(first) ? first + 4 : 0;
}
// The 3DS's buttons as the game's pad has them (sead's: A B C X Y Z, ..., Start, Select, L, R, Touch, the D-pad, the stick)
uint32_t PadBits(uint32_t hid, float x, float y) {
    static constexpr uint8_t To[12] = {0, 1, 12, 11, 19, 18, 16, 17, 14, 13, 3, 4};   // HID's A B Select Start Right Left Up Down R L X Y
    uint32_t bits = 0;
    for (int i = 0; i < 12; ++i) if (hid >> i & 1) bits |= 1u << To[i];
    if (y > 0.5f) bits |= 1u << 20;
    if (y < -0.5f) bits |= 1u << 21;
    if (x < -0.5f) bits |= 1u << 22;
    if (x > 0.5f) bits |= 1u << 23;
    return bits;
}
void FillPad(Player& p, uint32_t from, uint32_t hold, float x, float y) {
    std::memcpy(g_mem + p.pad, g_mem + from, PadBytes);   // (the rest as the game's pad has it)
    wr32(p.pad + PadTrigger, hold & ~p.held);
    wr32(p.pad + PadRelease, p.held & ~hold);
    wr32(p.pad + 8, 0);
    wr32(p.pad + PadHold, hold);
    SetFloat(p.pad + PadStick, x);
    SetFloat(p.pad + PadStick + 4, y);
    p.held = hold;
}

// ---- (a test) both players driven by the course's frame alone, and what they did in the log: two copies compared ----
// PWR_NL_COOP_SCRIPT=<seed>: every 12 to 43 frames another direction and other buttons, from the seed.
uint32_t script;
struct Driver {
    uint32_t seed = 0, until = 0, hold = 0;
    float x = 0, y = 0;
    void At(uint32_t frame) {
        if (frame < until) return;
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        static constexpr float D = 0.70710678f;
        static constexpr float Way[8][2] = {{1, 0}, {D, D}, {0, 1}, {-D, D}, {-1, 0}, {-D, -D}, {0, -1}, {D, -D}};
        const uint32_t r = seed, w = (r & 3) ? 1 + (r >> 4) % 3 : (r >> 4) & 7;   // mostly on into the course
        x = Way[w][0]; y = Way[w][1];
        hold = ((r >> 8) & 1 ? 0x2u : 0) | ((r >> 9) & 1 ? 0x10u : 0);   // jump, run
        until = frame + 12 + ((r >> 16) & 31);
    }
} driver[2];
uint32_t trail;
void ScriptStart() {
    driver[0] = Driver{}; driver[1] = Driver{};
    driver[0].seed = script * 2654435761u | 1; driver[1].seed = script * 40503u + 0x9e3779b9u;
    trail = 2166136261u;
    static int attempt;
    std::fprintf(stderr, "[coop] attempt %d\n", ++attempt);
}
void Tell() {   // where both are, every 30 frames, with a running hash of every frame (PWR_NL_COOP_TELL=1 without a script)
    const uint32_t a = Trans(S().p[0].actor), b = Trans(S().p[1].actor), n = S().frames;
    if (!a || !b) return;
    for (uint32_t k = 0; k < 12; k += 4) for (const uint32_t at : {a, b}) trail = (trail ^ rd32(at + k)) * 16777619u;
    if (n % 30 == 0 && n <= 7200)
        std::fprintf(stderr, "[coop] step %u: %08x | %08x %08x %08x | %08x %08x %08x\n", n, trail, rd32(a), rd32(a + 4), rd32(a + 8),
                     rd32(b), rd32(b + 4), rd32(b + 8));
    static uint32_t figures[2] = {~0u, ~0u};   // (what each is: 0 as he starts, 1 small, 2 fire, 3 the tail, 4 boomerang, ...)
    for (int p = 0; p < 2; ++p) {
        const uint32_t own = rd32(S().p[p].actor + 0x74), director = Valid(own) ? rd32(own + 0x40) : 0, figure = Valid(director) ? rd32(director + 4) : ~0u;
        if (figure != figures[p]) std::fprintf(stderr, "[coop] frame %u: %s is in form %d\n", n, Name(p), static_cast<int>(figures[p] = figure));
    }
}
void ScriptFrame() {
    const uint32_t from = FirstPad(), n = S().frames;
    if (!from) return;
    for (int p = 0; p < 2; ++p) { driver[p].At(n); FillPad(S().p[p], from, driver[p].hold, driver[p].x, driver[p].y); }
}

// ---- out of play: the bubble ----
constexpr uint32_t JumpButtons = 0x3;   // A and B
constexpr uint32_t BubbleWait = 45;     // frames in a bubble before jumping brings him back
constexpr float FarApart = 1700.0f, TooFar = 2600.0f;
constexpr float WarpStep = 1200.0f;     // farther in one frame than anyone runs, jumps or falls: a pipe, a door, a warp box
bool Answer(CPU* c, int p, uint32_t question) {
    const uint32_t status = rd32(S().p[p].actor + StatusAt), table = Valid(status) ? rd32(status) : 0;
    if (!Valid(table) || !Code(rd32(table + 4 * question))) return false;
    const int before = who;
    who = p;
    const bool yes = Run(c, rd32(table + 4 * question), status) & 0xff;
    who = before;
    return yes;
}
uint32_t Graph(int p) { const uint32_t status = rd32(S().p[p].actor + StatusAt); return Valid(status) ? rd32(status + 8) : 0; }
void Place(int p, const float at[3]) {   // where a player is, in both places that hold it, and at rest
    const uint32_t trans = Trans(S().p[p].actor), property = Property(p);
    for (const uint32_t to : {trans, property}) if (Valid(to)) for (uint32_t k = 0; k < 3; ++k) SetFloat(to + 4 * k, at[k]);
    if (Valid(property)) for (uint32_t k = 0; k < 12; k += 4) SetFloat(property + 0x24 + k, 0.0f);
}
// Out of what he is doing (his death), into the action he is in when nothing happens; false: not possible
bool ToNormal(CPU* c, int p) {
    Player& me = S().p[p];
    const uint32_t graph = Graph(p), now = Valid(graph) ? rd32(graph) : 0;
    if (!Valid(now) || !Valid(me.normal)) return false;
    if (now != me.normal) {   // out of what he was doing (his death), as the graph goes from one action to another
        const uint32_t was = rd32(now + 4), next = rd32(me.normal + 4);
        const uint32_t leave = Valid(was) && Valid(rd32(was)) ? rd32(rd32(was) + ActionTeardown) : 0;
        const uint32_t enter = Valid(next) && Valid(rd32(next)) ? rd32(rd32(next) + ActionSetup) : 0;
        if (!Code(leave) || !Code(enter)) {
            std::fprintf(stderr, "[coop] the player's actions are not as expected (%08x, %08x): no bubble\n", leave, enter);
            return false;
        }
        const int before = who;
        who = p;
        Run(c, leave, was);
        wr32(graph, me.normal);
        Run(c, enter, next);
        who = before;
    }
    return true;
}
void ToBubble(CPU* c, int p, const char* why, bool died) {
    Player& me = S().p[p];
    if (!ToNormal(c, p)) return;
    // A hit while small stays noted (an object of his own, its +0x10), as the course starts over after it: he died again
    // each time he came back (found in 1-2, 2026-12-17).
    const uint32_t own = rd32(me.actor + 0x74);
    for (uint32_t k = 0; Valid(own) && k < 0xf8; k += 4) {
        const uint32_t part = rd32(own + k);
        if (Valid(part) && rd32(part) == FatalHitTable) g_mem[part + 0x10] = 0;
    }
    me.bubble = 1; me.dying = 0; me.since = S().frames;
    if (died) Run(c, TakeLife);
    std::fprintf(stderr, "[coop] frame %u: %s in a bubble (%s)\n", S().frames, Name(p), why);
}
void BubbleFrame(int p, uint32_t pressed) {   // in place of his movement
    const uint32_t other = Trans(S().p[1 - p].actor), mine = Trans(S().p[p].actor);
    if (!other || !mine || !InPlay(1 - p)) return;   // (both out: the course is about to start again)
    const uint32_t gone = S().frames - S().p[p].since;
    const float pull = std::min(1.0f, 0.05f + static_cast<float>(gone) * 0.01f);
    float at[3];
    for (uint32_t k = 0; k < 3; ++k) {
        const float to = Float(other + 4 * k) + (k == 1 ? 260.0f + 12.0f * static_cast<float>(SameMath::Sin(static_cast<double>(gone) * 0.12)) : 0.0f);
        at[k] = Float(mine + 4 * k) + (to - Float(mine + 4 * k)) * pull;
    }
    Place(p, at);
    if (gone < BubbleWait || !(pressed & JumpButtons)) return;
    S().p[p].bubble = 0;
    S().p[p].back = S().frames;
    std::fprintf(stderr, "[coop] frame %u: %s back in play\n", S().frames, Name(p));
}

// ---- a frame of the course ----
void FrameStart(CPU* c) {   // once, before the first player moves: the point between the two, and the one left behind
    State& s = S();
    ++s.frames;
    const uint32_t a = Trans(s.p[0].actor), b = Trans(s.p[1].actor);
    if (!a || !b || !Valid(s.between)) return;
    // A pipe, a door or a warp box takes one player far in one frame: the other comes along, in a bubble above him (found
    // on 2-Airship, 2026-12-17: Luigi went down the pipe to the boss's room, and Mario stayed in the room before it)
    const uint32_t at[2] = {a, b};
    float jump[2] = {0.0f, 0.0f};
    for (int p = 0; p < 2 && s.seen; ++p)
        for (uint32_t k = 0; k < 3; ++k) { const float d = Float(at[p] + 4 * k) - s.last[p][k]; jump[p] += d * d; }
    for (int p = 0; p < 2; ++p) {
        constexpr float Far = WarpStep * WarpStep;
        if (!(jump[p] > Far && jump[1 - p] < Far && InPlay(p) && !s.p[1 - p].dying)) continue;
        if (!s.p[1 - p].bubble) ToBubble(c, 1 - p, "brought along", false);
        if (s.p[1 - p].bubble) {
            const float above[3] = {Float(at[p]), Float(at[p] + 4) + 260.0f, Float(at[p] + 8)};
            Place(1 - p, above);
            s.p[1 - p].since = s.frames;
            std::fprintf(stderr, "[coop] frame %u: %s went far at once (%.0f): %s with him\n", s.frames, Name(p), std::sqrt(jump[p]), Name(1 - p));
        }
        s.apart = 0;
        break;
    }
    for (int p = 0; p < 2; ++p) for (uint32_t k = 0; k < 3; ++k) s.last[p][k] = Float(at[p] + 4 * k);
    s.seen = 1;
    const bool both = InPlay(0) && InPlay(1);
    const float far = both ? std::sqrt(Apart(s.p[0].actor, s.p[1].actor)) : 0.0f;
    s.share += std::clamp((both ? 0.5f : Lead() ? 1.0f : 0.0f) - s.share, -0.025f, 0.025f);
    for (uint32_t k = 0; k < 12; k += 4) SetFloat(s.between + k, Float(a + k) + (Float(b + k) - Float(a + k)) * s.share);
    s.widen += std::clamp(1.0f + 0.45f * std::clamp((far - 500.0f) / 1200.0f, 0.0f, 1.0f) - s.widen, -0.01f, 0.015f);
    s.apart = far > FarApart ? s.apart + 1 : 0;
    if (far < TooFar && s.apart < 45) return;
    // who leaves the other behind: the one moving away from him faster
    const uint32_t pa = Property(0), pb = Property(1);
    float away = 0;
    if (Valid(pa) && Valid(pb))
        for (uint32_t k = 0; k < 12; k += 4) away += (Float(pa + 0x24 + k) + Float(pb + 0x24 + k)) * (Float(a + k) - Float(b + k));
    ToBubble(c, away >= 0 ? 1 : 0, "left behind", false);
    s.apart = 0;
}
void SecondPad() {   // his buttons and circle pad (input.c's second pad, or what came over the network), as the game's pad
    uint32_t buttons;
    int x, y;
    if (nl_coop_second_input(&buttons, &x, &y)) {
        S().buttons = buttons;
        S().circle = static_cast<uint32_t>(x & 0xffff) | static_cast<uint32_t>(y) << 16;
    }
    const uint32_t from = FirstPad();
    if (!from) return;
    constexpr float Rim = 156.0f;   // (input.c CIRCLE_MAX)
    const float fx = std::clamp(static_cast<float>(static_cast<int16_t>(S().circle & 0xffff)) / Rim, -1.0f, 1.0f);
    const float fy = std::clamp(static_cast<float>(static_cast<int16_t>(S().circle >> 16)) / Rim, -1.0f, 1.0f);
    FillPad(S().p[1], from, PadBits(S().buttons, fx, fy), fx, fy);
}
// (a test) PWR_NL_COOP_WARP=<frame>:<x>,<y>,<z>[:<player>]: both players put there as that frame of the course comes (with
// a player, 1 or 2, him alone)
void Warp() {
    static uint32_t frame;
    static int only;
    static float at[3];
    static const bool on = [] {
        const char* e = std::getenv("PWR_NL_COOP_WARP");
        return e && std::sscanf(e, "%u:%f,%f,%f:%d", &frame, &at[0], &at[1], &at[2], &only) >= 4;
    }();
    if (!on || S().frames != frame) return;
    const float second[3] = {at[0] + 100.0f, at[1], at[2]};
    if (only != 2) Place(0, at);
    if (only != 1) Place(1, only == 2 ? at : second);
    std::fprintf(stderr, "[coop] frame %u: %s put at %.0f %.0f %.0f\n", frame, only == 1 ? "player 1" : only == 2 ? "player 2" : "both",
                 at[0], at[1], at[2]);
}
// In the bubble his movement still runs, with nothing pressed, and he is put back where the bubble is, at rest: with it
// skipped, his model stayed where he had been (the user saw Luigi's bubble not float over Mario, 2026-12-17: his place
// was right, his picture was not). What would reach him, hits and items, does not (PlayerHook); a death there is undone.
void HeldStill(CPU* c, int p, uint32_t pad) {
    const uint32_t at = Trans(S().p[p].actor);
    float spot[3] = {0.0f, 0.0f, 0.0f};
    for (uint32_t k = 0; at && k < 3; ++k) spot[k] = Float(at + 4 * k);
    uint8_t kept[PadBytes];
    const bool quiet = Valid(pad) && Valid(pad + PadBytes - 4);
    if (quiet) {
        std::memcpy(kept, g_mem + pad, PadBytes);
        for (const uint32_t o : {PadTrigger, PadRelease, PadHold, PadStick, PadStick + 4}) wr32(pad + o, 0);
    }
    who = p; moving = true;
    RunThis(c);
    who = 0; moving = false;
    if (quiet) std::memcpy(g_mem + pad, kept, PadBytes);
    if (Answer(c, p, Dying)) ToNormal(c, p);
    if (at) Place(p, spot);
}
void MovementHook(CPU* c) {
    if (!On() || who || moving) return;
    const uint32_t self = c->r[0];
    const int p = self == S().p[1].actor ? 1 : self == S().p[0].actor ? 0 : -1;
    if (p < 0) return;
    if (p == 0) {
        static const bool tell = script || std::getenv("PWR_NL_COOP_TELL");
        if (tell) Tell();
        if (script) ScriptFrame();
        FrameStart(c);
        Warp();
    } else if (!script) {
        SecondPad();
    }
    Player& me = S().p[p];
    if (me.bubble) {
        const uint32_t pad = p || script ? me.pad : FirstPad();
        BubbleFrame(p, pad ? rd32(pad + PadTrigger) : 0);
        if (me.bubble) return HeldStill(c, p, pad);
    }
    who = p; moving = true;
    RunThis(c);
    who = 0; moving = false;
    if (!me.normal && Answer(c, p, OnGround)) me.normal = rd32(Graph(p));
    const bool dying = Answer(c, p, Dying);
    // Dead as he comes back: the bubble, above the other one, was in a ceiling (1-2's cave), which crushed him. He comes
    // back where the other one stands instead, where there is room for a player.
    if (dying && !me.dying && me.back && S().frames - me.back < 4 && InPlay(1 - p) && ToNormal(c, p)) {
        const uint32_t other = Trans(S().p[1 - p].actor);
        const float at[3] = {Float(other), Float(other + 4) + 5.0f, Float(other + 8)};
        Place(p, at);
        return;
    }
    if (dying && !me.dying) {
        me.dying = 1;
        if (InPlay(1 - p)) ToBubble(c, p, "he died", true);
        else std::fprintf(stderr, "[coop] frame %u: %s died, the last in play\n", S().frames, Name(p));
    } else if (!dying) {
        me.dying = 0;
    }
}
// A player's other functions, called by whoever: run as him; nothing reaches him in the bubble.
void PlayerHook(CPU* c) {
    if (!On()) return;
    const uint32_t self = c->r[0];
    const int p = self == S().p[1].actor ? 1 : self == S().p[0].actor ? 0 : -1;
    if (p < 0) return;
    // (in the bubble his own control still runs as his movement goes on, HeldStill: it moves his model; hits and
    // messages never reach him)
    if (S().p[p].bubble && !(c->r[15] == Control && moving && who == p)) return Answered(c, 0);
    if (p == who) return;
    const int before = who;
    who = p;
    RunThis(c);
    who = before;
}
void ActorHook(CPU* c) {   // any other actor moves: it is the one asking until it is done
    const uint32_t self = c->r[0];
    if (!On() || asking || who || moving || self == S().p[0].actor || self == S().p[1].actor) return;
    asking = self;
    RunThis(c);
    asking = 0;
}

// The heap a course's files are in has a size of its own for each course (GameSystemDataTable, 7 to 11.5 MB), made for one
// brother's files: the other's (1.3 MB) did not fit beside the largest courses'. The game has the memory for it (kernel.c:
// 96 MB in place of 64).
GameAddrOnce MakeHeap{0x2911e0}, CourseFiles{0x24f454};
constexpr uint32_t MoreFiles = 2u << 20;   // (the call for that heap returns there)
void HeapHook(CPU* c) {   // (r1: its size)
    if (!wanted.load() || c->r[14] != CourseFiles) return;
    c->r[1] += MoreFiles;
    std::fprintf(stderr, "[coop] %.1f MB for the course's files, both brothers'\n", c->r[1] / 1048576.0);
}

void RegisterHook(CPU* c) {   // a scene registers its player: in a course, a second one is made first
    if (who) return;
    State& s = S();
    const uint32_t first = c->r[0];
    std::memset(&s, 0, sizeof s);
    if (!wanted.load() || c->r[14] != CourseRegisters || !Valid(first)) return;
    const uint32_t scene = c->r[6], info = c->r[13] + CourseInfo;
    const uint32_t named = Valid(scene) ? rd32(scene + 0x20) : 0, name = Valid(named) ? rd32(named + 8) : 0;
    const uint32_t second = Run(c, New, PlayerSize, scene), between = Run(c, New, 12, scene);
    const uint32_t pads[2] = {Run(c, New, PadBytes, scene), Run(c, New, PadBytes, scene)};
    if (!Valid(second) || !Valid(between) || !Valid(pads[0]) || !Valid(pads[1])) {
        std::fprintf(stderr, "[coop] no memory for a second player: this course has one\n");
        return;
    }
    const bool first_luigi = Run(c, IsLuigi) & 0xff;   // (the file's brother: the first player's)
    const CPU at = *c;
    const uint32_t mine = (at.r[13] - 0x20) & ~7u;   // (12 bytes of the stack: what the player is set up with)
    c->r[13] = mine - 0x20;
    who = 1;
    Run(c, Construct, second, name);
    Run(c, InitInfo, mine);
    s.p[0].actor = first; s.p[1].actor = second;
    s.p[0].pad = pads[0]; s.p[1].pad = pads[1];
    s.between = between; s.share = 0.5f; s.widen = 1.0f;
    s.brothers = twin ? 3 : first_luigi ? 2 : 1;
    s.magic = Magic;   // (from here on the accessor answers with him in his own setup)
    Run(c, rd32(rd32(second) + InitSpecial), second, info, mine);
    who = 0;
    *c = at;
    if (const uint32_t start = Trans(second)) {
        const float beside[3] = {Float(start) + 100.0f, Float(start + 4), Float(start + 8)};
        Place(1, beside);
    }
    if (script) ScriptStart();
    std::fprintf(stderr, "[coop] a second player made: %08x beside %08x\n", second, first);
}

}  // namespace

// Two players or one, from the next course on (the settings; the network's session)
static std::atomic<int> setting{0}, session{0};
static void Want() {
    static const char* const test = std::getenv("PWR_NL_COOP");
    const bool now = setting.load() || session.load() || test;
    if (wanted.exchange(now) != now) std::fprintf(stderr, "[coop] two players: %s\n", now ? "on, from the next course" : "off");
    NL::Presentation::coop = now;   // (the view stays 16:9: the same for both, and what their camera is made for)
}
extern "C" void nl_coop_want(int on) { setting = on; Want(); }
extern "C" void nl_coop_session(int on) {
    if (session.exchange(on) == on) return;
    Want();
    if (!on) NL::GetOverlay().GetPlayerSettings().Publish();   // (the player's own cheats and view again)
}
// The host's rules, as both copies play by them: the cheats (bits 0-23) and the damage settings (their choices' places:
// taken at bit 24, dealt at bit 28)
template <std::size_t N>
uint32_t Choice(const std::array<int, N>& choices, int percent) {
    for (std::size_t i = 0; i < N; ++i) if (choices[i] == percent) return static_cast<uint32_t>(i);
    for (std::size_t i = 0; i < N; ++i) if (choices[i] == 100) return static_cast<uint32_t>(i);
    return 0;
}
extern "C" uint32_t nl_coop_rules(void) {
    namespace C = NL::Cheats;
    return (C::enabled.load() & 0x00FFFFFFu) | Choice(C::DamageTakenChoices, C::damage_taken.load()) << 24 |
           Choice(C::DamageDealtChoices, C::damage_dealt.load()) << 28;
}
// Held on both: from before the game across runs its first frame (coop_net.c), then each frame. What the player's own
// settings would change in the game (the camera zoom, the culling) is the same for both too; the settings applied again
// meanwhile leave these alone (overlay.cpp Publish, nl_coop_holding).
extern "C" void nl_coop_rules_hold(uint32_t rules) {
    namespace C = NL::Cheats;
    C::enabled = rules & 0x00FFFFFFu;
    C::damage_taken = C::DamageTakenChoices[std::min<std::size_t>(rules >> 24 & 7, C::DamageTakenChoices.size() - 1)];
    C::damage_dealt = C::DamageDealtChoices[std::min<std::size_t>(rules >> 28 & 7, C::DamageDealtChoices.size() - 1)];
    NL::Presentation::zoom = 1.f;
    NL::Presentation::wide_culling = true;
}
extern "C" int nl_coop_holding(void) { return session.load(); }   // an online session is on: its rules, not the player's
extern "C" int nl_coop_wanted(void) { return wanted.load(); }
extern "C" void nl_coop_scene(int kind) {
    if (!installed || !On() || (kind != NL_SCENE_MAP && kind != NL_SCENE_TITLE)) return;
    std::memset(&S(), 0, sizeof(State));   // (the course's objects are gone, the players with them)
    std::fprintf(stderr, "[coop] the course is over\n");
}
extern "C" int nl_coop_playing(void) { return installed && On(); }
// A bubble, for the screen to say (the overlay): 0 player p is not in one; 1 he is; 2 jumping brings him back by now.
// `name`: Mario or Luigi (Player 1 or 2 when not known).
extern "C" int nl_coop_bubble(int p, const char** name) {
    if (!installed || !On() || p < 0 || p > 1 || !S().p[p].bubble) return 0;
    const uint32_t b = S().brothers;
    if (name) *name = b == 1 ? (p ? "Luigi" : "Mario") : b == 2 ? (p ? "Mario" : "Luigi") : p ? "Player 2" : "Player 1";
    return S().frames - S().p[p].since >= BubbleWait ? 2 : 1;
}
// The camera's view, 1 the game's: wider as the players part (nl/camera_fov.cpp)
extern "C" float nl_coop_widen(void) { return installed && On() ? std::clamp(S().widen, 1.0f, 1.5f) : 1.0f; }
extern "C" void nl_coop_loaded(void) {   // a save state was loaded: its own players are in it
    if (installed && !MoreRoom()) std::fprintf(stderr, "[coop] the lists' rooms are not where they were after a save state\n");
}

extern "C" void nl_coop_install(void) {
    if (const char* s = std::getenv("PWR_NL_COOP_SCRIPT")) script = static_cast<uint32_t>(std::strtoul(s, nullptr, 0));
    if (const char* t = std::getenv("PWR_NL_COOP")) twin = std::atoi(t) == 2;
    // the class's table has the functions hooked; a push at the start of the two that answer
    if (rd32(PlayerTable + 0x1c) != Movement || rd32(PlayerTable + 0x4c) != Control || rd32(PlayerTable + 0x30) != AttackSensor ||
        rd32(PlayerTable + 0x34) != ReceiveMsg || rd32(Register) != 0xE92D4010u || rd32(GetPlayer + 4) != 0xE92D4010u || !MoreRoom()) {
        std::fprintf(stderr, "[coop] the player's code is not where it was expected: no second player\n");
        wanted = false;
        return;
    }
    bool ok = rt_add_call_hook(MakeHeap, HeapHook) && rt_add_call_hook(Register, RegisterHook) && rt_add_call_hook(Movement, MovementHook) && rt_add_call_hook(ActorMovement, ActorHook);
    for (const uint32_t f : {Rel(Control.usa), Rel(AttackSensor.usa), Rel(ReceiveMsg.usa)}) ok = ok && rt_add_call_hook(f, PlayerHook);
    ok = ok && rt_add_call_hook(GetPlayer, [](CPU* c) { if (On()) Answered(c, Meant()); });
    ok = ok && rt_add_call_hook(GetPlayerPos, [](CPU* c) {
        if (On() && S().frames && !who && !moving && !asking && CameraAsks(c->r[14])) Answered(c, S().between);
    });
    ok = ok && rt_add_call_hook(GetPad, [](CPU* c) {   // (the first player's is the game's own, unless a script drives him)
        if (On() && (who || (script && S().frames))) Answered(c, S().p[who].pad);
    });
    ok = ok && rt_add_call_hook(IsLuigi, [](CPU* c) {   // the second player is the other brother than the file's
        if (!who || twin) return;
        who = 0;
        const uint32_t luigi = Run(c, IsLuigi);
        who = 1;
        Answered(c, !(luigi & 0xff));
    });
    installed = ok;
    if (!ok) std::fprintf(stderr, "[coop] no room for its hooks: no second player\n");
    else nl_coop_want(wanted.load());
}
