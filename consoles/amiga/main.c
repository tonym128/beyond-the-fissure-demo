// Beyond the Fissure for the Amiga (AGA and OCS): the game's own bytecode, run and drawn by the 68000 family.
//
// The machine the engine was first made for: the picture is 320x200 in 16 of its 4096 colours, a page is shown by pointing
// the display at it, and the four voices are the sound chip's own. The system stays alive underneath, for reading files.
#include <exec/exec.h>
#include <exec/interrupts.h>
#include <devices/keyboard.h>
#include <dos/dos.h>
#include <graphics/gfxbase.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#if !defined(FLOPPY)
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#endif
#include <string.h>
#include <stdint.h>
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32; typedef int8_t s8;
#if defined(FLOPPY)
#include "disks.h"
#else
#include "sizes.h"
#endif

#define hw (*(volatile struct Custom *)0xDFF000)
#define ciaa (*(volatile struct CIA *)0xBFE001)
#define ciab (*(volatile struct CIA *)0xBFD000)
#define W 320
#define H 200
#define PLANE 40                      // bytes from one plane's line to the next plane's: the planes lie line by line
#define ROW (PLANE * 4)
#define PAGE_BYTES (ROW * H)
#define TOP 72                        // the picture's first line on the display
#define PAGES 4

struct GfxBase *GfxBase;
static u8 *store[PAGES], *spare, *shown; // the game's four pages, one to put in place of a page that is on the display, and which is
static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static const u8 *code, *shapes, *actors, *bank;
static u16 part_next, stopped, quit;
static u8 *draw;                      // where the shapes go now
static u16 target, front = 2, behind = 1; // pages by number: being drawn, on show, and the next
static const u16 *palettes, *colours;
static u8 pal_next;
static u8 *memory, *sounds;
static volatile u32 clock_now;        // fiftieths of a second
#if defined(BTF_PROFILE)
static u32 prof[8]; // pictures shown, left out; frames spent drawing, waiting, loading
static void report(u16 part);       // shows them as blocks, 20 bits a row, for two seconds
static u32 lines_now(void) {          // the frame count and the beam's line, read until they belong together
    u32 c, v; do { c = clock_now; v = *(volatile u32 *)0xDFF004 >> 8 & 0x1FF; } while (c != clock_now);
    return c * 313 + v;
}
#define SPENT(n, what) do { const u32 t0 = lines_now(); what; prof[n] += lines_now() - t0; } while (0)
#else
#define SPENT(n, what) do { what; } while (0)
#endif

// --- drawing ---------------------------------------------------------------------------------------------------------

#if !defined(__mc68020__)
#define SLOW 1
static void copy_lines(const u8 *from, u8 *to, u16 n) { // by the blitter, which is faster than a 68000: 4 times 20 words a line
    while (hw.dmaconr & DMAF_BLTDONE) {}
    hw.dmacon = DMAF_SETCLR | DMAF_BLITTER | DMAF_BLITHOG;
    hw.bltcon0 = 0x09F0; hw.bltcon1 = 0; hw.bltafwm = 0xFFFF; hw.bltalwm = 0xFFFF; hw.bltamod = 0; hw.bltdmod = 0;
    hw.bltapt = (APTR)from; hw.bltdpt = to;
    hw.bltsize = (n * 4) << 6 | ROW / 8;
    while (hw.dmaconr & DMAF_BLTDONE) {}
    while (hw.dmaconr & DMAF_BLTDONE) {} // the first read may be too early on the first chips
    hw.dmacon = DMAF_BLITHOG;
}
static void copy_page(const u8 *from, u8 *to) { copy_lines(from, to, H); }
#else
#define SLOW 0
static void copy_page(const u8 *from, u8 *to) {
    u16 n = PAGE_BYTES / 40 - 1;
    __asm__ volatile("1: movem.l (%0)+,%%d1-%%d7/%%a2-%%a4\n movem.l %%d1-%%d7/%%a2-%%a4,(%1)\n lea 40(%1),%1\n dbra %2,1b"
                 : "+a"(from), "+a"(to), "+d"(n) : : "d1", "d2", "d3", "d4", "d5", "d6", "d7", "a2", "a3", "a4", "memory", "cc");
}
#endif

static void fill_page(u8 *to, u16 colour) {
    u32 *p = (u32 *)to;
    for (u16 y = H; y; --y) for (u16 b = 0; b < 4; ++b) {
        const u32 v = colour >> b & 1 ? 0xFFFFFFFF : 0;
        p[0] = v; p[1] = v; p[2] = v; p[3] = v; p[4] = v; p[5] = v; p[6] = v; p[7] = v; p[8] = v; p[9] = v; p += 10;
    }
}

static inline __attribute__((always_inline)) void plane_on(u32 *p, u32 a, u32 b, u16 n) {
    if (!n) { *p |= a & b; return; }
    *p++ |= a;
    while (--n) *p++ = 0xFFFFFFFF;
    *p |= b;
}
static inline __attribute__((always_inline)) void plane_off(u32 *p, u32 a, u32 b, u16 n) {
    if (!n) { *p &= ~(a & b); return; }
    *p++ &= ~a;
    while (--n) *p++ = 0;
    *p &= ~b;
}

