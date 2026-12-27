// Beyond the Fissure for the Game Gear and the Master System: a Z80 at 3.58 MHz and 8 KB of memory.
//
// All shapes were drawn when the cartridge was made (columns.py), and the scripts are programs of the Z80 (script.py). A
// picture is 160x100, half the original's each way. The console has no memory for one, so the cartridge brings 32 KB: the
// background (page 3) and the picture are in the first half of it, page 0 is in the second.
//
// A page is not drawn when the script says so, but written down. When it is to be shown its list is compared with the list
// the picture was made from: only where they differ is the background put back and drawn on, and only those tiles are sent.
#include <stdint.h>
#include <string.h>
#include "data.h"
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16;

#define COLS 20
#define H 100
#define COL_BYTES 400                       // a column of the picture: 100 lines of 4 bytes
#define PAGE ((u8 *)0x8000)                 // page 3, or page 0 in the other bank
#define PICTURE ((u8 *)0x8000 + 8000)
#define SRAM (*(volatile u8 *)0xFFFC)
#define SLOT1 (*(volatile u8 *)0xFFFE)
#define BANK(b) (bank1 = (b), SLOT1 = (b))
__sfr __at 0x00 port_start;
__sfr __at 0x7E port_line;
__sfr __at 0x7F port_sound;
__sfr __at 0xBE port_data;
__sfr __at 0xBF port_control;
__sfr __at 0xDC port_pad;

__at 0xC000 s16 var[256];
// By task; where they are matters to step() and run_all().
__at 0xC200 u8 next_bank[64];               // the script writes this and next_at itself
__at 0xC240 u8 off[64];
__at 0xC280 u8 off_next[64];
__at 0xC2C0 u8 task_bank[64];
__at 0xC300 u16 next_at[64];
__at 0xC380 u16 task_at[64];
volatile u8 bank1;                          // what is in slot 1; the interrupt puts that back
u8 next_palette; s16 zoom_now;
u8 arg[4];                                  // of what the script calls
struct { u8 bank; u16 at; } part_at;        // of the task that runs
extern volatile u8 paused;

typedef struct { u8 bank; u16 at; s8 col; s16 y; } Shape; // 6 bytes
Shape pick;
// for the assembly
struct { u8 bank; u8 *at; } picked; u8 *where; u8 skip, left;
extern void step(void), run_all(void), add(void), column(void), lines(void), even(void), send(void), send_fast(void);
extern u8 seek(void);

// --- pages -------------------------------------------------------------------------------------------------------------

typedef struct { u8 kind, page, again, page2, version, version2; s16 by, by2; } Base; // what is under the shapes
enum { SELF, COLOUR, COPY, PART, PARTS };   // what is there already; a colour (page); a page; one or two pieces of pages, moved up or down
#define MOST 124
Shape list[2][MOST];                 // of the picture: the one being written and the one it was made from
#define now 0
u8 count, held;
Base base, held_base;
#define STILL 100
Shape room[STILL];                   // of page 0 or 3, whichever is drawn on
u8 room_count, room_page, version[4];
u8 draw;                             // the page the script draws on: 0, 1 (the picture) or 3
u8 span[2 * COLS];               // lines to be drawn again, by column; none if lo > hi
static u8 slo[COLS], shi[COLS];             // lines the screen does not have yet
const u16 col_at[COLS] = {0, 400, 800, 1200, 1600, 2000, 2400, 2800, 3200, 3600, 4000, 4400, 4800, 5200, 5600, 6000, 6400, 6800, 7200, 7600};

#define lo span
#define hi (span + COLS)
#define IS_PICTURE(p) ((p) == 1 || (p) == 2 || (p) >= 0xFE)

static void none(u8 *l, u8 *h) { memset(l, 255, COLS); memset(h, 0, COLS); }
static void every(u8 *l, u8 *h) { memset(l, 0, COLS); memset(h, H - 1, COLS); }

// Its lines are marked in lo and hi.
static void mark(const Shape *s, u8 *l, u8 *h) {
    BANK(s->bank);
    const u8 *r = (const u8 *)s->at;
    const s16 y = s->y; const u8 at = s->col;
    for (u8 n = *r++; n; --n, r += 7) {
        const u8 c = at + r[0];
        if (c >= COLS) continue;
        s16 a = y + (s8)r[1], b = a + r[2] - 1;
        if (a >= H || b < 0) continue;
        if (a < 0) a = 0;
        if (b >= H) b = H - 1;
        if ((u8)a < l[c]) l[c] = a;
        if ((u8)b > h[c]) h[c] = b;
    }
}

