// 3DNewLand: the game's button symbols as the player's pad names them. Super Mario 3D Land writes the 3DS's buttons
// with its own fonts (LocalizedData/<language>/LayoutData/Font.szs): Ⓐ Ⓑ Ⓧ Ⓨ are their characters U+E000 to U+E003.
// With a PlayStation pad those four cells of the loaded fonts' sheets are drawn again (here, as shapes: nothing of the
// game's pixels copied) as Cross, Circle, Triangle and Square in the game's ring: in menus the pad chooses with Cross
// and goes back with Circle (the menus' layout), and in play both A and B jump and both X and Y run, so each symbol
// names a button that does what the text says. Other pads and the keyboard get the game's own glyphs back (an Xbox
// pad's letters are the game's in menus). NL_BUTTON_ICONS=playstation forces the symbols (tests).
//
// The fonts are found in the game's memory by their CFNT headers (a scan on a worker thread every 2 s), read as the
// game relocated them (absolute pointers), and their cells changed on the main thread (nl_font_glyphs_frame), the
// renderer told of the writes (rt_mem_written). PWR_NL_FONTDBG=1 logs what is found.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include "cpu.h"
extern "C" void rt_mem_written(uint32_t start, uint32_t end);   // runtime.h (the renderer re-reads what was written)
#include "nl/button_glyphs.h"

