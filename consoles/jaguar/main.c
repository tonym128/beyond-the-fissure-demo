// Beyond the Fissure for the Atari Jaguar: the game's own bytecode, run by the 68000. The blitter fills the shapes, a line at a
// time, the object processor shows a page where it lies, and the sound processor mixes the four voices (sound.s).
//
// After the Amiga's (../amiga/main.c), with a byte for a pixel. The picture is 320x200.
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
#include "data.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif
#define NULL ((void *)0)
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))
#define COUNT_OF(a) (sizeof(a) / sizeof *(a))

#define W 320
#define H 200
#define ROW W
#define PAGE_BYTES (ROW * H)
#define PAGES 4

static u8 pages[PAGES + 1][PAGE_BYTES] __attribute__((aligned(16)));
static u8 *store[PAGES], *spare, *shown; // the game's four pages, one to put in place of a page that is on the display, and which is
static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static const u8 *code, *shapes, *actors, *bank;
static u16 part_next, stopped;
static u8 *draw;                      // where the shapes go now
static u16 target, front = 2, behind = 1; // pages by number: being drawn, on show, and the next
static const u16 *palettes, *colours;
static u8 pal_next;
static u32 memory[MOST_DATA / 4 + 1];
static volatile u32 clock_now;        // fiftieths of a second

void *memcpy(void *to, const void *from, __SIZE_TYPE__ n) {
    u8 *a = to; const u8 *b = from;
    if (!(((u32)a | (u32)b) & 1)) { for (; n >= 4; n -= 4, a += 4, b += 4) *(u32 *)a = *(const u32 *)b; }
    while (n--) *a++ = *b++;
    return to;
}
void *memset(void *to, int v, __SIZE_TYPE__ n) { u8 *a = to; while (n--) *a++ = v; return to; }

// --- the blitter -----------------------------------------------------------------------------------------------------

enum { A1_BASE = 0xF02200, A1_FLAGS = 0xF02204, A1_CLIP = 0xF02208, A1_PIXEL = 0xF0220C, A1_STEP = 0xF02210, A1_FSTEP = 0xF02214, A1_FPIXEL = 0xF02218,
       A2_BASE = 0xF02224, A2_FLAGS = 0xF02228, A2_PIXEL = 0xF02230, A2_STEP = 0xF02234, B_CMD = 0xF02238, B_COUNT = 0xF0223C, B_SRCD = 0xF02240, B_PATD = 0xF02268 };
#define LAYOUT (0x18 | 0x4200)        // a byte for a pixel, 320 wide, 8 at a time
#define STEP (1UL << 16 | ((-W) & 0xFFFF))
// The graphics processor draws from a ring of pieces of shapes (lines.s).
#define RING 0xF03800
#define RING_END 0xF03F80
#define HEAD 0xF037F0
#define TAIL 0xF037F4
static u32 head = RING;
static void settle(void) { while (R32(TAIL) != head) {} while (!(R32(B_CMD) & 1)) {} }

static void copy_lines(const u8 *from, u8 *to, u16 n) {
    settle();
    R32(A1_BASE) = (u32)to; R32(A1_FLAGS) = LAYOUT; R32(A1_PIXEL) = 0; R32(A1_STEP) = STEP;
    R32(A2_BASE) = (u32)from; R32(A2_FLAGS) = LAYOUT; R32(A2_PIXEL) = 0; R32(A2_STEP) = STEP;
    R32(B_COUNT) = (u32)n << 16 | W;
    R32(B_CMD) = 0x01800000 | 0x601;  // what is read, as it is; both move on a line
    settle();
}
static void copy_page(const u8 *from, u8 *to) { copy_lines(from, to, H); }

static void fill_page(u8 *to, u16 colour) {
    const u32 c = colour * 0x01010101UL;
    settle();
    R32(A1_BASE) = (u32)to; R32(A1_FLAGS) = LAYOUT; R32(A1_PIXEL) = 0; R32(A1_STEP) = STEP;
    R32(B_PATD) = c; R32(B_PATD + 4) = c;
    R32(B_COUNT) = (u32)H << 16 | W;
    R32(B_CMD) = 0x00010200;
    settle();
}

