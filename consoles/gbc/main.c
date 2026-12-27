// Beyond the Fissure for the Game Boy Color: an 8-bit processor at 8.4 MHz, 32 KB of memory and 32 more in the cartridge.
//
// The engine is the Game Gear's (../sms/main.c): shapes drawn when the cartridge was made, scripts as programs, a picture of 160x100, and only
// what differs from the last picture drawn again. New here: a tile has 4 colours, of 8 sets. The picture is kept with all 16, and the tiles that
// changed are made from it by programs that belong to the scene (reduce.py). Every tile has two places in the video memory. The new ones go where
// they are not seen, and then all are shown at once.
#include <stdint.h>
#include <string.h>
#include "data.h"
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16;

#define COLS 20
#define H 100
#define COL_BYTES 400                       // a column of the picture: 100 lines of 4 bytes
#define PAGE ((u8 *)0xA000)                 // page 3, or page 0 in the other bank
#define PICTURE ((u8 *)0xD000)              // columns 0 to 9, or 10 to 19 in the other bank
#define SRAM(b) (*(volatile u8 *)0x4000 = (b)) // 0: page 3, 1: page 0
#define BANK(b) (bank1 = (b), *(volatile u8 *)0x2000 = (b))
__sfr __at 0x00 r_pad;
__sfr __at 0x0F r_if;
__sfr __at 0x40 r_lcdc;
__sfr __at 0x41 r_stat;
__sfr __at 0x42 r_scy;
__sfr __at 0x43 r_scx;
__sfr __at 0x45 r_lyc;
__sfr __at 0x4A r_wy;
__sfr __at 0x4B r_wx;
__sfr __at 0x4F r_vbk;
__sfr __at 0x68 r_bcps;
__sfr __at 0x69 r_bcpd;
__sfr __at 0x70 r_svbk;
#define SOUND(n) (*(volatile u8 *)(0xFF10 + (n)))

__at 0xC000 s16 var[256];
// By task; where they are matters to step() and run_all().
__at 0xC200 u8 next_bank[64];               // the script writes this and next_at itself
__at 0xC240 u8 off[64];
__at 0xC280 u8 off_next[64];
__at 0xC2C0 u8 task_bank[64];
__at 0xC300 u16 next_at[64];
__at 0xC380 u16 task_at[64];
volatile u8 bank1;                          // what is at 4000; the interrupt puts that back
u8 next_palette; s16 zoom_now;
u8 arg[4];                                  // of what the script calls
struct { u8 bank; u16 at; } part_at;        // of the task that runs
static volatile u8 paused;

typedef struct { u8 bank; u16 at; s8 col; s16 y; } Shape; // 6 bytes
Shape pick;
// for the assembly
struct { u8 bank; u8 *at; } picked; u8 *where; u8 skip, left;
extern void step(void), run_all(void), add(void), lines(void), even(void), tiles(void);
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
#define room ((Shape *)0xD000)              // of page 0 or 3, whichever is drawn on; in bank 4
u8 room_count, room_page, version[4];
u8 draw;                             // the page the script draws on: 0, 1 (the picture) or 3
u8 span[2 * COLS];               // lines to be drawn again, by column; none if lo > hi
static u8 slo[COLS], shi[COLS];             // lines the screen does not have yet
const u16 col_at[COLS] = {40960, 41360, 41760, 42160, 42560, 42960, 43360, 43760, 44160, 44560, 44960, 45360, 45760, 46160, 46560, 46960, 47360, 47760, 48160, 48560};
const u16 pic_at[COLS] = {53248, 53648, 54048, 54448, 54848, 55248, 55648, 56048, 56448, 56848, 53248, 53648, 54048, 54448, 54848, 55248, 55648, 56048, 56448, 56848};
#define PIC(c) (r_svbk = (c) < 10 ? 1 : 2, (u8 *)pic_at[c])

#define lo span
#define hi (span + COLS)
#define IS_PICTURE(p) ((p) == 1 || (p) == 2 || (p) >= 0xFE)