namespace {

namespace G = NL::ButtonGlyphs;

struct Cell {
    uint32_t font = 0;                  // the CFNT header's address
    uint32_t sheet = 0;                 // the sheet image's address
    uint32_t sheet_w = 0, sheet_h = 0;  // its size in pixels
    int fmt = 0;                        // PICA texture format (8 A8, 9 IA4, 11 A4)
    int x0 = 0, y0 = 0, w = 0, h = 0;   // the cell in the sheet (image coordinates, y down)
    int glyph = 0;                      // 0..3: A, B, X, Y
    std::vector<uint8_t> original;      // the cell's pixels as the game had them (each a nibble or a byte)
    std::vector<uint8_t> mine;          // and as drawn here
    bool drawn = false;                 // our symbol is in it
};

std::mutex lock;
std::vector<Cell> cells;          // (lock)
std::vector<uint32_t> fonts;      // the fonts found (lock)
std::atomic<bool> scanning{false};
int dbg = -1;

bool InRam(uint32_t a, uint32_t n) { return a >= 0x14000000u && a + n <= 0x18000000u && a + n >= a; }

// a pixel's index in a PICA texture: 8x8 tiles in rows, Morton order inside. (The fonts' sheets are kept the other way up
// from other textures, so that their cells' places read from the top: checked against a sheet as the game has it.)
uint32_t PixelIndex(uint32_t w, uint32_t h, uint32_t x, uint32_t y) {
    (void)h;
    const uint32_t tile = (y / 8) * (w / 8) + x / 8;
    const uint32_t tx = x & 7, ty = y & 7;
    const uint32_t m = (tx & 1) | ((ty & 1) << 1) | ((tx & 2) << 1) | ((ty & 2) << 2) | ((tx & 4) << 2) | ((ty & 4) << 3);
    return tile * 64 + m;
}

// Read a font at `a` (its CFNT header): its button cells, or none when it is not a font as expected
void ReadFont(uint32_t a, std::vector<Cell>& out) {
    if (!InRam(a, 0x40) || rd16(a + 4) != 0xFEFF) return;
    const uint32_t header = rd16(a + 6);
    const uint32_t finf = a + header;
    if (!InRam(finf, 0x20) || std::memcmp(g_mem + finf, "FINF", 4)) return;
    const uint32_t ptglp = rd32(finf + 0x10), pcmap = rd32(finf + 0x18);
    // relocated by the game (absolute) or still offsets from the file's start
    const uint32_t tglp = (ptglp >= a ? ptglp : a + ptglp) - 8;
    uint32_t cmap = pcmap ? (pcmap >= a ? pcmap : a + pcmap) - 8 : 0;
    if (!InRam(tglp, 0x20) || std::memcmp(g_mem + tglp, "TGLP", 4)) return;
    const int cw = g_mem[tglp + 8], ch = g_mem[tglp + 9];
    const uint32_t sheet_size = rd32(tglp + 12);
    const uint32_t nsheets = rd16(tglp + 16), fmt = rd16(tglp + 18), cols = rd16(tglp + 20), rows = rd16(tglp + 22);
    const uint32_t sw = rd16(tglp + 24), sh = rd16(tglp + 26), psheet = rd32(tglp + 28);
    const uint32_t sheets = psheet >= a ? psheet : a + psheet;
    if (dbg > 0) std::fprintf(stderr, "fontglyphs: font %08x: cell %dx%d, %u sheets of %ux%u format %u (%u x %u cells, %u bytes) at %08x\n",
                              a, cw, ch, nsheets, sw, sh, fmt, cols, rows, sheet_size, sheets);
    if (fmt != 8 && fmt != 9 && fmt != 11) return;
    if (!cols || !rows || !sw || !sh || sw % 8 || sh % 8 || !InRam(sheets, sheet_size * nsheets)) return;
    int glyph_of[4] = {-1, -1, -1, -1};
    for (int guard = 0; cmap && guard < 64; guard++) {
        if (!InRam(cmap, 0x18) || std::memcmp(g_mem + cmap, "CMAP", 4)) break;
        const uint32_t lo = rd16(cmap + 8), hi = rd16(cmap + 10), method = rd16(cmap + 12), pnext = rd32(cmap + 16);
        for (uint32_t code = 0xE000; code <= 0xE003; code++) {
            if (code < lo || code > hi) continue;
            int idx = -1;
            if (method == 0) idx = static_cast<int>(rd16(cmap + 0x14) + code - lo);
            else if (method == 1) { const uint32_t v = rd16(cmap + 0x14 + 2 * (code - lo)); if (v != 0xFFFF) idx = static_cast<int>(v); }
            else if (method == 2) {
                const uint32_t n = rd16(cmap + 0x14);
                for (uint32_t k = 0; k < n && k < 0x4000; k++)
                    if (rd16(cmap + 0x16 + 4 * k) == code) { idx = static_cast<int>(rd16(cmap + 0x18 + 4 * k)); break; }
            }
            if (idx >= 0) glyph_of[code - 0xE000] = idx;
        }
        cmap = pnext ? (pnext >= a ? pnext : a + pnext) - 8 : 0;
    }
    const uint32_t per = cols * rows;
    for (int b = 0; b < 4; b++) {
        if (glyph_of[b] < 0) continue;
        const uint32_t g = static_cast<uint32_t>(glyph_of[b]), sheet = g / per, cell = g % per;
        if (sheet >= nsheets) continue;
        Cell c;
        c.font = a;
        c.glyph = b;
        c.sheet = sheets + sheet * sheet_size;
        c.sheet_w = sw;
        c.sheet_h = sh;
        c.fmt = static_cast<int>(fmt);
        c.x0 = static_cast<int>((cell % cols) * static_cast<uint32_t>(cw + 1) + 1);
        c.y0 = static_cast<int>((cell / cols) * static_cast<uint32_t>(ch + 1) + 1);
        c.w = cw;
        c.h = ch;
        if (c.x0 + c.w > static_cast<int>(sw) || c.y0 + c.h > static_cast<int>(sh)) continue;
        if (dbg > 0) std::fprintf(stderr, "fontglyphs:   U+%04X glyph %u: sheet %08x cell at %d,%d\n", 0xE000 + b, g, c.sheet, c.x0, c.y0);
        out.push_back(std::move(c));
    }
}

void Scan() {
    std::vector<uint32_t> found;
    for (uint32_t a = 0x14000000u; a < 0x18000000u - 0x40; a += 4) {
        const uint8_t* p = g_mem + a;
        if (p[0] == 'C' && p[1] == 'F' && p[2] == 'N' && (p[3] == 'T' || p[3] == 'U')) found.push_back(a);
    }
    std::vector<Cell> got;
    for (uint32_t a : found) ReadFont(a, got);
    std::lock_guard<std::mutex> g(lock);
    // keep the fonts already handled (their originals) when the same cells are found again
    for (auto& c : got) {
        for (auto& old : cells)
            if (old.font == c.font && old.sheet == c.sheet && old.x0 == c.x0 && old.y0 == c.y0) { c.original = old.original; c.mine = old.mine; c.drawn = old.drawn; }
    }
    cells = std::move(got);
    fonts = found;
}

// alpha 0..1 of a symbol at (u, v) in a unit box (0..1, y down): the game's ring, the pad's symbol inside
float Coverage(int glyph, float u, float v) {
    const float x = u - .5f, y = v - .5f, r = std::sqrt(x * x + y * y);
    const float ring = std::clamp((.47f - r) / .03f + .5f, 0.f, 1.f) * std::clamp((r - .39f) / .03f + .5f, 0.f, 1.f);
    float in = 0.f;
    const float t = .055f;   // the symbol's line half width
    switch (glyph) {
    case 0: {   // Cross
        const float d1 = std::fabs(x - y) * .7071f, d2 = std::fabs(x + y) * .7071f;
        if (std::fabs(x) < .2f && std::fabs(y) < .2f) in = std::clamp((t - std::min(d1, d2)) / .03f + .5f, 0.f, 1.f);
        break;
    }
    case 1:   // Circle
        in = std::clamp((t - std::fabs(r - .18f)) / .03f + .5f, 0.f, 1.f);
        break;
    case 2: {   // Triangle (apex up)
        const float ax = 0.f, ay = -.2f, bx = -.19f, by = .14f, cx = .19f, cy = .14f;
        auto seg = [&](float px, float py, float qx, float qy) {
            const float vx = qx - px, vy = qy - py, wx = x - px, wy = y - py;
            const float k = std::clamp((wx * vx + wy * vy) / (vx * vx + vy * vy), 0.f, 1.f);
            const float dx = wx - vx * k, dy = wy - vy * k;
            return std::sqrt(dx * dx + dy * dy);
        };
        const float d = std::min({seg(ax, ay, bx, by), seg(bx, by, cx, cy), seg(cx, cy, ax, ay)});
        in = std::clamp((t - d) / .03f + .5f, 0.f, 1.f);
        break;
    }
    case 3: {   // Square
        const float d = std::fabs(std::max(std::fabs(x), std::fabs(y)) - .16f);
        in = std::clamp((t - d) / .03f + .5f, 0.f, 1.f);
        break;
    }
    }
    return std::max(ring, in);
}

uint32_t SheetBytes(const Cell& c) { return c.fmt == 11 ? c.sheet_w * c.sheet_h / 2 : c.sheet_w * c.sheet_h; }
uint8_t GetPix(const Cell& c, int x, int y) {
    const uint32_t i = PixelIndex(c.sheet_w, c.sheet_h, static_cast<uint32_t>(c.x0 + x), static_cast<uint32_t>(c.y0 + y));
    if (c.fmt == 11) return static_cast<uint8_t>((g_mem[c.sheet + i / 2] >> ((i & 1) ? 4 : 0)) & 15);
    return g_mem[c.sheet + i];
}
void SetPix(const Cell& c, int x, int y, uint8_t v) {
    const uint32_t i = PixelIndex(c.sheet_w, c.sheet_h, static_cast<uint32_t>(c.x0 + x), static_cast<uint32_t>(c.y0 + y));
    if (c.fmt == 11) {
        uint8_t& b = g_mem[c.sheet + i / 2];
        b = (i & 1) ? static_cast<uint8_t>((b & 0x0F) | (v << 4)) : static_cast<uint8_t>((b & 0xF0) | (v & 15));
    } else {
        g_mem[c.sheet + i] = v;
    }
}
int Alpha(const Cell& c, uint8_t v) { return c.fmt == 11 ? v : c.fmt == 9 ? (v & 15) : v >> 4; }
std::vector<uint8_t> ReadCell(const Cell& c) {
    std::vector<uint8_t> v(static_cast<size_t>(c.w * c.h));
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) v[static_cast<size_t>(y * c.w + x)] = GetPix(c, x, y);
    return v;
}
void WriteCell(const Cell& c, const std::vector<uint8_t>& v) {
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) SetPix(c, x, y, v[static_cast<size_t>(y * c.w + x)]);
    rt_mem_written(c.sheet, c.sheet + SheetBytes(c));
}