static u32 how, with;                 // the blitter's order for the colour in use, and the colour
static void draw_to(u8 *page) {
    settle();
    R32(A1_BASE) = (u32)page; R32(A1_FLAGS) = LAYOUT;
    R32(A2_BASE) = (u32)store[0]; R32(A2_FLAGS) = LAYOUT;
}
// Colour 16 lightens what is there, 17 and more shows the background through.
static void colour_is(u16 colour) {
    if (colour < 16) { with = colour * 0x01010101UL; how = 0x00010000; }
    else if (colour == 16) { with = 0x08080808; how = 0x01C00000 | 8; }
    else how = 0x01800000 | 1;
}
static void lines(s16 y, u16 n, s32 a, s32 b, s32 da, s32 db) { // y to y + n - 1 are on the picture
    volatile u32 *to = (volatile u32 *)head;
    const u32 then = head + 32 == RING_END ? RING : head + 32;
    while (R32(TAIL) == then) {}
    to[0] = (u32)y << 16 | n; to[1] = a; to[2] = b; to[3] = da; to[4] = db; to[5] = how; to[6] = with;
    head = then; R32(HEAD) = then;
}

// --- drawing ---------------------------------------------------------------------------------------------------------

static inline __attribute__((always_inline)) s32 times(s16 a, u16 b) { // 16.16 out of a whole number and a fraction
    u32 r = a < 0 ? -a : a; __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b) : "cc"); return a < 0 ? -(s32)r : (s32)r;
}
static inline s16 zoomed(u8 v, u16 zoom) { if (zoom == 64) return v; u32 r = v; __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(zoom) : "cc"); return r >> 6; }
static u16 inverse[1100];

static void line(s16 x1, s16 x2, s16 y, u16 colour) {
    if (x2 < 0 || x1 >= W || (u16)y >= H) return;
    if (x1 < 0) x1 = 0;
    if (x2 >= W) x2 = W - 1;
    if (x1 <= x2) lines(y, 1, (s32)x1 << 16, (s32)x2 << 16, 0, 0);
}

static void polygon(const u8 *d, u16 colour, u16 zoom, s16 px, s16 py) {
    static s16 xs[52], ys[52];
    const s16 bw = zoomed(d[0], zoom), bh = zoomed(d[1], zoom);
    const u16 n = d[2];
    d += 3;
    colour_is(colour & 0x1F);
    if (bw == 0 && bh == 1 && n == 4) { line(px, px, py, colour); return; }
    const s16 ox = px - (bw >> 1), oy = py - (bh >> 1);
    if (ox > W - 1 || ox + bw < 0 || oy > H - 1 || oy + bh < 0 || n < 4 || n > 50) return;
    for (u16 i = 0; i < n; ++i, d += 2) { xs[i] = ox + zoomed(d[0], zoom); ys[i] = oy + zoomed(d[1], zoom); }
    const u16 half = n >> 1;
    s16 at = ys[0];
    if (ys[half - 1] == at) {
        s16 lo = xs[0], hi = xs[0];
        for (u16 k = 1; k < n; ++k) { if (xs[k] < lo) lo = xs[k]; if (xs[k] > hi) hi = xs[k]; }
        line(lo, hi, at, colour);
        return;
    }
    const s16 *l = xs + n - 1, *r = xs, *y = ys;
    for (u16 left = half - 1; left; --left, ++y, ++r, --l) {
        s16 h = y[1] - y[0];
        if (h <= 0) continue;
        s32 a = ((s32)l[0] << 16) | 0x7FFF, b = ((s32)r[0] << 16) | 0x8000, da = 0, db = 0;
        if (h > 1) { da = times(l[-1] - l[0], inverse[h]); db = times(r[1] - r[0], inverse[h]); }
        at += h;
        if (at <= 0) continue;
        if (at > H) { h -= at - H; at = H; }
        if (h <= 0) return;
        if (at < h) { const s16 above = h - at; a += da * above; b += db * above; h = at; }
        lines(at - h, h, a, b, da, db);
    }
}