// The shape on the page at `page`, only between lo and hi of each column.
const Shape *painted; u8 *page_at;
extern void paint_it(void);
#define paint(s, page) (painted = (s), page_at = (page), paint_it())

// What was written down for page 0 or 3 is drawn.
static void settle(void) {
    if (!room_count) return;
    static u8 l[COLS], h[COLS];
    memcpy(l, lo, COLS); memcpy(h, hi, COLS);
    every(lo, hi);
    if (!room_page) SRAM = 12;
    const Shape *s = room;
    for (u8 i = room_count; i; --i, ++s) paint(s, PAGE);
    SRAM = 8;
    room_count = 0; ++version[room_page];
    memcpy(lo, l, COLS); memcpy(hi, h, COLS);
}

u8 line[COL_BYTES];

// Lines a to b (and it) of a column of the picture get back what is under the shapes.
static void restore(u8 c, u8 a, u8 b) {
    u8 *const to = PICTURE + col_at[c];
    if (base.kind == COLOUR) { where = to + ((u16)a << 2); left = b - a + 1; skip = base.page; even(); return; }
    u8 page = base.page; s16 by = base.by;
    for (u8 n = base.kind == PARTS ? 2 : 1; n; --n, page = base.page2, by = base.by2) {
        s16 first = a, last = b;
        if (first < by) first = by;
        if (last >= H + by) last = H - 1 + by;
        if (first > last) continue;
        left = last - first + 1;
        where = to + ((u16)first << 2); picked.at = PAGE + col_at[c] + ((u16)(first - by) << 2);
        if (!page) { u8 *const t = where; SRAM = 12; where = line; lines(); SRAM = 8; where = t; picked.at = line; left = last - first + 1; }
        lines();
    }
}

static u8 same(const Shape *a, const Shape *b) { return a->at == b->at && a->y == b->y && a->col == b->col && a->bank == b->bank; }

// The picture as it is written down.
static void finish(void) {
    if (room_count && !room_page) settle();             // shapes can show page 0 through themselves
    if (base.kind >= COPY) {
        if (room_count && (room_page == base.page || base.kind == PARTS)) settle();
        base.version = version[base.page];
        if (base.kind == PARTS) base.version2 = version[base.page2];
    }
    const Shape *const l = list[now], *const old = list[now ^ 1];
    u8 whole = 0;
    if (base.kind != SELF && (base.kind != held_base.kind || memcmp(&base, &held_base, sizeof base))) { every(lo, hi); whole = 1; }
    else {
        none(lo, hi);
        u8 i = 0, k = 0;
        while (i < count && i < held && same(l + i, old + i)) ++i;
        k = i;
        if (k == held || base.kind == SELF) {       // only more than there was: that is drawn on top
            if (i < count) {
                const u8 from = i;
                for (; i < count; ++i) mark(l + i, lo, hi);
                for (u8 c = 0; c < COLS; ++c) { if (lo[c] < slo[c]) slo[c] = lo[c]; if (hi[c] > shi[c]) shi[c] = hi[c]; }
                every(lo, hi);
                for (i = from; i < count; ++i) paint(l + i, PICTURE);
            }
            goto drawn;
        }
        for (; i < count; ++i) {
            picked.at = (u8 *)(l + i); where = (u8 *)(old + k); left = held - k;
            const u8 m = k + seek();
            if (m == held) { mark(l + i, lo, hi); continue; }
            for (; k < m; ++k) mark(old + k, lo, hi);
            ++k;
        }
        for (; k < held; ++k) mark(old + k, lo, hi);
    }
    for (u8 c = 0; c < COLS; ++c) if (lo[c] <= hi[c]) {
        restore(c, lo[c], hi[c]);
        if (lo[c] < slo[c]) slo[c] = lo[c];
        if (hi[c] > shi[c]) shi[c] = hi[c];
    }
    { const Shape *s = l; for (u8 i = count; i; --i, ++s) paint(s, PICTURE); }
drawn:
    held_base = base; held = count;
    memcpy(list[now ^ 1], l, count * sizeof(Shape));    // the script may go on with this one
    (void)whole;
}

void add_slow(void) { // pick, on the page that is drawn on: what add() leaves
    if (draw != 1) {
        if (room_count && room_page != draw) settle();
        if (room_count == STILL) settle();
        room_page = draw; room[room_count++] = pick;
        return;
    }
    if (count == MOST) { finish(); base.kind = SELF; count = held = 0; }
    list[now][count++] = pick;
}

// --- what the script calls ----------------------------------------------------------------------------------------------

void page(void) { const u8 n = arg[0]; draw = IS_PICTURE(n) ? 1 : n & 3; }