static void none(u8 *l, u8 *h) { memset(l, 255, COLS); memset(h, 0, COLS); }
static void every(u8 *l, u8 *h) { memset(l, 0, COLS); memset(h, H - 1, COLS); }

// The shape on a page, only between lo and hi of each column.
const Shape *painted; u8 on_page;             // on_page: 0 the picture, 1 page 3, 2 page 0
extern void paint_it(void), mark_it(void);  // mark_it: its lines are taken into lo and hi
#define paint(s, page) (painted = (s), on_page = (page), paint_it())
#define mark(s) (painted = (s), mark_it())

// What was written down for page 0 or 3 is drawn.
static void settle(void) {
    if (!room_count) return;
    static u8 l[COLS], h[COLS];
    memcpy(l, lo, COLS); memcpy(h, hi, COLS);
    every(lo, hi);
    SRAM(!room_page);
    static Shape one;
    for (u8 i = 0; i < room_count; ++i) { r_svbk = 4; one = room[i]; paint(&one, room_page ? 1 : 2); }
    room_count = 0; ++version[room_page];
    memcpy(lo, l, COLS); memcpy(hi, h, COLS);
}

// Lines a to b (and it) of a column of the picture get back what is under the shapes.
static void restore(u8 c, u8 a, u8 b) {
    u8 *const to = PIC(c);
    if (base.kind == COLOUR) { where = to + ((u16)a << 2); left = b - a + 1; skip = base.page; even(); return; }
    u8 page = base.page; s16 by = base.by;
    for (u8 n = base.kind == PARTS ? 2 : 1; n; --n, page = base.page2, by = base.by2) {
        s16 first = a, last = b;
        if (first < by) first = by;
        if (last >= H + by) last = H - 1 + by;
        if (first > last) continue;
        left = last - first + 1;
        where = to + ((u16)first << 2); picked.at = (u8 *)col_at[c] + ((u16)(first - by) << 2);
        SRAM(!page);
        lines();
    }
}

static u8 same(const Shape *a, const Shape *b) { return a->at == b->at && a->y == b->y && a->col == b->col && a->bank == b->bank; }

// The picture as it is written down.
static u8 afresh;                           // the sets that tiles have mean nothing for this picture
static void finish(void) {
    if (room_count && !room_page) settle();             // shapes can show page 0 through themselves
    if (base.kind >= COPY) {
        if (room_count && (room_page == base.page || base.kind == PARTS)) settle();
        base.version = version[base.page];
        if (base.kind == PARTS) base.version2 = version[base.page2];
    }
    const Shape *const l = list[now], *const old = list[now ^ 1];
    if (base.kind != SELF && (base.kind != held_base.kind || memcmp(&base, &held_base, sizeof base))) { every(lo, hi); afresh = 1; }
    else {
        none(lo, hi);
        u8 i = 0, k = 0;
        while (i < count && i < held && same(l + i, old + i)) ++i;
        k = i;
        if (k == held || base.kind == SELF) {       // only more than there was: that is drawn on top
            if (i < count) {
                const u8 from = i;
                for (; i < count; ++i) mark(l + i);
                for (u8 c = 0; c < COLS; ++c) { if (lo[c] < slo[c]) slo[c] = lo[c]; if (hi[c] > shi[c]) shi[c] = hi[c]; }
                every(lo, hi);
                for (i = from; i < count; ++i) paint(l + i, 0);
            }
            goto drawn;
        }
        for (; i < count; ++i) {
            picked.at = (u8 *)(l + i); where = (u8 *)(old + k); left = held - k;
            const u8 m = k + seek();
            if (m == held) { mark(l + i); continue; }
            for (; k < m; ++k) mark(old + k);
            ++k;
        }
        for (; k < held; ++k) mark(old + k);
    }
    for (u8 c = 0; c < COLS; ++c) if (lo[c] <= hi[c]) {
        restore(c, lo[c], hi[c]);
        if (lo[c] < slo[c]) slo[c] = lo[c];
        if (hi[c] > shi[c]) shi[c] = hi[c];
    }
    { const Shape *s = l; for (u8 i = count; i; --i, ++s) paint(s, 0); }
drawn:
    held_base = base; held = count;
    memcpy(list[now ^ 1], l, count * sizeof(Shape));    // the script may go on with this one
}