static void shape(const u8 *d, u16 colour, u16 zoom, s16 x, s16 y) {
    const u8 kind = *d++;
    if (kind >= 0xC0) { polygon(d, colour & 0x80 ? kind & 0x3F : colour, zoom, x, y); return; }
    if ((kind & 0x3F) != 2) return;
    x -= zoomed(d[0], zoom); y -= zoomed(d[1], zoom);
    s16 left = d[2];
    d += 3;
    for (; left >= 0; --left) {
        const u16 at = d[0] << 8 | d[1];
        const s16 cx = x + zoomed(d[2], zoom), cy = y + zoomed(d[3], zoom);
        d += 4;
        u16 c = 0xFF;
        if (at & 0x8000) { c = d[0] & 0x7F; d += 2; }
        shape(bank + (u16)(at << 1), c, zoom, cx, cy);
    }
}

// --- drawing later, or not at all ------------------------------------------------------------------------------------
// As on the Mega Drive and the Amiga: what is to be done to a page is written down, and done when the page is shown, or copied after
// changes. A page that is wiped first was never needed, so a late game leaves out pictures and with them most of the work.

typedef struct { const u8 *bank; u16 at, zoom; s16 x, y; } Todo;
#define TODOS 160
static struct { Todo todo[TODOS]; u16 count; u8 base, from; u16 fill; } later[PAGES]; // base: 0 nothing, 1 fill, 2 copy page `from`

static void finish(u16 n) {
    if (!later[n].base && !later[n].count) return;
    if (n && later[n].count && (later[0].base || later[0].count)) finish(0); // the shapes may show page 0 through themselves
    if (store[n] == shown) { // it is on the display: work on another, and leave that as it is
        u8 *const old = store[n];
        store[n] = spare; spare = old;
        if (!later[n].base) copy_page(old, store[n]);
    }
    if (later[n].base == 1) fill_page(store[n], later[n].fill);
    else if (later[n].base == 2) copy_page(store[later[n].from], store[n]);
    later[n].base = 0;
    draw = store[n]; draw_to(draw);
    const Todo *t = later[n].todo;
    for (u16 i = later[n].count; i; --i, ++t) { bank = t->bank; shape(bank + t->at, 0xFF, t->zoom, t->x, t->y); }
    later[n].count = 0;
    settle();
}

static void changing(u16 n) { // whoever still has to read page n as it is does so now
    for (u16 i = 0; i < PAGES; ++i) if (i != n && ((later[i].base == 2 && later[i].from == n) || (n == 0 && later[i].count))) finish(i);
}
static void wipe(u16 n, u16 c) { changing(n); later[n].count = 0; later[n].base = 1; later[n].fill = c; }
static void duplicate(u16 a, u16 b) {
    if (a == b) return;
    changing(b); finish(a);
    later[b].count = 0; later[b].base = 2; later[b].from = a;
}
static void add(const u8 *from, u16 at, u16 zoom, s16 x, s16 y) {
    const u16 n = target;
    changing(n);
    if (later[n].count == TODOS) finish(n);
    Todo *t = &later[n].todo[later[n].count++];
    t->bank = from; t->at = at; t->zoom = zoom; t->x = x; t->y = y;
}

// --- the screen ------------------------------------------------------------------------------------------------------

static u32 list[16] __attribute__((aligned(32))); // for the object processor, which uses it up: written anew for every frame
static u16 pal, top, tick_part;
static u8 *volatile next;
static const u16 *volatile next_colours;
static u8 *on_show;

static void objects(void) {
    const u32 stop = (u32)(list + 8) >> 3, data = (u32)on_show >> 3;
    list[0] = stop >> 8; list[1] = stop << 24 | 2UL << 14 | (u32)(top + 2 * H) << 3 | 3; // below the picture: nothing
    list[2] = stop >> 8; list[3] = stop << 24 | 1UL << 14 | (u32)top << 3 | 3;           // above it: nothing
    list[4] = data << 11 | stop >> 8; list[5] = stop << 24 | (u32)H << 14 | (u32)top << 3;
    list[6] = 40 >> 4; list[7] = (40UL & 15) << 28 | 40UL << 18 | 1UL << 15 | 3UL << 12 | 16;
    list[8] = 0; list[9] = 4;
}

