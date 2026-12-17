// Co-op: a second player in a course, Luigi beside Mario (PWR_NL_COOP=1; a prototype: his pad is a test script).
//
// The game has one player: an object its stage makes, sets up (its initSpecial) and registers with the application
// (Register), which everything else asks for through one accessor (GetPlayer). Here a second one is made the same way
// right before the first is registered, with who = 1 so the game's own choice of model (IsLuigi) gives him Luigi's.
// The stage then runs both as it runs any actor. Whatever a player's own code asks while it runs (the accessor, the
// pad, IsLuigi) is answered for that player: its functions run nested, with `who` and the pad set for it.
#include <algorithm>
#include <atomic>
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
// A port's pad: GetPad answers with the recording the title's demo plays, and with none (0) in play, where the pad is the
// controllers' first (+4). Its fields: pressed now, let go now, held, the left stick (two floats, up to 1).
constexpr uint32_t GetPad = 0x24edd0, Controllers = 0x3e26bc;
constexpr uint32_t PadTrigger = 0, PadRelease = 4, PadHold = 0x10c, PadStick = 0x118, PadBytes = 0x130;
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

// ---- the second player's pad: an object like the game's own, that GetPad answers with while his code runs ----
struct Input { uint32_t hold = 0; float x = 0, y = 0; };
uint32_t pad1, pad1_held, pad2, pad2_held;   // their pad objects (the first's only when scripted), the buttons held the frame before
uint32_t script;
uint32_t FirstPad() {
    const uint32_t all = rd32(Controllers), list = Valid(all) && rd32(all + 0xd0) ? rd32(all + 0xd8) : 0;
    const uint32_t first = Valid(list) ? rd32(list) : 0;
    return Valid(first) ? first + 4 : 0;
}
// What the second player does this frame. (a test, PWR_NL_COOP_ECHO=<frames>: the first player's inputs, that much later)
Input SecondInput(uint32_t pad1) {
    static const int echo = std::getenv("PWR_NL_COOP_ECHO") ? std::clamp(std::atoi(std::getenv("PWR_NL_COOP_ECHO")), 0, 599) : -1;
    static Input past[600];
    static uint32_t frame;
    if (echo < 0) return {};
    past[frame % 600] = {rd32(pad1 + PadHold), Float(pad1 + PadStick), Float(pad1 + PadStick + 4)};
    const Input now = frame >= static_cast<uint32_t>(echo) ? past[(frame - echo) % 600] : Input{};
    ++frame;
    return now;
}
void FillPad(uint32_t pad, uint32_t from, const Input& in, uint32_t& held) {
    std::memcpy(g_mem + pad, g_mem + from, PadBytes);   // (the rest as the game's pad has it)
    wr32(pad + PadTrigger, in.hold & ~held);
    wr32(pad + PadRelease, held & ~in.hold);
    wr32(pad + PadTrigger + 8, 0);
    wr32(pad + PadHold, in.hold);
    SetFloat(pad + PadStick, in.x);
    SetFloat(pad + PadStick + 4, in.y);
    held = in.hold;
}
void SecondPad() {   // once a game frame, before his movement
    const uint32_t from = FirstPad();
    if (pad2 && from && !script) FillPad(pad2, from, SecondInput(from), pad2_held);
}