void add_slow(void) { // pick, on the page that is drawn on: what add() leaves
    if (draw != 1) {
        if (room_count && room_page != draw) settle();
        if (room_count == STILL) settle();
        room_page = draw; r_svbk = 4; room[room_count++] = pick;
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
    SRAM(!(n & 3));
    for (u8 i = 0; i < COLS; ++i) { where = (u8 *)col_at[i]; left = H; skip = c; even(); }
    ++version[n & 3];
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
        r_svbk = 4;                             // by way of bank 4: the two pages are never there at the same time
        if (IS_PICTURE(from)) picked.at = PIC(c); else { SRAM(!from); left = H; picked.at = (u8 *)col_at[c]; where = (u8 *)0xD800; lines(); picked.at = (u8 *)0xD800; }
        SRAM(!to); left = H; where = (u8 *)col_at[c]; lines();
    }
    ++version[to];
}

void tasks(void) {
    for (u8 a = arg[0]; a <= arg[1]; ++a) if (arg[2] == 2) next_bank[a] = 255; else if (arg[2] < 2) off_next[a] = arg[2];
}

// --- the screen -----------------------------------------------------------------------------------------------------------

// Tile r of column c is number c * 12 + r, in both banks of the video memory: one is on the screen, the other is where the next one goes. The
// last row is half a tile high and has only one place, 240 to 249 in the first bank or the second. 250 is empty.
#define ATTR ((u8 *)0xC440)                 // 13 rows of 32: which set (0 to 7) and which bank (8)
#define LOW ((u8 *)0xC5E0)                  // the last row's tiles
#define COLOURS ((u8 *)0xC740)
#define PRODUCT ((u8 *)0xD000)
u8 *t_src, *t_attr, *t_vram; u8 t_left, t_pic, t_last;
u8 scene_bank; u16 scene_at;                // the programs that make this scene's tiles
volatile u8 flip, new_colours;              // for the interrupt: there is another picture; and its colours

static void screen_init(void) {
    for (u8 b = 0; b < 2; ++b) {
        r_vbk = b;
        for (u8 *p = (u8 *)0x8000; p != (u8 *)0xA000; ++p) *p = 0;
        if (!b) {
            memset((u8 *)0x9800, 250, 0x800);
            for (u8 c = 0; c < COLS; ++c) for (u8 r = 0; r < 13; ++r) *((u8 *)0x9800 + ((u16)r << 5) + c) = r == 12 ? 240 + c % 10 : c * 12 + r;
        }
    }
    r_vbk = 0;
    for (u8 c = 10; c < COLS; ++c) ATTR[384 + c] = 8;
    r_bcps = 0x80; for (u8 i = 0; i < 64; ++i) r_bcpd = 0;
    r_svbk = 3;                             // products, for choosing a set: 0 to 15 pixels, how far off
    for (u8 n = 0; n < 16; ++n) { u16 v = 4; for (u8 d = 0; ; ++d, v += n) { const u16 q = v >> 3; PRODUCT[(u16)n << 8 | d] = q > 255 ? 255 : q; if (d == 255) break; } }
    r_scy = (u8)-22; r_scx = 0; r_wy = 122; r_wx = 7; r_lyc = 20;
    r_stat = 0x40;
    r_lcdc = 0xF1;                          // the window lies over all that is below the picture
}

volatile u16 clock;                      // sixtieths of a second
static volatile u8 pad, tapped;
u16 due; static u8 fifths;               // in sixtieths and fifths of them: a tick of the game is 6/5
u8 left_out;
static u8 colours_bank; static const u8 *colours_at; // to be set with the next picture that is shown; they can be of the part before this one
static const u8 *palettes; static u8 palettes_bank;