void frame(void) {
    if (!pal && ++tick_part == 6) tick_part = 0; else ++clock_now; // 60 a second there
    if (next) {
        on_show = next;
        if (next_colours) for (u16 i = 0; i < 16; ++i) { // 4 bits each of red, green and blue, to 5, 6 and 5: red, blue, green
            const u16 c = next_colours[i], r = c >> 8 & 15, g = c >> 4 & 15, b = c & 15;
            R16(0xF00400 + i * 2) = (r << 1 | r >> 3) << 11 | (b << 1 | b >> 3) << 6 | (g << 2 | g >> 2);
        }
        next = NULL;
    }
    objects();
}

static void screen_init(void) {
    pal = !(R16(0xF14002) & 0x10);
    const u16 width = pal ? 1381 : 1409, middle = pal ? 843 : 823, height = pal ? 287 : 241, vmiddle = pal ? 322 : 266;
    const u16 begin = vmiddle - height, left = middle - width / 2 + 4;
    R16(0xF0003C) = (width / 2 - 1) | 0x400; R16(0xF00038) = left; R16(0xF0003A) = left;
    R16(0xF00046) = begin; R16(0xF00048) = 0xFFFF;
    R32(0xF0002A) = 0; R16(0xF00058) = 0;
    top = (begin + (height - H)) & ~1;
    on_show = shown;
    objects();
    const u32 l = (u32)list; R32(0xF00020) = l << 16 | l >> 16;
    R16(0xF0004E) = (vmiddle + height) | 1; R16(0xF000E0) = 1;
    R16(0xF00028) = 0x6C7;
    __asm__ volatile("move.w #0x2000,%sr");
}

static u32 due;
#define MOST 5                        // no more pictures than this are left out in a row
static u16 left_out;

static u16 page(u8 n) { return n == 0xFF ? behind : n == 0xFE ? front : n & 3; }

static void show(u8 which) {
    if (which == 0xFF) { const u16 t = front; front = behind; behind = t; } else if (which != 0xFE) front = which & 3;
    var[0xF7] = 0;
    if (pal_next != 0xFF) { colours = palettes + (pal_next & 31) * 16; pal_next = 0xFF; }
    due += (u16)var[0xFF];
    if ((s32)(clock_now - due) > 0 && left_out < MOST) { ++left_out; return; }
    left_out = 0;
    finish(front);
    if ((s32)(clock_now - due) > 15) due = clock_now;
    while ((s32)(clock_now - due) < 0) {}
    next_colours = colours; next = store[front];
    while (next) {}
    shown = store[front];
}

// --- sound -----------------------------------------------------------------------------------------------------------

extern const u32 sound_code[], sound_end[], lines_code[], lines_end[];
#define DSP 0xF1B000
#define VOICE(n) ((volatile u32 *)(DSP + 0x200) + (n) * 8)

static void sound_init(void) {
    R32(0xF1A114) = 0;                // stop
    volatile u32 *to = (volatile u32 *)DSP;
    for (const u32 *p = sound_code; p < sound_end; ++p) *to++ = *p;
    R32(0xF1A150) = 19; R32(0xF1A154) = 0x15; // the rate, and how samples go out
    R16(0xF14000) = 0x100;            // the sound is on
    R32(0xF1A110) = DSP; R32(0xF1A114) = 1;
}
static void lines_init(void) {
    R32(0xF02114) = 0;
    volatile u32 *to = (volatile u32 *)0xF03000;
    for (const u32 *p = lines_code; p < lines_end; ++p) *to++ = *p;
    R32(0xF02110) = 0xF03000; R32(0xF02114) = 1;
}
static void quiet(void) { for (u16 i = 0; i < 4; ++i) VOICE(i)[4] = 0; }

static void play(u16 res, u8 note, u8 volume, u8 channel) {
    volatile u32 *v = VOICE(channel & 3);
    v[4] = 0;
    if (!volume) return;
    for (u16 i = 0; i < COUNT_OF(kSounds); ++i) if (kSounds[i].res == res && kSounds[i].note == note) {
        for (volatile u16 k = 0; k < 40; ++k) {} // the sample being mixed now may still be written back
        v[0] = (u32)kSounds[i].data; v[1] = (u32)kSounds[i].data + kSounds[i].size; v[2] = kSounds[i].again; v[3] = 0;
        v[5] = volume > 63 ? 64 : volume; v[4] = kSounds[i].step;
        return;
    }
}

// --- the machine -----------------------------------------------------------------------------------------------------