void fill(void) {
    const u8 n = arg[0], c = arg[1];
    if (IS_PICTURE(n)) { base.kind = COLOUR; base.page = c; base.version = base.version2 = base.page2 = 0; base.by = base.by2 = 0; count = 0; return; }
    if (room_count && room_page != (n & 3)) settle();
    room_count = 0;
    if (!(n & 3)) SRAM = 12;
    for (u8 i = 0; i < COLS; ++i) { where = PAGE + col_at[i]; left = H; skip = c; even(); }
    SRAM = 8; ++version[n & 3];
}

static u8 added;                                // to the base of this picture, already?
void copy(void) {
    u8 from = arg[0], to = arg[1]; s16 by = 0;
    if (from < 0xFE && from & 0x80) {
        by = var[0xF9]; if (by < -199 || by > 199) return;
        by >>= 1;
        from &= 3;
    } else if (from < 0xFE) from &= 0xBF;
    if (IS_PICTURE(to)) {
        if (IS_PICTURE(from)) return;
        from &= 3;
        if (by && added && !count) {            // the second one of this picture: a page that is scrolled has another one behind it
            if (base.kind == PARTS) { base.page = base.page2; base.by = base.by2; }
            base.kind = PARTS; base.page2 = from; base.by2 = by; return;
        }
        added = 1;
        base.kind = by ? PART : COPY; base.page = from; base.by = by; base.page2 = 0; base.by2 = 0; base.version2 = 0; count = 0;
        return;
    }
    to &= 3;                                    // the game has none of these; they are here for completeness, and slow
    if (IS_PICTURE(from)) finish(); else from &= 3;
    settle();
    if (from == to) return;
    for (u8 c = 0; c < COLS; ++c) {
        if (!from) SRAM = 12;
        left = H; picked.at = (IS_PICTURE(from) ? PICTURE : PAGE) + col_at[c]; where = line; lines();
        SRAM = to ? 8 : 12;
        left = H; picked.at = line; where = PAGE + col_at[c]; lines();
        SRAM = 8;
    }
    ++version[to];
}

void tasks(void) {
    for (u8 a = arg[0]; a <= arg[1]; ++a) if (arg[2] == 2) next_bank[a] = 255; else if (arg[2] < 2) off_next[a] = arg[2];
}

// --- the screen -----------------------------------------------------------------------------------------------------------

static void reg(u8 n, u8 v) { __critical { port_control = v; port_control = 0x80 | n; } }
static void vram(u16 at) { __critical { port_control = at; port_control = (at >> 8) | 0x40; } }

// Tiles, column by column: 0 to 259 are the picture's, 260 is empty. From 261 on there is room for the first 14 columns once more: another
// scene is loaded there while the old one is still on the screen, and only the rest while nothing is.
#define TWICE 14
static u16 tile_of[COLS];                       // the first tile of each column
static u8 other;                                // which of the two the first columns are in

static void screen_init(void) {
    for (u8 c = 0; c < COLS; ++c) tile_of[c] = c * 13;
    reg(0, 0x06); reg(1, 0xA0); reg(2, 0xFF); reg(5, 0xFF); reg(6, 0xFB); reg(7, 0); reg(8, 0); reg(9, 2); reg(10, 255);
    vram(0); for (u16 i = 0; i < 0x4000; ++i) port_data = 0;
    __critical { port_control = 0; port_control = 0xC0; }
    for (u8 i = 0; i < 64; ++i) port_data = 0;
    vram(0x3F00); port_data = 0xD0;             // no sprites
    vram(0x3800);
    for (u8 y = 0; y < 28; ++y) for (u8 x = 0; x < 32; ++x) {
        const u8 c = x - 6, r = y - 6;
        const u16 t = c < COLS && r < 13 ? (u16)c * 13 + r : 0x800 | 260;   // all colours of the second palette are black
        port_data = t; port_data = t >> 8;
    }
}

volatile u16 clock;                      // sixtieths of a second
static volatile u8 pad, tapped;
u16 due; static u8 fifths;               // in sixtieths and fifths of them: a tick of the game is 6/5
u8 left_out;
static u8 colours_bank; static const u8 *colours_at; // to be set with the next picture that is shown; they can be of the part before this one
static const u8 *palettes; static u8 palettes_bank;
static u8 shades[32], below = 255;