#define LATE 2
#define LEAVE 5
#define RUSH 16                             // sixtieths: as far behind as it may catch up. More would be a jump: after a stop the game goes on where it was
static u8 dark;                             // all colours are black: tiles can wait until there is something to see
static void colours(void) {                 // of the picture that is made now; the interrupt has taken the last ones
    BANK(colours_bank); colours_bank = 0;
    const u8 *const p = colours_at; const u16 at = p[0] | p[1] << 8;
    memcpy(COLOURS, p + 4, 64); new_colours = 1;
    dark = p[3];
    if (!dark && (at != scene_at || p[2] != scene_bank)) { scene_at = at; scene_bank = p[2]; every(slo, shi); afresh = 1; }
}

static void make_tiles(void) {
    for (u8 c = 0; c < COLS; ++c) if (slo[c] <= shi[c]) {
        u8 a = slo[c] >> 3, b = shi[c] >> 3;
        u8 *const p = PIC(c); t_pic = c < 10 ? 1 : 2;
        if (b == 12) {
            t_src = p + 384; t_attr = ATTR + 384 + c; t_vram = LOW + ((u16)c << 4); t_left = 1; t_last = 1; tiles();
            if (a == 12) continue;
            b = 11;
        }
        t_src = p + ((u16)a << 5); t_attr = ATTR + ((u16)a << 5) + c; t_vram = (u8 *)0x8000 + ((u16)(u8)(c * 12 + a) << 4); t_left = b - a + 1; t_last = 0; tiles();
    }
    while (!(*(volatile u8 *)0xFF55 & 0x80)) {} // the last one is there
}

void show(void) {
    var[0xF7] = 0; added = 0;
    if (next_palette != 255) { colours_bank = palettes_bank; colours_at = palettes + (u16)(next_palette & 31) * 68; next_palette = 255; }
    if (!IS_PICTURE(arg[0])) { arg[1] = 0xFF; copy(); }
    fifths += var[0xFF] * 6;
    while (fifths >= 5) { fifths -= 5; ++due; }
    s16 late; __critical { late = clock - due; }
    if (late > LATE && left_out < LEAVE) { ++left_out; return; }
    left_out = 0;
    finish();
    while (flip) {}                             // what the last picture left free is still on the screen
    if (colours_bank) colours();
    if (afresh) { afresh = 0; for (u8 *q = ATTR; q != LOW; ++q) *q &= 0x0F; }
    if (!dark) { make_tiles(); none(slo, shi); }
    __critical { late = clock - due; }
    if (late > RUSH) due += late - RUSH;
    while (late < 0) { __critical { late = clock - due; } }
    flip = 1;
}

// --- sound ----------------------------------------------------------------------------------------------------------------

// Four voices, each with a tone and a noise (sound.py). The first is the music's and has the channel that plays a drawn wave, a soft one; the next
// two have the square waves, and the fourth whichever is free. The one noise there is goes to the loudest.
static struct { u8 bank; const u8 *at, *start; u8 quieter; } voice[4];
static const u8 softer[16] = {15, 12, 9, 7, 6, 5, 4, 4, 3, 2, 2, 2, 1, 1, 0, 0}; // for the game's volumes, 0 to 63, by 4
static const u8 loud[16] = {15, 12, 9, 8, 6, 5, 4, 3, 2, 2, 2, 1, 1, 1, 1, 0};  // for steps of 2 decibels
static const u8 wave_loud[16] = {0x20, 0x20, 0x20, 0x40, 0x40, 0x40, 0x40, 0x40, 0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0, 0};
static const u8 wave[16] = {0x9B, 0xDF, 0xFF, 0xED, 0xCB, 0xAA, 0xA9, 0x98, 0x76, 0x65, 0x55, 0x43, 0x21, 0x00, 0x02, 0x46};
static const u8 hiss[4] = {0x35, 0x45, 0x55, 0x55};
static u8 was[4];                               // each channel's loudness: setting it starts it anew, so only when it changes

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

static void sound_init(void) {
    SOUND(0x16) = 0x80; SOUND(0x14) = 0x77; SOUND(0x15) = 0xFF; SOUND(0) = 0; SOUND(1) = SOUND(6) = 0x80;
    SOUND(0x0A) = 0; for (u8 i = 0; i < 16; ++i) SOUND(0x20 + i) = wave[i];
    SOUND(0x0A) = 0x80; SOUND(0x0C) = 0; SOUND(0x0E) = 0x80;
    for (u8 i = 0; i < 4; ++i) was[i] = 255;
}