#if SLOW
#if defined(BTF_VERIFY)
static u8 whole[PAGE_BYTES] __attribute__((aligned(4))); // out of the blitter's reach
#endif
// Lines of the background, from the row on that starts `at` bytes into the page: by the blitter, B where A is, C elsewhere.
static void through(u32 at, u16 x1, u16 x2, u16 lines) {
    const u16 words = (x2 >> 4) - (x1 >> 4) + 1; u8 *const to = draw + at + (x1 >> 4) * 2;
    while (hw.dmaconr & DMAF_BLTDONE) {}
    hw.dmacon = DMAF_SETCLR | DMAF_BLITTER | DMAF_BLITHOG;
    hw.bltcon0 = 0x07CA; hw.bltcon1 = 0; hw.bltadat = 0xFFFF; hw.bltafwm = 0xFFFF >> (x1 & 15); hw.bltalwm = 0xFFFF << (15 - (x2 & 15));
    hw.bltbmod = hw.bltcmod = hw.bltdmod = PLANE - words * 2;
    hw.bltbpt = to + (store[0] - draw); hw.bltcpt = to; hw.bltdpt = to;
    hw.bltsize = (lines * 4) << 6 | words;
    while (hw.dmaconr & DMAF_BLTDONE) {}
    while (hw.dmaconr & DMAF_BLTDONE) {}
    hw.dmacon = DMAF_BLITHOG;
}
#if defined(BTF_VERIFY)
#define THROUGH (draw != whole)
#else
#define THROUGH 1
#endif
#else
#define THROUGH 0
#define through(at, x1, x2, lines) ((void)0)
#endif

// Colour 16 lightens what is there, 17 and more shows the background through. x1 and x2 are on the picture.
static void span(u8 *row, u16 x1, u16 x2, u16 colour) {
    u32 *p = (u32 *)(row + ((x1 >> 5) << 2));
    const u32 a = 0xFFFFFFFFUL >> (x1 & 31), b = 0xFFFFFFFFUL << (31 - (x2 & 31));
    const u16 n = (x2 >> 5) - (x1 >> 5);
    if (colour < 16) {
        if (colour & 1) plane_on(p, a, b, n); else plane_off(p, a, b, n);
        if (colour & 2) plane_on(p + 10, a, b, n); else plane_off(p + 10, a, b, n);
        if (colour & 4) plane_on(p + 20, a, b, n); else plane_off(p + 20, a, b, n);
        if (colour & 8) plane_on(p + 30, a, b, n); else plane_off(p + 30, a, b, n);
    } else if (colour == 16) plane_on(p + 30, a, b, n);
    else if (THROUGH) through(row - draw, x1, x2, 1);
    else {
        const s32 under = store[0] - draw;
        for (u16 k = 0; k < 4; ++k, p += 10) for (u16 i = 0; i <= n; ++i) {
            u32 m = i ? 0xFFFFFFFF : a;
            if (i == n) m &= b;
            p[i] = (p[i] & ~m) | (*(u32 *)((u8 *)(p + i) + under) & m);
        }
    }
}

static inline __attribute__((always_inline)) s32 times(s16 a, u16 b) { // 16.16 out of a whole number and a fraction
    u32 r = a < 0 ? -a : a; __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b) : "cc"); return a < 0 ? -(s32)r : (s32)r;
}
static inline s16 zoomed(u8 v, u16 zoom) { if (zoom == 64) return v; u32 r = v; __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(zoom) : "cc"); return r >> 6; }
static u16 inverse[1100];

// What may be drawn on: the whole picture, or on a slow machine a part of it (finish()). For the assembler too.
#if SLOW
s16 box_l = 0, box_r = W - 1, box_t = 0, box_b = H - 1, box_over = W;
#define BOX_L "_box_l"
#define BOX_R "_box_r"
#define BOX_T "_box_t"
#define BOX_B "_box_b"
#define BOX_OVER "_box_over"
#else
enum { box_l = 0, box_r = W - 1, box_t = 0, box_b = H - 1 };
#define BOX_L "#0"
#define BOX_R "#319"
#define BOX_T "#0"
#define BOX_B "#199"
#define BOX_OVER "#320"
#endif

static void line(s16 x1, s16 x2, s16 y, u16 colour) {
    if (x2 < box_l || x1 > box_r || y < box_t || y > box_b) return;
    if (x1 < box_l) x1 = box_l;
    if (x2 > box_r) x2 = box_r;
    if (x1 <= x2) span(draw + (u16)y * ROW, x1, x2, colour);
}

// The lines between two edges: a loop for each colour, small enough for the 68020's cache of 256 bytes. The second 17
// also cut off what is outside the picture. Colour 16 sets the highest plane and leaves the others.
typedef struct { u8 *row; s32 a, b, da, db; u32 h; } Lines;
#if defined(__mc68020__)
#define A1_AT_X "   lea (a0,d0.w*4),a1\n   sub.w d0,d1\n"
#define MASKS "   moveq #31,d2\n   and.w d0,d2\n   moveq #-1,d3\n   lsr.l d2,d3\n" \
    "   moveq #31,d2\n   and.w d1,d2\n   eor.w #31,d2\n   moveq #-1,d6\n   lsl.l d2,d6\n"
#else // no scaled index, and shifts take time for every bit
__attribute__((used)) u32 left_of[64];      // and the right edges behind them
#define MASKS "   moveq #31,d2\n   and.w d0,d2\n   add.w d2,d2\n   add.w d2,d2\n   lea _left_of+64,a1\n   move.l -64(a1,d2.w),d3\n" \
    "   moveq #31,d2\n   and.w d1,d2\n   add.w d2,d2\n   add.w d2,d2\n   move.l 64(a1,d2.w),d6\n"