#define LATE 2
#define LEAVE 5
static void colours(void) {
    BANK(colours_bank);
    memcpy(shades, colours_at, COLOUR_BYTES);
    colours_bank = 0;
    __critical { port_control = 0; port_control = 0xC0; }
    for (u8 i = 0; i < COLOUR_BYTES; ++i) port_data = shades[i];
    // The last row of tiles is half below the picture: that half has the darkest colour.
    u8 best = 0, least = 255;
    for (u8 i = 0; i < 16; ++i) {
        #ifdef GAME_GEAR
        const u8 v = shades[i * 2], s = (v & 15) + (v >> 4) * 2 + shades[i * 2 + 1];
        #else
        const u8 v = shades[i], s = (v & 3) + (v >> 2 & 3) * 2 + (v >> 4);
        #endif
        if (s < least) { least = s; best = i; }
    }
    if (best != below) {
        below = best;
        for (u8 c = 0; c < COLS; ++c) { vram(((tile_of[c] + 12) << 5) + 16); for (u8 i = 0; i < 4; ++i) for (u8 p = 1; p < 16; p <<= 1) port_data = best & p ? 255 : 0; }
    }
}

static void show_tiles(u8 c, u8 to, u8 dark) {
    for (; c < to; ++c) if (slo[c] <= shi[c]) {
        const u8 a = slo[c] >> 3, b = shi[c] >> 3;
        if (b == 12) {                          // half a tile
            vram((tile_of[c] + 12) << 5);
            const u8 *p = PICTURE + col_at[c] + 384;
            for (u8 i = 16; i; --i) port_data = *p++;
            if (a == 12) continue;
        }
        where = (u8 *)((tile_of[c] + a) << 5); picked.at = PICTURE + col_at[c] + ((u16)a << 5);
        left = (b == 12 ? 12 : b + 1) - a;
        if (dark) send_fast(); else send();
    }
}

// Until there is time for so many tiles before the picture's first line, 46; or if there never is, until its last one, 145, is over.
static void hidden(u16 tiles) {
    const u8 need = tiles < 40 ? tiles << 2 : 160;  // lines
    for (;;) {
        const u8 l = port_line;
        if (l >= 146) { if (l < 150 || (u8)(l - 146) + need <= 156) return; }
        else if (l + need <= 46) return;
    }
}

void show(void) {
    var[0xF7] = 0; added = 0;
    if (next_palette != 255) { colours_bank = palettes_bank; colours_at = palettes + (u16)(next_palette & 31) * COLOUR_BYTES; next_palette = 255; }
    if (!IS_PICTURE(arg[0])) { arg[1] = 0xFF; copy(); }
    fifths += var[0xFF] * 6;
    while (fifths >= 5) { fifths -= 5; ++due; }
    s16 late; __critical { late = clock - due; }
    if (late > LATE && left_out < LEAVE) { ++left_out; return; }
    left_out = 0;
    finish();
    __critical { late = clock - due; }
    if (late > 30) due += late;                 // too far behind to catch up
    while (late < 0) { __critical { late = clock - due; } }
    u16 tiles = 0;
    for (u8 c = 0; c < COLS; ++c) if (slo[c] <= shi[c]) tiles += (shi[c] >> 3) - (slo[c] >> 3) + 1;
    if (tiles > 200 && colours_bank) {              // another scene
        every(slo, shi);
        other ^= 1; below = 255;
        for (u8 c = 0; c < TWICE; ++c) tile_of[c] = c * 13 + (other ? 261 : 0);
        show_tiles(0, TWICE, 0);
        hidden(300);
        reg(1, 0xA0);
        colours();
        for (u8 r = 0; r < 13; ++r) {
            vram(0x3800 + ((u16)(r + 6) << 6) + 12);
            for (u8 c = 0; c < TWICE; ++c) { const u16 t = tile_of[c] + r; port_data = t; port_data = t >> 8; }
        }
        show_tiles(TWICE, COLS, 1);
    } else {
        hidden(tiles);
        if (colours_bank) colours();
        show_tiles(0, COLS, 0);
    }
    none(slo, shi);
    reg(1, 0xE0);
}

// --- sound ----------------------------------------------------------------------------------------------------------------

// Four voices, each with a tone and a noise (sound.py). A voice has the square wave of its own number, the fourth one that is free;
// the one noise there is goes to the loudest.
static struct { u8 bank; const u8 *at, *start; u8 quieter; } voice[4];
static u8 noise_was = 255;
static const u8 softer[16] = {15, 12, 9, 7, 6, 5, 4, 4, 3, 2, 2, 2, 1, 1, 0, 0}; // for the game's volumes, 0 to 63, by 4