// ---- (a test) both players driven by the course's frame alone, and what they did in the log: two copies compared ----
// PWR_NL_COOP_SCRIPT=<seed>: every 12 to 43 frames another direction and other buttons, from the seed.
struct Driver {
    uint32_t seed = 0, until = 0;
    Input now;
    uint32_t Next() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
    const Input& At(uint32_t frame) {
        if (frame >= until) {
            const uint32_t r = Next();
            static constexpr float D = 0.70710678f;
            static constexpr float Way[8][2] = {{1, 0}, {D, D}, {0, 1}, {-D, D}, {-1, 0}, {-D, -D}, {0, -1}, {D, -D}};
            // mostly on into the course (the stick up), sometimes anywhere; the pad's bits: 1 A, 2 its double, 4 X
            const uint32_t w = (r & 3) ? 1 + (r >> 4) % 3 : (r >> 4) & 7;
            now.x = Way[w][0]; now.y = Way[w][1];
            now.hold = ((r >> 8) & 1 ? 0x2u : 0) | ((r >> 9) & 1 ? 0x10u : 0);
            until = frame + 12 + ((r >> 16) & 31);
        }
        return now;
    }
};
Driver driver[2];
uint32_t course_frame, trail;
void Trail(uint32_t v) { trail = (trail ^ v) * 16777619u; }
void ScriptFrame(CPU* c) {   // as the first player moves: the frame's inputs for both
    const uint32_t from = FirstPad();
    if (!pad1 || !pad2 || !from) return;
    const uint32_t a = Run(c, GetTrans, player1), b = Run(c, GetTrans, player2);
    for (uint32_t k = 0; k < 12; k += 4) { Trail(rd32(a + k)); Trail(rd32(b + k)); }
    if (course_frame % 30 == 0 && course_frame <= 7200)
        std::fprintf(stderr, "[coop] step %u: %08x | %08x %08x %08x | %08x %08x %08x\n", course_frame, trail, rd32(a), rd32(a + 4), rd32(a + 8),
                     rd32(b), rd32(b + 4), rd32(b + 8));
    FillPad(pad1, from, driver[0].At(course_frame), pad1_held);
    FillPad(pad2, from, driver[1].At(course_frame), pad2_held);
    ++course_frame;
}
void ScriptStart() {
    driver[0] = Driver{}; driver[1] = Driver{};
    driver[0].seed = script * 2654435761u | 1; driver[1].seed = script * 40503u + 0x9e3779b9u;
    course_frame = 0; trail = 2166136261u;
    static int attempt;
    std::fprintf(stderr, "[coop] attempt %d\n", ++attempt);
}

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
    if (self == player1 && who == 0) PadTell(FirstPad());
    if (script && player2 && self == player1 && who == 0) ScriptFrame(c);
    static int frames;
    if (player2 && self == player2 && who == 0 && ++frames % 60 == 1 && frames < 1800) {
        const uint32_t a = Run(c, GetTrans, player1), b = Run(c, GetTrans, player2);
        if (Valid(a) && Valid(b))
            std::fprintf(stderr, "[coop] frame %d: Mario at %.0f %.0f %.0f, Luigi at %.0f %.0f %.0f\n", frames, Float(a), Float(a + 4),
                         Float(a + 8), Float(b), Float(b + 4), Float(b + 8));
    }
    if (player2 && self == player2 && who == 0) SecondPad();
    AsPlayer(c);
}