static void tone(u8 c, u16 n, u8 quieter) {    // n: 131072 / Hz
    if (c == 2) {
        n = 2048 - (n >> 1);
        const u8 v = wave_loud[quieter]; if (v != was[2]) { SOUND(0x0C) = v; was[2] = v; }
        SOUND(0x0D) = n; SOUND(0x0E) = n >> 8;
        return;
    }
    volatile u8 *const r = &SOUND(c ? 7 : 2); const u8 v = loud[quieter]; n = 2048 - n;
    r[1] = n;
    if (v != was[c]) { was[c] = v; r[0] = v << 4 | 8; r[2] = n >> 8 | 0x80; } else r[2] = n >> 8;
}
static void hush(u8 c) {
    if (!was[c]) return;
    was[c] = 0;
    if (c == 2) SOUND(0x0C) = 0; else { SOUND(c ? 7 : 2) = 8; SOUND(c ? 9 : 4) = 0x87; }
}

static void sing(void) {
    u8 noise = 15, pitch = 0, used = 0;
    for (u8 i = 0; i < 4; ++i) {
        const u8 bank = voice[i].bank;
        if (!bank) continue;
        *(volatile u8 *)0x2000 = bank;
        const u8 *p = voice[i].at;
        if (p[2] >= 254) { if (p[2] == 255) { voice[i].bank = 0; continue; } p = voice[i].start; }
        const u8 q = voice[i].quieter, b = p[1];
        const u8 t = (b >> 4) + q, n = p[2] + q;
        if (n < noise) { noise = n; pitch = b >> 2 & 3; }
        if (t < 15) {
            const u8 c = i == 0 ? 2 : i < 3 ? i - 1 : !(used & 1) ? 0 : !(used & 2) ? 1 : 2;
            if (!(used & 1 << c)) { used |= 1 << c; tone(c, (u16)(b & 3) << 8 | p[0], t); }
        }
        voice[i].at = p + 3;
    }
    for (u8 c = 0; c < 3; ++c) if (!(used & 1 << c)) hush(c);
    const u8 v = noise < 15 ? loud[noise] << 4 : 0;
    if (v != was[3] || (v && hiss[pitch] != SOUND(0x12))) { was[3] = v; SOUND(0x12) = hiss[pitch]; SOUND(0x11) = v | 8; SOUND(0x13) = 0x80; }
}

void load(void);

void tick(void) {
    ++clock;
    if (paused) { for (u8 c = 0; c < 3; ++c) hush(c); if (was[3]) { was[3] = 0; SOUND(0x11) = 8; SOUND(0x13) = 0x80; } } else sing();
    r_pad = 0x20; u8 d = r_pad; d = r_pad;      // right, left, up, down
    r_pad = 0x10; u8 b = r_pad; b = r_pad; b = r_pad; b = r_pad; // A, B, select, start
    r_pad = 0x30;
    d = ~d; b = ~b;
    const u8 p = (d >> 2 & 3) | (d & 2) << 1 | (d & 1) << 3 | (b & 2) << 3 | (b & 1) << 5 | (b & 8) << 4; // up, down, left, right, B, A, start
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
    static u8 start; const u8 s = pad & 0x80;
    if (s && !start) {
        paused = 1;                             // the interrupt keeps the sound off meanwhile
        while (pad & 0x80) {}
        while (!(pad & 0x80)) {}
        paused = 0; tapped = 0; __critical { due = clock; }
    }
    start = s;
    return (j & 8 ? 1 : j & 4 ? 2 : 0) | (j & 2 ? 4 : 0) | (j & 33 ? 8 : 0) | (j & 16);
#endif
}

void main(void) {
    screen_init(); sound_init(); scene_bank = 0;
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    next_palette = 255; draw = 1; base.kind = COLOUR; part_next = 1;
    none(slo, shi); every(slo, shi);
    r_if = 0; *(volatile u8 *)0xFFFF = 3;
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