#define A1_AT_X "   sub.w d0,d1\n   add.w d0,d0\n   add.w d0,d0\n   lea (a0,d0.w),a1\n   tst.w d1\n"
#endif
__asm__(
"   .text\n"
"   .macro EACH_ON c, m, x\n"
"   .if \\c&1\n or.l \\m,(\\x)\n .endif\n   .if \\c&2\n or.l \\m,40(\\x)\n .endif\n"
"   .if \\c&4\n or.l \\m,80(\\x)\n .endif\n   .if \\c&24\n or.l \\m,120(\\x)\n .endif\n   .endm\n"
"   .macro EACH_OFF c, m, x\n   .if \\c<16\n"
"   .if (\\c&1)==0\n and.l \\m,(\\x)\n .endif\n   .if (\\c&2)==0\n and.l \\m,40(\\x)\n .endif\n"
"   .if (\\c&4)==0\n and.l \\m,80(\\x)\n .endif\n   .if (\\c&8)==0\n and.l \\m,120(\\x)\n .endif\n   .endif\n   .endm\n"
"   .macro WHOLE c, bit, o\n   .if \\c&\\bit\n move.l a3,\\o(a1)\n .else\n .if \\c<16\n move.l a5,\\o(a1)\n .endif\n .endif\n   .endm\n"
"   .macro PUT c\n"
"   cmp.w d0,d1\n   blt 5f\n"
MASKS
"   lsr.w #5,d0\n   lsr.w #5,d1\n" A1_AT_X "   bne 2f\n"
"   and.l d6,d3\n   EACH_ON \\c,d3,a1\n   not.l d3\n   EACH_OFF \\c,d3,a1\n   bra 5f\n"
"2: EACH_ON \\c,d3,a1\n   not.l d3\n   EACH_OFF \\c,d3,a1\n   addq.l #4,a1\n   subq.w #2,d1\n   bmi 4f\n"
"3: WHOLE \\c,1,0\n   WHOLE \\c,2,40\n   WHOLE \\c,4,80\n   WHOLE \\c,24,120\n   addq.l #4,a1\n   dbra d1,3b\n"
"4: EACH_ON \\c,d6,a1\n   not.l d6\n   EACH_OFF \\c,d6,a1\n"
"   .endm\n"
"   .macro LINES c, cut\n   .balign 4\n"
"_lines_\\c\\()_\\cut:\n"
"   movem.l d2-d7/a2-a5,-(sp)\n   move.l 44(sp),a1\n   move.l (a1)+,a0\n   movem.l (a1),d4-d5/a2/a4\n   move.l 16(a1),d7\n"
"   move.w #-1,a3\n   sub.l a5,a5\n   subq.w #1,d7\n"
"1: move.l d4,d0\n   swap d0\n   move.l d5,d1\n   swap d1\n"
"   .if \\cut\n   cmp.w " BOX_OVER ",d0\n   bge 5f\n   cmp.w " BOX_L ",d0\n   bge.s 6f\n   move.w " BOX_L ",d0\n"
"6: cmp.w " BOX_OVER ",d1\n   blt.s 7f\n   move.w " BOX_R ",d1\n7:\n   .endif\n"
"   PUT \\c\n"
"5: lea 160(a0),a0\n   add.l a2,d4\n   add.l a4,d5\n   dbra d7,1b\n"
"   movem.l (sp)+,d2-d7/a2-a5\n   rts\n   .endm\n"
"   .irp c,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16\n   LINES \\c,0\n   LINES \\c,1\n   .endr\n"
// The same out of a list made ahead of time (ready.py): pieces of one colour, each a first line, how many less 1, where 0 is, and
// for every line the left and right end. A piece of -1 lines ends the colour. READY list, draw, x, y; gives the end of the list.
"   .macro READY c, cut\n   .balign 4\n"
"_ready_\\c\\()_\\cut:\n"
"   movem.l d2-d7/a2-a6,-(sp)\n   movem.l 48(sp),a2/a4\n   move.l 56(sp),a6\n"
"   move.w #-1,a3\n   sub.l a5,a5\n"
"8: move.w (a2)+,d7\n   bmi 9f\n   move.w (a2)+,d5\n   move.w (a2)+,d4\n   add.w a6,d4\n   add.w 62(sp),d5\n"
"   .if \\cut\n   move.w d7,d0\n   addq.w #1,d0\n   add.w d0,d0\n   pea (a2,d0.w)\n"
"   move.w " BOX_T ",d0\n   sub.w d5,d0\n   ble 1f\n   sub.w d0,d7\n   bmi 7f\n   add.w d0,a2\n   add.w d0,a2\n   add.w d0,d5\n"
"1: move.w " BOX_B ",d0\n   sub.w d5,d0\n   bmi 7f\n   cmp.w d0,d7\n   ble 1f\n   move.w d0,d7\n1:\n   .endif\n"
"   mulu #160,d5\n   lea (a4,d5.l),a0\n"
"1: moveq #0,d0\n   move.b (a2)+,d0\n   moveq #0,d1\n   move.b (a2)+,d1\n   add.w d4,d0\n   add.w d4,d1\n"
"   .if \\cut\n   cmp.w " BOX_OVER ",d0\n   bge 5f\n   cmp.w " BOX_L ",d1\n   blt 5f\n   cmp.w " BOX_L ",d0\n   bge 6f\n   move.w " BOX_L ",d0\n"
"6: cmp.w " BOX_OVER ",d1\n   blt 6f\n   move.w " BOX_R ",d1\n6:\n   .endif\n"
"   PUT \\c\n"
"5: lea 160(a0),a0\n   dbra d7,1b\n"
"7:\n   .if \\cut\n   move.l (sp)+,a2\n   .endif\n   bra 8b\n"
"9: move.l a2,d0\n   movem.l (sp)+,d2-d7/a2-a6\n   rts\n   .endm\n"
"   .irp c,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16\n   READY \\c,0\n   READY \\c,1\n   .endr\n"
"   .data\n   .balign 4\n_ready_of:\n"
"   .irp c,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16\n   .long _ready_\\c\\()_0,_ready_\\c\\()_1\n   .endr\n"
"   .data\n   .balign 4\n_lines_of:\n"
"   .irp c,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16\n   .long _lines_\\c\\()_0,_lines_\\c\\()_1\n   .endr\n   .text\n");
extern void (*const lines_of[17][2])(const Lines *);
extern const s16 *(*const ready_of[17][2])(const s16 *list, u8 *draw, s32 x, s32 y);