static void start_part(u16 n) {
    quiet();
    const u16 i = n == 16009 ? 8 : n - 16000;
    for (u16 k = 0; k < PAGES; ++k) finish(k); // what is still to be drawn is made of the old part's shapes
    static u16 old[16];                        // and the colours on the display are the old part's
    if (colours) { memcpy(old, colours, 32); colours = old; }
    u8 *to = (u8 *)memory; const u8 *at[4];
    for (u16 k = 0; k < 4; ++k) { at[k] = to; memcpy(to, kParts[i][k].at, kParts[i][k].size); to += kParts[i][k].size; }
    palettes = (const u16 *)at[0]; code = at[1]; shapes = at[2]; actors = at[3];
    var[0xE4] = 20;
    memset(task, 0xFF, sizeof task); memset(task_next, 0xFF, sizeof task_next);
    memset(off, 0, 64); memset(off_next, 0, 64);
    task[0] = 0;
    due = clock_now;
}

static void scroll(u16 from, u16 to, s16 v) {
    changing(to); finish(from); finish(to);
    if (store[to] == shown) { u8 *t = store[to]; store[to] = spare; spare = t; copy_page(t, store[to]); }
    const u16 n = H - (v < 0 ? -v : v);
    copy_lines(store[from] + (v < 0 ? -v * ROW : 0), store[to] + (v > 0 ? v * ROW : 0), n);
}

static const u8 *run(const u8 *pc) {
    u16 sp = 0;
    #define B (*pc++)
    #define WORD (pc += 2, (u16)(pc[-2] << 8 | pc[-1]))
    for (;;) {
        const u8 op = B;
        if (op & 0x80) {
            const u16 at = ((op << 8 | *pc) << 1) & 0xFFFF; ++pc;
            s16 x = B, y = B;
            if (y > 199) { x += y - 199; y = 199; }
            add(shapes, at, 64, x, y);
            continue;
        }
        if (op & 0x40) {
            const u16 at = WORD << 1;
            s16 x = B, y;
            if (!(op & 0x20)) { if (!(op & 0x10)) { x = x << 8 | *pc; ++pc; } else x = var[x]; } else if (op & 0x10) x += 256;
            y = B;
            if (!(op & 8)) { if (!(op & 4)) { y = y << 8 | *pc; ++pc; } else y = var[y]; }
            u16 zoom = 64; const u8 *from = shapes;
            if ((op & 3) == 1) zoom = var[B]; else if ((op & 3) == 2) zoom = B; else if ((op & 3) == 3) from = actors;
            add(from, at, zoom, x, y);
            continue;
        }
        switch (op) {
        case 0x00: { s16 *v = &var[B]; *v = WORD; break; }
        case 0x01: { s16 *v = &var[B]; *v = var[B]; break; }
        case 0x02: { s16 *v = &var[B]; *v += var[B]; break; }
        case 0x03: { s16 *v = &var[B]; *v += WORD; break; }
        case 0x04: { const u16 to = WORD; calls[sp++ & 63] = pc - code; pc = code + to; break; }
        case 0x05: pc = code + calls[--sp & 63]; break;
        case 0x06: return pc;
        case 0x07: { const u16 to = WORD; pc = code + to; break; }
        case 0x08: { const u8 t = B; task_next[t & 63] = WORD; break; }
        case 0x09: { s16 *v = &var[B]; const u16 to = WORD; if (--*v) pc = code + to; break; }
        case 0x0A: {
            const u8 how = B; const s16 b = var[B]; s16 a = B; u16 yes = 0;
            if (how & 0x80) a = var[a]; else if (how & 0x40) { a = a << 8 | *pc; ++pc; }
            const u16 to = WORD;
            switch (how & 7) {
            case 0: yes = b == a; break;
            case 1: yes = b != a; break;
            case 2: yes = b > a; break;
            case 3: yes = b >= a; break;
            case 4: yes = b < a; break;
            case 5: yes = b <= a; break;
            }
            if (yes) pc = code + to;
            break;
        }
        case 0x0B: pal_next = B; ++pc; break;
        case 0x0C: {
            u16 a = B, b = B & 63; const u8 what = B;
            for (; a <= b; ++a) if (what == 2) task_next[a] = 0xFFFE; else if (what < 2) off_next[a] = what;
            break;
        }
        case 0x0D: target = page(B); break;
        case 0x0E: { const u16 p = page(B); wipe(p, B & 15); break; }
        case 0x0F: {
            u8 from = B; const u16 to = page(B);
            if (from >= 0xFE || !((from &= 0xBF) & 0x80)) { duplicate(page(from), to); break; }
            const u16 src = page(from & 3); const s16 v = var[0xF9];
            if (src == to || v < -199 || v > 199) break;
            if (!v) duplicate(src, to); else scroll(src, to, v);
            break;
        }
        case 0x10: show(B); break;
        case 0x11: return NULL;
        case 0x12: pc += 5; break;
        case 0x13: { s16 *v = &var[B]; *v -= var[B]; break; }
        case 0x14: { s16 *v = &var[B]; *v &= WORD; break; }
        case 0x15: { s16 *v = &var[B]; *v |= WORD; break; }
        case 0x16: { s16 *v = &var[B]; *v = (u16)*v << (WORD & 15); break; }
        case 0x17: { s16 *v = &var[B]; *v = (u16)*v >> (WORD & 15); break; }
        case 0x18: { const u16 r = WORD; const u8 n = B, v = B, c = B; play(r, n, v, c); break; }
        case 0x19: { const u16 r = WORD; if (!r) quiet(); else if (r >= 16000) part_next = r; break; }
        case 0x1A: pc += 5; break;
        default: stopped = 1; return NULL;
        }
    }
}