// ---- what a second player's setup loads and allocates (PWR_NL_COOP_MEMLOG=1) ----
uint32_t made_bytes, made_count, made_failed, lowest;   // (lowest: how far down his setup's stack went)
void CheckLists(const char* where);
// (PWR_NL_COOP_MEMLOG=1) the game's constants, as they were at the start: read-only on the 3DS, writable here
constexpr uint32_t Constants = 0x3a2000, ConstantBytes = 257616;
uint8_t constants[ConstantBytes]; bool constants_kept; std::atomic<int> constants_told;
void CheckConstants(const char* where, uint32_t back) {
    if (!constants_kept || constants_told.load() >= 40 || !std::memcmp(constants, g_mem + Constants, ConstantBytes)) return;
    for (uint32_t i = 0; i < ConstantBytes; i += 4) {
        uint32_t was; std::memcpy(&was, constants + i, 4);
        const uint32_t now = rd32(Constants + i);
        if (was == now) continue;
        if (constants_told++ < 40) std::fprintf(stderr, "[coop] a constant changed: %08x: %08x, was %08x, seen at %s (%08x)\n", Constants + i, now, was, where, back);
        std::memcpy(constants + i, &now, 4);
    }
}
void CheckWord(const char* where, uint32_t back) {   // (PWR_NL_COOP_WORD=<hex address>: each change of the word there)
    static const uint32_t at = std::getenv("PWR_NL_COOP_WORD") ? static_cast<uint32_t>(std::strtoul(std::getenv("PWR_NL_COOP_WORD"), nullptr, 16)) : 0;
    static std::atomic<uint32_t> last{0};
    static std::atomic<int> told{0};
    if (!at || !Valid(at)) return;
    const uint32_t now = rd32(at), was = last.exchange(now);
    if (now != was && told++ < 60) std::fprintf(stderr, "[coop] word %08x: %08x, was %08x, seen at %s (%08x), %u bytes into his setup\n", at, now, was, where, back, made_bytes);
}
constexpr uint32_t HeapMgr = 0x3e23b8, CurrentHeap = 0x293080;
constexpr uint32_t New2 = 0x2933c8, LoadArchive = 0x28c29c;
thread_local bool making, in_new, in_load;
void NewHook(CPU* c) {
    if (making) CheckConstants("an allocation", c->r[14]);
    CheckWord("an allocation", c->r[14]);
    if (making) lowest = std::min(lowest, c->r[13]);
    if (!making || in_new) return;
    const CPU at = *c;
    const uint32_t size = c->r[0];
    in_new = true;
    c->r[14] = EXIT_MAGIC;
    rt_run(c);
    in_new = false;
    const uint32_t r = c->r[0];
    ++made_count;
    if (r) made_bytes += size;
    else if (++made_failed <= 12) std::fprintf(stderr, "[coop] no memory for %u bytes (asked from %08x), after %u bytes in %u\n", size, at.r[14], made_bytes, made_count);
    *c = at;
    c->r[0] = r;
    c->r[15] = at.r[14];
}
void LoadHook(CPU* c) {
    if (making) lowest = std::min(lowest, c->r[13]);
    if (!making || in_load) return;
    const uint32_t text = Valid(c->r[0]) ? rd32(c->r[0] + 4) : 0;
    char name[96]{};
    if (text >= 0x00100000 && k_region_state(text)) for (int i = 0; i < 95 && (name[i] = static_cast<char>(rd8(text + i))); ++i) {}
    const CPU at = *c;
    const uint32_t heap = Run(c, CurrentHeap, Valid(HeapMgr) ? rd32(HeapMgr) : 0);
    const uint32_t before = made_bytes;
    in_load = true;
    c->r[14] = EXIT_MAGIC;
    rt_run(c);
    in_load = false;
    const uint32_t r = c->r[0];
    *c = at;
    c->r[0] = r;
    c->r[15] = at.r[14];
    char words[160]; int n = 0;
    for (uint32_t i = 0; i < 12 && Valid(r + 4 * i); ++i) n += std::snprintf(words + n, sizeof words - n, " %x", rd32(r + 4 * i));
    std::fprintf(stderr, "[coop] loads %s: %08x, %u bytes from new, heap %08x:%s\n", name, r, made_bytes - before, heap, words);
    CheckLists(name);
    CheckWord(name, at.r[14]);
    CheckConstants(name, at.r[14]);
    static uint32_t told;
    if (heap != told && Valid(heap)) {
        told = heap; n = 0;
        for (uint32_t i = 0; i < 36; ++i) std::fprintf(stderr, "%s%x", i ? " " : "[coop] heap's words: ", rd32(heap + 4 * i));
        std::fputc('\n', stderr);
    }
}