static void polygon(const u8 *d, u16 colour, u16 zoom, s16 px, s16 py) {
    static s16 xs[52], ys[52];
    const s16 bw = zoomed(d[0], zoom), bh = zoomed(d[1], zoom);
    const u16 n = d[2];
    d += 3;
    if (bw == 0 && bh == 1 && n == 4) { line(px, px, py, colour); return; }
    const s16 ox = px - (bw >> 1), oy = py - (bh >> 1);
    if (ox > box_r || ox + bw < 0 || ox + bw + 1 < box_l || oy > box_b || oy + bh < 0 || n < 4 || n > 50) return;
    for (u16 i = 0; i < n; ++i, d += 2) { xs[i] = ox + zoomed(d[0], zoom); ys[i] = oy + zoomed(d[1], zoom); }
    const u16 half = n >> 1;
    s16 at = ys[0];
    if (SLOW && oy + bh < box_t) { // above the box, unless it comes out lower than it says, as edges that go up again are left out
        s16 end = at;
        for (u16 k = 1; k < half; ++k) if (ys[k] > ys[k - 1]) end += ys[k] - ys[k - 1];
        if (end < box_t) return;
    }
    if (ys[half - 1] == at) {
        s16 lo = xs[0], hi = xs[0];
        for (u16 k = 1; k < n; ++k) { if (xs[k] < lo) lo = xs[k]; if (xs[k] > hi) hi = xs[k]; }
        line(lo, hi, at, colour);
        return;
    }
    const s16 *l = xs + n - 1, *r = xs, *y = ys;
    u8 *row = draw + (s32)at * ROW;
    void (*const fill)(const Lines *) = colour > 16 ? NULL : lines_of[colour][ox < box_l || ox + bw >= box_r]; // a point may be one further to the right than they say
    for (u16 left = half - 1; left; --left, ++y, ++r, --l) {
        s16 h = y[1] - y[0];
        if (h <= 0) continue;
        s32 a = ((s32)l[0] << 16) | 0x7FFF, b = ((s32)r[0] << 16) | 0x8000, da = 0, db = 0;
        if (h > 1) { da = times(l[-1] - l[0], inverse[h]); db = times(r[1] - r[0], inverse[h]); }
        if (fill) {
            Lines s = {row, a, b, da, db, h};
            row += (s32)h * ROW; at += h;
            if (at <= box_t) continue;
            if (at - h < box_t) { const s16 above = box_t - (at - h); s.row += (s32)above * ROW; s.a += da * above; s.b += db * above; s.h = at - box_t; }
            if (at > box_b + 1) { if (at - h > box_b) return; s.h -= at - (box_b + 1); }
            fill(&s);
            continue;
        }
        for (; h; --h, ++at, row += ROW, a += da, b += db) {
            if (at < box_t) continue;
            if (at > box_b) return;
            s16 x1 = a >> 16, x2 = b >> 16;
            if (x1 > box_r || x2 < box_l) continue;
            if (x1 < box_l) x1 = box_l;
            if (x2 > box_r) x2 = box_r;
            if (x1 <= x2) span(row, x1, x2, colour);
        }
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

// Shapes made ahead of time: sorted by actors << 24 | shape << 8 | size.
typedef struct { u32 key, at; } Ready;
static const Ready *made; static u16 made_size;

static const s16 *ready_list(u32 key) {
    u16 lo = 0, hi = made_size;
    while (lo < hi) { const u16 mid = (lo + hi) >> 1; if (made[mid].key < key) lo = mid + 1; else hi = mid; }
    if (lo == made_size || made[lo].key != key) return NULL;
    return (const s16 *)((const u8 *)made + made[lo].at);
}
static void ready_draw(const s16 *d, s16 x, s16 y) {
    const s16 l = x + d[0], t = y + d[1], r = x + d[2], b = y + d[3];
    if (l > box_r || r < box_l || t > box_b || b < box_t) return;
    const u16 cut = l < box_l || r > box_r || t < box_t || b > box_b;
    d += 4;
    while (*d >= 0) {
        const u16 c = *d++;
        if (c <= 16) { d = ready_of[c][cut](d, draw, x, y); continue; }
        for (; *d >= 0;) { // the background shows through: seldom
            u16 n = *d++ + 1; s16 at = y + *d++; const s16 from = x + *d++; const u8 *e = (const u8 *)d;
            d += n;
            if (THROUGH) while (n) { // lines of the same length in one go
                u16 same = 1; while (same < n && e[same * 2] == e[0] && e[same * 2 + 1] == e[1]) ++same;
                s16 x1 = from + e[0], x2 = from + e[1], y1 = at, y2 = at + same - 1;
                n -= same; at += same; e += same * 2;
                if (x1 < box_l) x1 = box_l;
                if (x2 > box_r) x2 = box_r;
                if (y1 < box_t) y1 = box_t;
                if (y2 > box_b) y2 = box_b;
                if (x1 <= x2 && y1 <= y2) through((u32)y1 * ROW, x1, x2, y2 - y1 + 1);
            }
            for (; n; --n, ++at, e += 2) line(from + e[0], from + e[1], at, 17);
        }
        ++d;
    }
}

// --- drawing later, or not at all ------------------------------------------------------------------------------------
// As on the Mega Drive: what is to be done to a page is written down, and done when the page is shown, or copied after
// changes. A page that is wiped first was never needed, so a late game leaves out pictures and with them most of the work.

typedef struct { const u8 *bank; u16 at, zoom; s16 x, y; } Todo;
#if SLOW
static u16 sees[PAGES];              // whether what waits for a page may show page 0 through itself
#define SEES(i) sees[i]
#else
#define SEES(i) 1
#endif
#define TODOS 160
static struct { Todo todo[TODOS]; u16 count; u8 base, from; u16 fill, upto; } later[PAGES]; // upto: a copy is of the page with so many of its shapes; base: 0 nothing, 1 fill, 2 copy page `from`

// The list for a shape, if it was made ahead: not when it is shown so large that it would take much room.
static const s16 *list_of(const Todo *t) { return made_size && t->zoom < 256 ? ready_list((u32)(t->bank == actors) << 24 | (u32)t->at << 8 | t->zoom) : NULL; }
static void draw_one(const Todo *t, const s16 *list) {
    if (list) ready_draw(list, t->x, t->y); else { bank = t->bank; shape(bank + t->at, 0xFF, t->zoom, t->x, t->y); }
}

#if SLOW
#include "repaint.h"
#else
#define page_changed(page) ((void)0)
#define all_changed() ((void)0)
#endif

static void flipped(void);
#if SLOW
static void finish(u16 n);
static void do_some(u16 n, u16 count) { // the first of what waits for a page
    flipped();
    if (n && count && SEES(n) && (later[0].base || later[0].count)) finish(0);
    if (store[n] == shown) { // it is on the display: work on another, and leave that as it is
        u8 *const old = store[n];
        store[n] = spare; spare = old;
        if (!later[n].base) { copy_page(old, store[n]); Held *const h = held(store[n]); const u8 *const page = h->page; *h = *held(old); h->page = page; }
    }
    SPENT(4, paint(n, count));
    later[n].base = 0; later[n].count -= count;
    if (!later[n].count) sees[n] = 0;
    for (u16 i = 0; i < later[n].count; ++i) later[n].todo[i] = later[n].todo[i + count];
    for (u16 i = 0; i < PAGES; ++i) if (later[i].base == 2 && later[i].from == n) later[i].upto -= count;
}
static void copies_first(u16 n, u16 count, u16 but) { // those of page n with less shapes than it is to have now
    for (u16 i = 0; i < PAGES; ++i) if (i != but && later[i].base == 2 && later[i].from == n && later[i].upto < count) finish(i);
}
static void bring(u16 n, u16 count, u16 but) { // page n to what it is with so many of its shapes; its copy `but` is for whom
    const u16 stay = later[n].count - count; // so many are to wait on: others may take some of the first on the way
    if (later[n].base == 2) { const u16 from = later[n].from; bring(from, later[n].upto, n); }
    copies_first(n, count, but);
    count = later[n].count > stay ? later[n].count - stay : 0;
    if (later[n].base || count) do_some(n, count);
}
static void finish(u16 n) { if (later[n].base || later[n].count) bring(n, later[n].count, n); }
#else
static void finish(u16 n) {
    if (!later[n].base && !later[n].count) return;
    flipped();
    if (n && later[n].count && (later[0].base || later[0].count)) finish(0); // the shapes may show page 0 through themselves
    if (store[n] == shown) { // it is on the display: work on another, and leave that as it is
        u8 *const old = store[n];
        store[n] = spare; spare = old;
        if (!later[n].base) copy_page(old, store[n]);
    }
    if (later[n].base == 1) fill_page(store[n], later[n].fill);
    else if (later[n].base == 2) SPENT(1, copy_page(store[later[n].from], store[n]));
    later[n].base = 0;
    draw = store[n];
    const Todo *t = later[n].todo;
    SPENT(4, for (u16 i = later[n].count; i; --i, ++t) draw_one(t, list_of(t)));
    later[n].count = 0;
}
#endif

static void changing(u16 n) { // whoever still has to read page n as it is does so now
    for (u16 i = 0; i < PAGES; ++i) if (i != n && ((later[i].base == 2 && later[i].from == n) || (n == 0 && later[i].count && SEES(i)))) finish(i);
}
static void wipe(u16 n, u16 c) {
    changing(n);
#if SLOW
    sees[n] = 0;
#endif
    later[n].count = 0; later[n].base = 1; later[n].fill = c; }
static void duplicate(u16 a, u16 b) {
    if (a == b) return;
    changing(b);
#if SLOW
    sees[b] = 0;
#endif
    if (!SLOW) finish(a); // or else when it is needed
    later[b].count = 0; later[b].base = 2; later[b].from = a; later[b].upto = later[a].count;
}
static void add(const u8 *from, u16 at, u16 zoom, s16 x, s16 y) {
    const u16 n = target;
    if (!SLOW) changing(n);
    else if (!n) for (u16 i = 1; i < PAGES; ++i) if (later[i].count && SEES(i)) finish(i); // copies of this page know how much of it they are of
    if (later[n].count == TODOS) finish(n);
    Todo *t = &later[n].todo[later[n].count++];
    t->bank = from; t->at = at; t->zoom = zoom; t->x = x; t->y = y;
#if SLOW
    if (!sees[n]) sees[n] = see_through(from, at);
#endif
}

// --- the screen ------------------------------------------------------------------------------------------------------

static u16 *copper, *copper_planes, *copper_colours;

static void copper_make(void) {
    u16 *c = copper;
    #define PUT(reg, v) (*c++ = (reg), *c++ = (v))
    *c++ = 0x3001; *c++ = 0xFFFE;      // line 48: by then frame() has changed what follows, as this starts over before it is called
    PUT(0x1FC, 0); PUT(0x100, 1); PUT(0x106, 0x20); // where the chips can, a black border
     PUT(0x10C, 0x11); PUT(0x104, 0); PUT(0x102, 0);
    PUT(0x08E, TOP << 8 | 0x81); PUT(0x090, ((TOP + H) & 255) << 8 | 0xC1); PUT(0x092, 0x38); PUT(0x094, 0xD0);
    PUT(0x108, ROW - PLANE); PUT(0x10A, ROW - PLANE);
    copper_planes = c; for (u16 i = 0; i < 8; ++i) PUT(0x0E0 + i * 2, 0);
    copper_colours = c; for (u16 i = 0; i < 16; ++i) PUT(0x180 + i * 2, 0);
    PUT(0x100, 0x4201);
    *c++ = 0xFFFF; *c++ = 0xFFFE;
}

static void point_at(const u8 *page) {
    u32 a = (u32)page;
    for (u16 i = 0; i < 4; ++i, a += PLANE) { copper_planes[i * 4 + 1] = a >> 16; copper_planes[i * 4 + 3] = a; }
}

// Counted at the start of every frame, where also the display is changed: `next` is a finished picture.
static u8 *volatile next;
static const u16 *volatile next_colours;
#if defined(FLOPPY)
static u16 slow_display;              // 50 a second
#include "floppy.h"
static void frame(void) {
    const u16 fast = !slow_display;
#else
static __attribute__((used)) void frame(void) {
    const u16 fast = !(GfxBase->DisplayFlags & PAL);
#endif
    static u16 sixth;
    if (fast && ++sixth == 6) sixth = 0; else ++clock_now; // 60 a second there
    if (!next) return;
    point_at(next);
    if (next_colours) for (u16 i = 0; i < 16; ++i) copper_colours[i * 2 + 1] = next_colours[i];
    next = NULL;
}
#if !defined(FLOPPY)
__asm__("_frame_server: movem.l d2-d7/a2-a6,-(sp)\n jsr _frame\n movem.l (sp)+,d2-d7/a2-a6\n lea 0xDFF000,a0\n moveq #0,d0\n rts\n");
extern void frame_server(void);
#endif

static u32 due;
#if defined(BTF_VERIFY)
#define MOST (BTF_VERIFY - 1)
#else
#define MOST (SLOW ? 6 : 5)           // no more pictures than this are left out in a row
#endif
static u16 left_out;

static u16 page(u8 n) { return n == 0xFF ? behind : n == 0xFE ? front : n & 3; }

static void flipped(void) { while (next) WaitTOF(); } // the page that was on the display is free only then

static void show(u8 which) {
    if (which == 0xFF) { const u16 t = front; front = behind; behind = t; } else if (which != 0xFE) front = which & 3;
    var[0xF7] = 0;
    if (pal_next != 0xFF) { colours = palettes + (pal_next & 31) * 16; pal_next = 0xFF; }
    due += (u16)var[0xFF];
    if ((s32)(clock_now - due) > 0 && left_out < MOST) {
#if defined(BTF_PROFILE)
#endif
        ++left_out; return;
    }
    left_out = 0;
#if defined(BTF_PROFILE)
    ++prof[0];
#endif
    SPENT(2, finish(front));
    if ((s32)(clock_now - due) > 15) due = clock_now - (SLOW ? 15 : 0); // the rest of the delay is forgotten, or it would never end
    SPENT(3, while ((s32)(clock_now - due) < 0) WaitTOF());
    flipped();
    next_colours = colours; next = store[front];
    shown = store[front];
}

// --- sound -----------------------------------------------------------------------------------------------------------

typedef struct { u16 res, note, period, words, again, none; u32 at; } Sound;
static const Sound *table; static u16 table_size;

static void lines(u16 n) { while (n--) { const u8 v = hw.vhposr >> 8; while ((u8)(hw.vhposr >> 8) == v) {} } }

static void play(u16 res, u8 note, u8 volume, u8 channel) {
    channel &= 3;
    volatile struct AudChannel *a = &hw.aud[channel];
    if (!volume) { a->ac_vol = 0; return; } // it goes on, unheard: stopped, it would hold on to its last level
    hw.dmacon = 1 << channel;
    const Sound *s = table;
    for (u16 i = table_size; i; --i, ++s) if (s->res == res && s->note == note) {
        a->ac_vol = volume > 63 ? 64 : volume; a->ac_per = s->period;
        lines(9);                     // until the voice has noticed that it was stopped
        a->ac_ptr = (UWORD *)(sounds + s->at); a->ac_len = s->words;
        hw.dmacon = DMAF_SETCLR | 1 << channel;
        lines(9);                     // and that it was started: what is written now is for the time after
        if (s->again) { a->ac_ptr = (UWORD *)(sounds + s->at + 2 * (s->words - s->again)); a->ac_len = s->again; }
        else { a->ac_ptr = (UWORD *)sounds; a->ac_len = 1; }
        return;
    }
}
static void quiet(void) { for (u16 i = 0; i < 4; ++i) hw.aud[i].ac_vol = 0; lines(9); hw.dmacon = 15; }

// --- the machine -----------------------------------------------------------------------------------------------------

#if defined(FLOPPY)
static void unpack(const u8 *from, const u8 *end, u8 *to) { // LZ4, while it is being read
#define NEED(n) while (arrived < end && from + (n) > arrived) disk_more()
    for (;;) {
        NEED(300);
        const u8 token = *from++; u32 n = token >> 4; u8 b;
        if (n == 15) do { NEED(1); n += b = *from++; } while (b == 255);
        NEED(n + 300);
        for (; n >= 4; n -= 4) { *to++ = *from++; *to++ = *from++; *to++ = *from++; *to++ = *from++; }
        for (; n; --n) *to++ = *from++;
        if (from >= end) return;
        const u8 *back = to - (from[0] | from[1] << 8); from += 2;
        n = token & 15;
        if (n == 15) do { NEED(1); n += b = *from++; } while (b == 255);
        for (n += 4; n >= 4; n -= 4) { *to++ = *back++; *to++ = *back++; *to++ = *back++; *to++ = *back++; }
        for (; n; --n) *to++ = *back++;
    }
}

static struct { s16 change; u16 then; } steps[89][16];
static void steps_init(void) {
    static const s8 next_step[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    for (u16 i = 0; i < 89; ++i) for (u16 n = 0; n < 16; ++n) {
        const s32 up = (s32)kSteps[i] * (2 * (n & 7) + 1) >> 3, d = n & 8 ? -up : up; s16 to = i + next_step[n & 7];
        if (to < 0) to = 0;
        if (to > 88) to = 88;
        steps[i][n].change = d; steps[i][n].then = to * sizeof *steps;
    }
}
static void samples(const u8 *from, u8 *to, u32 n) { // IMA ADPCM
    s16 v = 0; u16 at = 0;
    for (const u8 *const end = from + n; from < end;) {
        while (from >= arrived) disk_more();
        const u8 b = *from++;
        const u16 *e = (const u16 *)((const u8 *)steps + at + (b >> 4) * 4); v += (s16)e[0]; at = e[1]; *to++ = (u16)v >> 8;
        e = (const u16 *)((const u8 *)steps + at + (b & 15) * 4); v += (s16)e[0]; at = e[1]; *to++ = (u16)v >> 8;
    }
}
#undef MOST_DATA
#undef MOST_SOUND
#define MOST_DATA MOST_BODY
#define MOST_SOUND MOST_SOUNDS
#endif

static void start_part(u16 n) {
    quiet();
#if defined(BTF_PROFILE)
    report(n); const u32 began = clock_now;
#endif
    for (u16 i = 0; i < PAGES; ++i) finish(i);              // what is still to be drawn is made of the old part's shapes
    static u16 old[16];                                     // and the colours on the display are the old part's
    if (colours) { memcpy(old, colours, 32); colours = old; }
    all_changed();
#if defined(FLOPPY)
    const u16 k = n == 16009 ? 7 : n - 16001;
    const u32 *const head = kDisk[k].head;
    static u16 loaded = 99;
    if (k != loaded) {
    say(DISKS); find_disk(kDisk[k].disk);
    disk_begin(kDisk[k].at, sounds, kDisk[k].packed); unpack(sounds, sounds + kDisk[k].packed, memory);
    u8 *const packed = sounds + (MOST_SOUNDS - ((kDisk[k].sound_packed + 511) & ~511UL)); // at the end: what it becomes never catches up
    disk_begin(kDisk[k].sound_at, packed, kDisk[k].sound_packed); samples(packed, sounds, kDisk[k].sound_packed);
    motor_off(); say_nothing(); loaded = k;
    }
#else
    static char name[] = "part0";
    static u32 head[10];
    name[4] = '0' + (n == 16009 ? 8 : n - 16000);
    const BPTR f = Open((STRPTR)name, MODE_OLDFILE);
    if (!f || Read(f, head, 40) != 40) { stopped = 1; if (f) Close(f); return; }
    const u32 body = head[4] + head[5] * sizeof(Sound) + head[8];
    if (Read(f, memory, body) != (s32)body || Read(f, sounds, head[6]) != (s32)head[6]) stopped = 1;
    Close(f);
#endif
#if defined(BTF_PROFILE)
    prof[7] = clock_now - began;
#endif
    palettes = (const u16 *)memory; code = memory + head[0]; shapes = code + head[1]; actors = shapes + head[2];
    table = (const Sound *)(memory + head[4]); table_size = head[5];
    made = (const Ready *)(table + table_size); made_size = head[7];
    var[0xE4] = 20;
    memset(task, 0xFF, sizeof task); memset(task_next, 0xFF, sizeof task_next);
    memset(off, 0, 64); memset(off_next, 0, 64);
    task[0] = 0;
    due = clock_now;
}

#if defined(BTF_PROFILE)
static void report(u16 part) {
    static const u16 grey[16] = {0x000, 0xFFF};
    static u32 last; const u32 now = clock_now;
    for (u16 i = 1; i < 5; ++i) prof[i] = prof[i] / 313; // in frames again
    prof[1] = prof[1] | prof[7] << 10; prof[5] = (part - 16000) | (now - last) << 5; prof[6] = 0xA5A5A; 
    draw = spare; fill_page(spare, 0);
    for (u16 r = 0; r < 7; ++r) for (u16 b = 0; b < 20; ++b) if (prof[r] >> b & 1) for (u16 y = 0; y < 16; ++y) span(spare + (r * 24 + y) * ROW, b * 16, b * 16 + 15, 1);
    next_colours = grey; next = spare; while (next) WaitTOF();
    for (u16 i = 0; i < 100; ++i) WaitTOF();
    memset(prof, 0, sizeof prof); last = clock_now;
    next_colours = colours; next = shown; while (next) WaitTOF();
}
#endif

static void scroll(u16 from, u16 to, s16 v) {
    const u16 n = H - (v < 0 ? -v : v);
#if SLOW
    changing(to); finish(from);
    later[to].base = 0; later[to].count = 0; sees[to] = 0; // the few lines that come into view show something older then
    flipped();
    if (store[to] == shown) { u8 *t = store[to]; store[to] = spare; spare = t; copy_lines(t + (v > 0 ? 0 : (u32)n * ROW), store[to] + (v > 0 ? 0 : (u32)n * ROW), H - n); }
    page_changed(store[to]);
    copy_lines(store[from] + (v < 0 ? -v * ROW : 0), store[to] + (v > 0 ? v * ROW : 0), n);
#else
    changing(to); finish(from); finish(to);
    flipped();
    if (store[to] == shown) { u8 *t = store[to]; store[to] = spare; spare = t; copy_page(t, store[to]); }
    memcpy(store[to] + (v > 0 ? v * ROW : 0), store[from] + (v < 0 ? -v * ROW : 0), (u32)n * ROW);
#endif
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

// --- the stick in the second port, or the cursor keys and space ------------------------------------------------------

#if !defined(FLOPPY)
static struct IOStdReq *board; static struct MsgPort *port; static u8 matrix[16];
#endif
#if !defined(FLOPPY) || !defined(BTF_REPLAY)
static u16 down(u8 key) { return matrix[key >> 3] >> (key & 7) & 1; }
#endif

static u16 keys(void) { // right, left, down, up, action
#if !defined(FLOPPY)
    static u8 turn;
    if (board && !(SLOW && ++turn & 3)) { board->io_Command = KBD_READMATRIX; board->io_Data = matrix; board->io_Length = SysBase->LibNode.lib_Version < 36 ? 13 : 16; DoIO((struct IORequest *)board); if (down(0x45)) quit = 1; }
#endif
#if defined(BTF_REPLAY)
    static u32 at; static u16 used;
#if defined(BTF_TICK) // the tests may start at a part
    static u16 begun; if (!begun) { begun = 1; for (u16 i = 0; i < BTF_TICK; ++i) { while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; } ++used; } }
#endif
#if defined(BTF_PROFILE) && defined(FLOPPY)
#if BTF_PROFILE > 1 // more, from this tick on
    static u16 ticks; if (ticks % 50 == 0 && ticks >= BTF_PROFILE && ticks < BTF_PROFILE + 50 * 85) {
        volatile u16 *o = (volatile u16 *)0x3BC0 + (ticks - BTF_PROFILE) / 50 * 6;
        o[0] = clock_now; o[1] = prof[0]; o[2] = prof[2] / 313; o[3] = prof[4] / 313; o[4] = prof[1] / 313; o[5] = prof[3] / 313;
    }
#else
    static u16 ticks; if (ticks % 50 == 0 && ticks < 50 * 512) ((volatile u16 *)0x3BC0)[ticks / 50] = clock_now; // read by the tests
#endif
    ++ticks;
#endif
    while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
    return at < kReplayRuns ? (++used, kReplay[at].keys) : 0;
#else
    const u16 j = hw.joy1dat; u16 k = 0;
    if (j & 0x002 || down(0x4E)) k |= 1; else if (j & 0x200 || down(0x4F)) k |= 2;
    if ((j ^ j >> 1) & 0x100 || down(0x4C) || !(hw.potinp & 0x4000)) k |= 8; else if ((j ^ j >> 1) & 1 || down(0x4D)) k |= 4;
    if (!(ciaa.ciapra & 0x80) || down(0x40) || down(0x44)) k |= 16;
    hw.potgo = 0xFF00; // the second button, which jumps
    return k;
#endif
}

static void tables_init(void) {
#if SLOW
    for (u16 i = 0; i < 32; ++i) { left_of[i] = 0xFFFFFFFFUL >> i; left_of[32 + i] = 0xFFFFFFFFUL << (31 - i); }
#endif
    inverse[1] = 65535; for (u16 i = 2; i < 1100; ++i) inverse[i] = 65536UL / i;
}

static void game(void) {
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    pal_next = 0xFF; part_next = 16001;
#if defined(BTF_PART)
    part_next = BTF_PART;
#endif
    while (!quit && !stopped) {
        if (part_next) { start_part(part_next); part_next = 0; }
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
    }
}

#if defined(FLOPPY)
__attribute__((used)) void play_game(u8 *beside) __asm__("_play");
void play_game(u8 *beside) {
    memory = beside; copper = (u16 *)COPPER_AT; sounds = (u8 *)SOUNDS_AT;
    slow_display = !(hw.vposr & 0x1000);
    for (u16 i = 0; i < PAGES; ++i) { store[i] = (u8 *)PAGES_AT + (u32)i * PAGE_BYTES; fill_page(store[i], 0); }
    spare = (u8 *)PAGES_AT + (u32)PAGES * PAGE_BYTES; fill_page(spare, 0); shown = store[2];
    tables_init(); steps_init();
    copper_make(); point_at(shown);
    for (u16 i = 0; i < 8; ++i) { hw.spr[i].dataa = 0; hw.spr[i].datab = 0; }
    hw.cop1lc = (u32)copper; hw.copjmp1 = 0;
    hw.dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | DMAF_BLITTER;
    ciaa.ciaddra = 3; ciaa.ciapra = 2; ciab.ciaprb = 0xFF; ciab.ciaddrb = 0xFF; // the sound filter off; the drives
    hw.adkcon = 0x00FF;
    machine_init();
    game();
}
#else
int main(void) {
    int bad = 20;
    static struct Interrupt server;
    struct View *before; u16 dma = 0;
    GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 33);
    if (!GfxBase) return 20;
    u8 *pages = AllocMem(PAGE_BYTES * (PAGES + 1), MEMF_CHIP | MEMF_CLEAR);
    sounds = AllocMem(MOST_SOUND, MEMF_CHIP); memory = AllocMem(MOST_DATA, MEMF_ANY); copper = AllocMem(512, MEMF_CHIP);
    if (!pages || !sounds || !memory || !copper) {
        Write(Output(), (APTR)"Not enough memory: this needs 1 MB for graphics and sound, and 200 KB more.\n", 73);
        goto out;
    }
    for (u16 i = 0; i < PAGES; ++i) store[i] = pages + (u32)i * PAGE_BYTES;
    spare = pages + (u32)PAGES * PAGE_BYTES; shown = store[2];
    tables_init();
    port = CreateMsgPort();
    if (port) { board = (struct IOStdReq *)CreateIORequest(port, sizeof *board); if (board && OpenDevice((STRPTR)"keyboard.device", 0, (struct IORequest *)board, 0)) { DeleteIORequest((struct IORequest *)board); board = NULL; } }
    before = GfxBase->ActiView;
    LoadView(NULL); WaitTOF(); WaitTOF();
    copper_make(); point_at(shown);
    dma = hw.dmaconr;
    hw.dmacon = DMAF_SPRITE; for (u16 i = 0; i < 8; ++i) { hw.spr[i].dataa = 0; hw.spr[i].datab = 0; }
    hw.cop1lc = (ULONG)copper; hw.copjmp1 = 0;
    hw.dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER;
    ciaa.ciapra |= 2; // the sound filter off
    server.is_Node.ln_Type = NT_INTERRUPT; server.is_Node.ln_Pri = 5; server.is_Node.ln_Name = "fissure"; server.is_Code = (void (*)())frame_server;
    AddIntServer(INTB_VERTB, &server);
    game();
    quiet();
    RemIntServer(INTB_VERTB, &server);
    hw.cop1lc = (ULONG)GfxBase->copinit; hw.dmacon = DMAF_SETCLR | (dma & DMAF_SPRITE);
    LoadView(before); WaitTOF(); WaitTOF();
    bad = stopped ? 20 : 0;
out:
    if (board) { CloseDevice((struct IORequest *)board); DeleteIORequest((struct IORequest *)board); }
    if (port) DeleteMsgPort(port);
    if (copper) FreeMem(copper, 512);
    if (memory) FreeMem(memory, MOST_DATA);
    if (sounds) FreeMem(sounds, MOST_SOUND);
    if (pages) FreeMem(pages, PAGE_BYTES * (PAGES + 1));
    CloseLibrary((struct Library *)GfxBase);
    return bad;
}
#endif
