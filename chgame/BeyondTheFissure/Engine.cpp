// The virtual machine: 64 tasks, 256 variables, as in src/engine/vm.cpp.
//
// Pages: FF is the framebuffer, 3 the background, and there is no RAM for more.
// Another page is drawn in the framebuffer and then put away in flash; there is
// room for one such page at a time. One that is only filled is just a colour.
#include "Engine.h"
#include <string.h>
#ifndef BTF_HOST
#include <CHGame.h>
#else
extern uint8_t gfx_fb[PAGE_BYTES];
#endif

// The picture: all of the framebuffer, or the middle of one of 128 lines.
#define SCREEN (gfx_fb + (GFX_H - SCREEN_H) / 2 * STRIDE)

namespace engine {

enum { IDLE = 0xFFFF, KILL = 0xFFFE, FIRST_PART = 16001, PARTS = 8 };
enum { V_RANDOM = 0x3C, V_SHOWN = 0xF7, V_SCROLL = 0xF9, V_ACTION = 0xFA, V_UP_DOWN = 0xE5, V_JUMP = 0xFB, V_LEFT_RIGHT = 0xFC,
       V_MASK = 0xFD, V_ACTION_MASK = 0xFE, V_MIRROR = 0xF1 };

int16_t vars[VARS];
uint8_t background[PAGE_BYTES] __attribute__((aligned(4)));
uint8_t wanted;

static uint16_t now[TASKS], next[TASKS], stack[TASKS];
static uint8_t paused[TASKS], pausedNext[TASKS];
static uint32_t seed;
static uint8_t depth, nextPalette, palette;
static bool stop, skipping;
static uint8_t work;                    // the page the script draws on
static uint8_t shades[32];
static uint8_t plain[3];                // pages 0 to 2: their colour, or DRAWN for the one put away
static bool drawing;                    // the framebuffer holds page `work` at the moment
enum { DRAWN = 0xFF };

static uint16_t pc, codeBlock, codeLoads;
static const uint8_t *code;

static uint8_t byte() {
    const uint16_t b = pc / BLOCK;
    if (b != codeBlock || codeLoads != store::loads) {
        code = store::block((uint8_t)(pack.code + b));
        codeBlock = b;
        codeLoads = store::loads;
    }
    return code[pc++ % BLOCK];
}
static uint16_t word() { uint16_t h = byte(); return (uint16_t)(h << 8 | byte()); }

static void startTasks() {
    memset(now, 0xFF, sizeof now);
    memset(next, 0xFF, sizeof next);
    memset(paused, 0, sizeof paused);
    memset(pausedNext, 0, sizeof pausedNext);
    now[0] = 0;
    codeBlock = 0xFFFF;
}

void reset() {
    memset(vars, 0, sizeof vars);
    vars[0x54] = 0x81; vars[0xBC] = 0x10; vars[0xC6] = 0x80; vars[0xF2] = 4000; vars[0xDC] = 33; vars[0xE4] = 20;
    seed = 12345;
    vars[V_RANDOM] = 12345;
    palette = nextPalette = 0xFF;
    skipping = drawing = false;
    work = 0xFF;
    wanted = NOTHING;
    raster::shades = shades;
    raster::page0 = 0;
    plain[0] = plain[1] = plain[2] = 0;
    startTasks();
}

void start(uint8_t part) {
    (void)part;
    wanted = NOTHING;
    startTasks();
}

void save(uint8_t *to) {
    memcpy(to, vars, 512);
    memcpy(to + 512, &seed, 4);
    to[516] = palette;
}

void restore(const uint8_t *from) {
    memcpy(vars, from, 512);
    memcpy(&seed, from + 512, 4);
    palette = NOTHING;                  // its colours are not known here
    nextPalette = from[516];
}

uint32_t sum(uint32_t s) {
    for (int16_t v : vars) s = (s << 5 | s >> 27) + (uint16_t)v;
    return s;
}

void input(int lr, int ud, bool action) {
    int m = (lr > 0 ? 1 : lr < 0 ? 2 : 0) | (ud > 0 ? 4 : ud < 0 ? 8 : 0);
    vars[V_UP_DOWN] = vars[V_JUMP] = (int16_t)ud;
    vars[V_LEFT_RIGHT] = (int16_t)lr;
    vars[V_MASK] = (int16_t)m;
    vars[V_ACTION] = action;
    vars[V_ACTION_MASK] = (int16_t)(m | (action ? 0x80 : 0));
    seed = seed * 1103515245u + 12345u;
    vars[V_RANDOM] = (int16_t)(seed >> 16);
}

// --- pages --------------------------------------------------------------------

static uint8_t *page(uint8_t n) {
    if (n == 3) return background;
    if (n < 3) return nullptr;
    board::waitForPicture();
    return skipping ? nullptr : SCREEN;
}

// Something is about to be drawn on page 0, 1 or 2.
static void open() {
    board::waitForPicture();
    if (plain[work] != DRAWN) raster::fill(SCREEN, plain[work]);
    else for (int y = 0; y < SCREEN_H; y++) {
        const uint8_t *row = store::kept(y);
        if (row) raster::copy(SCREEN + y * STRIDE, row, STRIDE);
    }
    raster::target = SCREEN;
    raster::onPage0 = work == 0;
    drawing = true;
}

static void close() {
    if (!drawing) return;
    drawing = false;
    raster::onPage0 = false;
    raster::target = nullptr;
    for (uint8_t &p : plain) if (p == DRAWN) p = 0;     // there is room for one
    plain[work] = DRAWN;
    raster::page0 = plain[0];
    store::keep(SCREEN);
}

static void select(uint8_t n) {
    close();
    work = n;
    raster::target = page(n);
}

static void fillPage(uint8_t n, uint8_t colour) {
    if (n < 3) {
        if (drawing && n == work) drawing = raster::onPage0 = false;    // all of that is painted over
        plain[n] = colour & 15;
        raster::page0 = plain[0];
        return;
    }
    if (n == 0xFF) close();
    uint8_t *p = page(n);
    if (p) raster::fill(p, colour);
}

static void copyPage(uint8_t from, uint8_t to) {
    if (to != 0xFF) return;
    close();
    const uint8_t n = from & 3;
    // This is how every picture begins, so here one can be left out to catch up.
    if (!(from & 0x80) || n == 3) skipping = board::late();
    uint8_t *d = page(0xFF);
    if (work == 0xFF) raster::target = d;
    if (!d) return;
    const int s = from & 0x80 ? vars[V_SCROLL] : 0;
    if (s < -199 || s > 199) return;
    const int down = s >= 0 ? s * 2 / 5 : -((4 - s * 2) / 5);   // rounded down, so both halves of the scroll meet
    const int first = down > 0 ? down : 0, last = down > 0 ? SCREEN_H : SCREEN_H + down;
    if (n == 3) {
        if (first < last) raster::copy(d + first * STRIDE, background + (first - down) * STRIDE, (last - first) * STRIDE);
        return;
    }
    for (int y = first; y < last; y++) {
        const uint8_t *row = plain[n] == DRAWN ? store::kept(y - down) : nullptr;
        if (row) raster::copy(d + y * STRIDE, row, STRIDE);
        else memset(d + y * STRIDE, plain[n] * 0x11, STRIDE);
    }
}

// The colours nearest to half way to black and to white.
static void makeShades(const uint16_t *rgb) {
    for (int t = 0; t < 2; t++) for (int i = 0; i < 16; i++) {
        int32_t best = 0x7FFFFFFF;
        for (int k = 0; k < 16; k++) {
            int d[3];
            for (int c = 0; c < 3; c++) d[c] = (rgb[k] >> c * 4 & 15) * 2 - (rgb[i] >> c * 4 & 15) - t * 15;
            int32_t e = 3 * d[2] * d[2] + 5 * d[1] * d[1] + 2 * d[0] * d[0];
            if (e < best) { best = e; shades[t * 16 + i] = (uint8_t)k; }
        }
    }
}

static void show(uint8_t n) {
    close();
    vars[V_SHOWN] = 0;
    if (n < 3) {                        // Stage 5 blackens the screen this way
        if (plain[n] == DRAWN) return;
        board::waitForPicture();
        raster::fill(SCREEN, plain[n]);
        skipping = false;
    }
    uint16_t out[16], *fresh = nullptr;
    if (nextPalette != 0xFF || palette == 0xFF) {
        uint8_t n = nextPalette == 0xFF ? 0 : nextPalette;
        if (n < 32 && n != palette) {
            const uint8_t *p = store::block((uint8_t)(pack.palettes + n / 16)) + n % 16 * 32;
            for (int i = 0; i < 16; i++) out[i] = (uint16_t)(p[i * 2] << 8 | p[i * 2 + 1]);
            makeShades(out);
            for (int i = 0; i < 16; i++) {
                int r = (out[i] >> 8 & 15) * 17, g = (out[i] >> 4 & 15) * 17, b = (out[i] & 15) * 17;
                out[i] = (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
            }
            palette = n;
            fresh = out;
        }
        nextPalette = 0xFF;
    }
    if (!skipping || fresh) board::show(fresh);
}

// --- the script ---------------------------------------------------------------

static bool compare(uint8_t how) {
    const int b = vars[byte()];
    int a;
    if (how & 0x80) a = vars[byte()];
    else if (how & 0x40) a = (int16_t)word();
    else a = byte();
    switch (how & 7) {
    case 0: return b == a;
    case 1: return b != a;
    case 2: return b > a;
    case 3: return b >= a;
    case 4: return b < a;
    case 5: return b <= a;
    }
    return false;
}

static void draw(uint8_t op) {
    int x, y, zoom = 64;
    uint32_t at;
    if (op & 0x80) {
        at = (uint32_t)((op & 0x7F) << 8 | byte()) << 1;
        x = byte(); y = byte();
        if (y > 199) { x += y - 199; y = 199; }
    } else {
        at = (uint32_t)word() << 1;
        x = byte();
        if (!(op & 0x20)) x = op & 0x10 ? vars[x] : (int16_t)(x << 8 | byte());
        else if (op & 0x10) x += 0x100;
        y = byte();
        if (!(op & 0x08)) y = op & 0x04 ? vars[y] : (int16_t)(y << 8 | byte());
        if ((op & 3) == 1) zoom = (uint16_t)vars[byte()];
        else if ((op & 3) == 2) zoom = byte();
    }
    if (work < 3 && !drawing) open();
    raster::mirror = vars[V_MIRROR] != 0;
    raster::shape(at, zoom, x, y);
}

static void run() {
    stop = false;
    depth = 0;
    while (!stop) {
        const uint8_t op = byte();
        if (op & 0xC0) { draw(op); continue; }
        uint8_t i, j;
        uint16_t n;
        switch (op) {
        case 0x00: i = byte(); vars[i] = (int16_t)word(); break;
        case 0x01: i = byte(); vars[i] = vars[byte()]; break;
        case 0x02: i = byte(); vars[i] = (int16_t)(vars[i] + vars[byte()]); break;
        case 0x03: i = byte(); vars[i] = (int16_t)(vars[i] + word()); break;
        case 0x04: n = word(); if (depth < TASKS) stack[depth++] = pc; pc = n; break;
        case 0x05: if (depth) pc = stack[--depth]; else stop = true; break;
        case 0x06: stop = true; break;
        case 0x07: pc = word(); break;
        case 0x08: i = byte(); n = word(); if (i < TASKS) next[i] = n; break;
        case 0x09: i = byte(); n = word(); if (--vars[i]) pc = n; break;
        case 0x0A: { bool yes = compare(byte()); n = word(); if (yes) pc = n; break; }
        case 0x0B: nextPalette = (uint8_t)(word() >> 8); break;
        case 0x0C:
            i = byte(); j = byte() & (TASKS - 1);
            if (j < i) break;       // as the PC version does: the third byte is then an instruction
            n = byte();
            for (; i <= j; i++) { if (n == 2) next[i] = KILL; else if (n < 2) pausedNext[i] = (uint8_t)n; }
            break;
        case 0x0D: select(byte()); break;
        case 0x0E: i = byte(); fillPage(i, byte()); break;
        case 0x0F: i = byte(); j = byte(); copyPage(i, j); break;
        case 0x10: show(byte()); break;
        case 0x11: pc = IDLE; stop = true; break;
        case 0x12: pc += 5; break;
        case 0x13: i = byte(); vars[i] = (int16_t)(vars[i] - vars[byte()]); break;
        case 0x14: i = byte(); vars[i] = (int16_t)(vars[i] & word()); break;
        case 0x15: i = byte(); vars[i] = (int16_t)(vars[i] | word()); break;
        case 0x16: i = byte(); vars[i] = (int16_t)((uint16_t)vars[i] << word()); break;
        case 0x17: i = byte(); vars[i] = (int16_t)((uint16_t)vars[i] >> word()); break;
        case 0x18: n = word(); byte(); i = byte(); board::sound((uint8_t)n, n ? i : 0, byte() & 3); break;
        case 0x19:
            n = word();
            if (n == 0) for (i = 0; i < 4; i++) board::sound(0, 0, i);
            else if (n >= FIRST_PART && n < FIRST_PART + PARTS) wanted = (uint8_t)(n - FIRST_PART);
            break;
        case 0x1A: pc += 5; break;
        default: stop = true; pc = IDLE;
        }
    }
}

void tick() {
    for (int i = 0; i < TASKS; i++) {
        paused[i] = pausedNext[i];
        if (next[i] != IDLE) {
            now[i] = next[i] == KILL ? (uint16_t)IDLE : next[i];
            next[i] = IDLE;
        }
    }
    for (int i = 0; i < TASKS; i++) {
        if (paused[i] || now[i] == IDLE) continue;
        pc = now[i];
        run();
        now[i] = pc;
    }
    close();
}

}  // namespace engine