// --- the controller: A or B acts, up or C jumps, Pause pauses, Option starts the part again ----------------------------

static u16 buttons(void) { // right, left, down, up, action, pause, restart
    u16 k = 0;
    R16(0xF14000) = 0x81FE; u32 v = ~R32(0xF14000);
    if (v & 1UL << 24) k |= 8;
    if (v & 1UL << 25) k |= 4;
    if (v & 1UL << 26) k |= 2;
    if (v & 1UL << 27) k |= 1;
    if (v & 1) k |= 32;
    if (v & 2) k |= 16;
    R16(0xF14000) = 0x81FD; v = ~R32(0xF14000); if (v & 2) k |= 16;
    R16(0xF14000) = 0x81FB; v = ~R32(0xF14000); if (v & 2) k |= 8;
    R16(0xF14000) = 0x81F7; v = ~R32(0xF14000); if (v & 2) k |= 64;
    return k;
}

static u16 part_now;
static u16 keys(void) {
#if defined(BTF_REPLAY)
    static u32 at; static u16 used;
    while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
    return at < kReplayRuns ? (++used, kReplay[at].keys) : 0;
#else
    static u16 before;
    u16 k = buttons();
    if (k & ~before & 32) {
        for (volatile u32 i = 0; i < 20000; ++i) {}
        while (buttons() & 32) {}
        while (!(buttons() & 32)) {}
        due = clock_now; k = 32;
    }
    if (k & ~before & 64) part_next = part_now;
    before = k;
    return k & 31;
#endif
}

int main(void) {
    for (u16 i = 0; i < PAGES; ++i) store[i] = pages[i];
    spare = pages[PAGES]; shown = store[2];
    inverse[1] = 65535; for (u16 i = 2; i < 1100; ++i) inverse[i] = 65536UL / i;
    lines_init();
    screen_init();
    sound_init();
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    pal_next = 0xFF; part_next = 16001;
    for (;;) {
        if (part_next) { part_now = part_next; start_part(part_next); part_next = 0; }
        for (u16 i = 0; i < 64; ++i) {
            off[i] = off_next[i];
            const u16 n = task_next[i];
            if (n != 0xFFFF) { task[i] = n == 0xFFFE ? 0xFFFF : n; task_next[i] = 0xFFFF; }
        }
        const u16 k = keys();
        var[0xFB] = var[0xE5] = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0;
        var[0xFD] = k & 15; var[0xFA] = k >> 4 & 1; var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (u16 i = 0; i < 64 && !stopped; ++i) if (!off[i] && task[i] != 0xFFFF) {
            const u8 *pc = run(code + task[i]);
            task[i] = pc ? pc - code : 0xFFFF;
        }
        while (stopped) {}
    }
}