void play(void) {
    const u8 c = arg[2] & 3, v = arg[3];
    __critical {
        voice[c].bank = 0;
        if (v) {
            voice[c].quieter = softer[v > 63 ? 15 : v >> 2];
            voice[c].at = voice[c].start = (const u8 *)sounds[arg[0]].at; voice[c].bank = sounds[arg[0]].bank;
        }
    }
}
static void quiet(void) { for (u8 i = 0; i < 4; ++i) voice[i].bank = 0; }

static void sing(void) {
    u8 noise = 15, pitch = 0, used = 0;
    for (u8 i = 0; i < 4; ++i) {
        const u8 bank = voice[i].bank;
        if (!bank) continue;
        SLOT1 = bank;
        const u8 *p = voice[i].at;
        if (p[2] >= 254) { if (p[2] == 255) { voice[i].bank = 0; continue; } p = voice[i].start; }
        const u8 q = voice[i].quieter, b = p[1];
        u8 t = (b >> 4) + q; const u8 n = p[2] + q;
        if (n < noise) { noise = n; pitch = b >> 2 & 3; }
        if (t < 15) {
            u8 c = i;
            if (c == 3) { c = !(used & 1) ? 0 : !(used & 2) ? 1 : 2; if (used & 1 << c) t = 15; }
            if (t < 15) {
                used |= 1 << c; c <<= 5;
                port_sound = 0x80 | c | (p[0] & 15); port_sound = (b & 3) << 4 | p[0] >> 4;
                port_sound = 0x90 | c | t;
            }
        }
        voice[i].at = p + 3;
    }
    if (!(used & 1)) port_sound = 0x9F;
    if (!(used & 2)) port_sound = 0xBF;
    if (!(used & 4)) port_sound = 0xDF;
    if (noise < 15 && pitch != noise_was) { port_sound = 0xE4 | pitch; noise_was = pitch; } // writing it starts the noise anew
    port_sound = 0xF0 | noise;
}

void load(void);

void tick(void) {
    ++clock;
    if (paused & 2) { port_sound = 0x9F; port_sound = 0xBF; port_sound = 0xDF; port_sound = 0xFF; } else sing();
    const u8 p = ~port_pad;
    pad = p; tapped |= p;
}

// --- the machine ------------------------------------------------------------------------------------------------------------

static u8 part_next;
void load(void) {
    const u16 r = arg[1] << 8 | arg[0];
    if (!r) quiet(); else if (r >= 16000) part_next = r - 16000;
}

static void start_part(u8 n) {
    quiet();
    const u8 i = n == 9 ? 8 : n;
    palettes_bank = parts[i].pal_bank; palettes = (const u8 *)parts[i].pal;
    var[0xE4] = 20;
    memset(task_bank, 0, 64); memset(next_bank, 0, 64); memset(off, 0, 64); memset(off_next, 0, 64);
    task_bank[0] = parts[i].bank; task_at[0] = parts[i].at;
}

#ifdef BTF_REPLAY
static u16 replay_at, replay_used;
#endif
static u8 keys(void) { // right, left, down, up, action
#ifdef BTF_REPLAY
    BANK(REPLAY_BANK);
    const u16 *r = (const u16 *)REPLAY_AT + replay_at * 2;
    if (*r == replay_used) { r += 2; ++replay_at; replay_used = 0; }
    if (!*r) return 0;
    ++replay_used;
    return r[1];
#else
    u8 j; __critical { j = pad | tapped; tapped = 0; }
    #ifdef GAME_GEAR
    static u8 start; const u8 s = port_start & 0x80;
    if (!s && start) paused = 1;
    start = s;
    #endif
    if (paused) {
        paused = 2;                             // the interrupt keeps the sound off meanwhile
        #ifdef GAME_GEAR
        while (!(port_start & 0x80)) {}
        while (port_start & 0x80) {}
        start = 0;
        #else
        while (paused == 2) {}
        #endif
        paused = 0; tapped = 0; __critical { due = clock; }
    }
    return (j & 8 ? 1 : j & 4 ? 2 : 0) | (j & 2 ? 4 : 0) | (j & 33 ? 8 : 0) | (j & 16);
#endif
}

void main(void) {
    screen_init(); below = 255; noise_was = 255; // nothing else sets what has a value from the start
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    next_palette = 255; draw = 1; base.kind = COLOUR; part_next = 1;
    none(slo, shi); every(slo, shi);
    #ifdef PROFILE
    reg(10, 28); reg(0, 0x16);
    #endif
    __asm__("ei");
    for (;;) {
        if (part_next) { start_part(part_next); part_next = 0; }
        step();
        const u8 k = keys();
        var[0xFB] = var[0xE5] = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0;
        var[0xFD] = k & 15;
        var[0xFA] = k & 16 ? 1 : 0;
        var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        run_all();
    }
}