// (PWR_NL_COOP_MEMLOG=1) the lists the game runs, and the first entry of one that is no object any more (its class's
// table not among the game's constants), looked for after each step of the second player's setup and as each list runs
uint32_t lists[256]; std::atomic<int> list_count; std::atomic<int> bad_told;
void CheckLists(const char* where) {
    for (int l = 0; l < list_count.load(); ++l) {
        const uint32_t list = lists[l], kind = list ? rd32(list) : 0, count = rd32(list + 0xc), array = rd32(list + 0x10);
        if (kind != 0x3d7424) { lists[l] = 0; continue; }   // (its scene ended: freed)
        if (count > rd32(list + 8) && bad_told++ < 20) std::fprintf(stderr, "[coop] %s: list %08x over its room: %u of %u\n", where, list, count, rd32(list + 8));
        for (uint32_t i = 0; i < count && Valid(array + 4 * i); ++i) {
            const uint32_t item = rd32(array + 4 * i), table = Valid(item) ? rd32(item) : 0;
            if (table >= 0x003a2000 && table < 0x00400000) continue;
            if (bad_told++ >= 20) return;
            std::fprintf(stderr, "[coop] %s: list %08x's entry %u of %u, %08x, is no object:", where, list, i, count, item);
            for (uint32_t k = 0; k < 12 && Valid(item + 4 * k); ++k) std::fprintf(stderr, " %x", rd32(item + 4 * k));
            std::fputc('\n', stderr);
        }
    }
}
void ListHook(CPU* c) {
    const uint32_t list = c->r[0];
    if (!Valid(list)) return;
    const int n = list_count.load();
    bool known = false;
    for (int i = 0; i < n; ++i) known = known || lists[i] == list;
    if (!known && n < 256) { lists[n] = list; list_count.store(n + 1); }
    if (player2) CheckLists("as a list runs");
    CheckWord("a list run", c->r[14]);
    CheckConstants("a list run", c->r[14]);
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
    pad2 = Run(c, New, PadBytes, stage);
    pad1 = script ? Run(c, New, PadBytes, stage) : 0;
    pad1_held = pad2_held = 0;
    if (script) ScriptStart();
    if (!Valid(made) || !Valid(pad2)) { std::fprintf(stderr, "[coop] no memory for a second player\n"); return; }
    const CPU at = *c;
    const uint32_t top = at.r[13] & ~7u;
    who = 1;
    making = std::getenv("PWR_NL_COOP_MEMLOG") != nullptr;
    made_bytes = made_count = made_failed = 0;
    lowest = top;
    const uint32_t mine = top - 0x20;   // (12 bytes: what the player is set up with)
    c->r[13] = mine - 0x20;
    if (making) CheckLists("before his setup");
    Run(c, Construct, made, name);
    Run(c, InitInfo, mine);
    player2 = made;   // (the accessor answers with him from here on)
    Run(c, rd32(rd32(made) + InitSpecial), made, info, mine);
    *c = at;
    who = 0;
    if (making) std::fprintf(stderr, "[coop] his setup: %u bytes in %u allocations, %u refused; %u bytes of stack (the loading thread's was at %08x)\n",
                             made_bytes, made_count, made_failed, top - lowest, at.r[13]);
    making = false;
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
bool MoreRoom() {   // (again after a save state is loaded: the game's constants are in it, as they were when it was made)
    for (const Room& r : Rooms) if (rd32(r.at) != r.had && rd32(r.at) != 2 * r.had) return false;
    for (const Room& r : Rooms) wr32(r.at, 2 * r.had);
    return true;
}

}  // namespace

static bool installed;
extern "C" void nl_coop_loaded(void) {   // a save state was loaded
    if (!installed) return;
    player1 = player2 = pad1 = pad2 = course_frame = 0;
    if (!MoreRoom()) std::fprintf(stderr, "[coop] the lists' rooms are not where they were after a save state: the next course may stop\n");
    if (constants_kept) std::memcpy(constants, g_mem + Constants, ConstantBytes);
}

extern "C" void nl_coop_install(void) {
    const char* on = std::getenv("PWR_NL_COOP");
    if (!on) return;
    twin = std::atoi(on) == 2;
    if (const char* s = std::getenv("PWR_NL_COOP_SCRIPT")) script = static_cast<uint32_t>(std::strtoul(s, nullptr, 0));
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
    ok = ok && rt_add_call_hook(GetPad, [](CPU* c) {
        const uint32_t pad = who ? pad2 : course_frame ? pad1 : 0;   // (the first player's own: the game's, unless scripted)
        if (pad) { c->r[0] = pad; c->r[15] = c->r[14]; }
    });
    ok = ok && rt_add_call_hook(IsLuigi, [](CPU* c) {
        if (who && !twin) { c->r[0] = 1; c->r[15] = c->r[14]; }
    });
    if (std::getenv("PWR_NL_COOP_MEMLOG")) { std::memcpy(constants, g_mem + Constants, ConstantBytes); constants_kept = true; }
    if (std::getenv("PWR_NL_COOP_MEMLOG")) ok = ok && rt_add_call_hook(New, NewHook) && rt_add_call_hook(New2, NewHook) && rt_add_call_hook(LoadArchive, LoadHook) && rt_add_call_hook(0x336194, ListHook);
    installed = ok;
    std::fprintf(stderr, ok ? "[coop] on: a second player in every course\n" : "[coop] no room for its hooks\n");
}