void Draw(Cell& c) {
    c.original = ReadCell(c);
    // the game's glyph's bounds (its ring): the symbol drawn over the same place, at the same size
    int bx0 = c.w, by0 = c.h, bx1 = -1, by1 = -1;
    for (int y = 0; y < c.h; y++)
        for (int x = 0; x < c.w; x++)
            if (Alpha(c, c.original[static_cast<size_t>(y * c.w + x)]) > 3) {
                bx0 = std::min(bx0, x); by0 = std::min(by0, y); bx1 = std::max(bx1, x); by1 = std::max(by1, y);
            }
    if (bx1 < 0) { bx0 = 0; by0 = 0; bx1 = c.w - 1; by1 = c.h - 1; }
    const float side = static_cast<float>(std::max(bx1 - bx0 + 1, by1 - by0 + 1));
    const float cx = (static_cast<float>(bx0) + static_cast<float>(bx1) + 1.f) * .5f, cy = (static_cast<float>(by0) + static_cast<float>(by1) + 1.f) * .5f;
    c.mine.assign(static_cast<size_t>(c.w * c.h), 0);
    for (int y = 0; y < c.h; y++)
        for (int x = 0; x < c.w; x++) {
            float a = 0.f;   // 4x4 samples a pixel
            for (int s = 0; s < 16; s++) {
                const float px = static_cast<float>(x) + (static_cast<float>(s & 3) + .5f) / 4.f, py = static_cast<float>(y) + (static_cast<float>(s >> 2) + .5f) / 4.f;
                a += Coverage(c.glyph, (px - cx) / side + .5f, (py - cy) / side + .5f);
            }
            a /= 16.f;
            uint8_t v;
            if (c.fmt == 11) v = static_cast<uint8_t>(std::lround(a * 15.f));
            else if (c.fmt == 9) v = static_cast<uint8_t>(0xF0 | std::lround(a * 15.f));   // white, the alpha
            else v = static_cast<uint8_t>(std::lround(a * 255.f));
            c.mine[static_cast<size_t>(y * c.w + x)] = v;
        }
    WriteCell(c, c.mine);
    c.drawn = true;
}

void Restore(Cell& c) {
    if (!c.drawn || c.original.empty()) return;
    WriteCell(c, c.original);
    c.drawn = false;
}

double Seconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

extern "C" void nl_font_glyphs_frame(void) {
    if (dbg < 0) dbg = std::getenv("PWR_NL_FONTDBG") != nullptr;
    static double last_scan;
    const double now = Seconds();
    if (now - last_scan >= 2.0 && !scanning.exchange(true)) {
        last_scan = now;
        std::thread([] { Scan(); scanning = false; }).detach();
    }
    static int forced = -1;
    if (forced < 0) { const char* e = std::getenv("NL_BUTTON_ICONS"); forced = e && !std::strcmp(e, "playstation"); }
    const bool symbols = forced || G::device.load(std::memory_order_relaxed) == G::PlayStation;
    std::lock_guard<std::mutex> g(lock);
    for (auto& c : cells) {
        if (std::memcmp(g_mem + c.font, "CFN", 3)) continue;   // (gone)
        if (c.drawn && ReadCell(c) != c.mine) c.drawn = false;   // (the game loaded its font there again: its own pixels)
        if (symbols && !c.drawn) {
            Draw(c);
            if (dbg > 0) std::fprintf(stderr, "fontglyphs: U+%04X drawn as the PlayStation symbol (sheet %08x)\n", 0xE000 + c.glyph, c.sheet);
        } else if (!symbols && c.drawn) {
            Restore(c);
        }
    }
}
