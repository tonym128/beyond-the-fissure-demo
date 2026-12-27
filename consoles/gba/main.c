// Beyond the Fissure for the Game Boy Advance: the game's own bytecode, run and drawn by the ARM7.
//
// The engine is the one we made for the Mega Drive (../megadrive/main.c), with a byte for a pixel and a mixer for the
// sounds. A picture is 240x150. The pages are in the console's large, slow memory and what is run most is in the small, fast one.
#include <string.h>
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
typedef volatile u16 vu16; typedef volatile u32 vu32;
#include "data.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif

#define FAST __attribute__((section(".iwram"), noinline))
#define SLOW __attribute__((section(".sbss"), aligned(4)))
#define IO16(at) (*(vu16 *)(0x04000000 + (at)))
#define IO32(at) (*(vu32 *)(0x04000000 + (at)))
#define PALETTE ((vu16 *)0x05000000)
#define SCREEN(n) (0x06000000 + (n) * 0xA000)
#define COUNT_OF(a) (sizeof(a) / sizeof *(a))

#define W 240
#define H 150
#define TOP 5                         // the picture's first line on the screen
#define PAGE_BYTES (W * H)

static u8 store[3][PAGE_BYTES] SLOW;
#define BACK store[0]
#define WORK store[1]
#define BACK2 store[2]
static u8 *const page_at[4] = {store[0], store[1], store[1], store[2]};

static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static const u8 *code, *shapes, *actors, *bank;
static u16 part_next, stopped;
static u8 *draw, *front;
static const u16 *palettes, *colours; // colours: the palette in use. It may be of the part before this one
static u8 pal_next, hidden = 1;     // hidden: the page of the screen that is not shown, where the next picture goes
volatile u32 stats[4] SLOW;           // for the tests: pictures shown, pictures left out, most late, ticks

// --- drawing ---------------------------------------------------------------------------------------------------------

// Few lines at a time: the sound's interrupt has to wait for each of these.
static void move(const void *from, void *to, u32 bytes, u32 how) {
    while (bytes) {
        const u32 n = bytes < 1200 ? bytes : 1200;
        IO32(0xD4) = (u32)from; IO32(0xD8) = (u32)to; IO32(0xDC) = 0x84000000 | how | n >> 2;
        if (!how) from = (const u8 *)from + n;
        to = (u8 *)to + n; bytes -= n;
    }
}
static void copy_page(const u8 *from, u8 *to) { move(from, to, PAGE_BYTES, 0); }
static void fill_page(u8 *to, u32 c) { static u32 colour; *(vu32 *)&colour = c; move(&colour, to, PAGE_BYTES, 0x01000000); }

static inline __attribute__((always_inline)) void span(u8 *p, s32 n, u32 c) {
    if ((u32)p & 1) { *p++ = c; --n; }
    if (n >= 12) {
        if ((u32)p & 2) { *(u16 *)p = c; p += 2; n -= 2; }
        for (; n >= 16; n -= 16, p += 16) { u32 *q = (u32 *)p; q[0] = c; q[1] = c; q[2] = c; q[3] = c; }
    }
    for (; n >= 2; n -= 2, p += 2) *(u16 *)p = c;
    if (n > 0) *p = c;
}

// Colour 16 lightens what is there, 17 and more shows the background through.
static FAST void span_odd(u8 *p, s32 n, u32 light) {
    const s32 under = BACK - draw;
    if (light) while (n--) *p++ |= 8;
    else while (n--) { *p = p[under]; ++p; }
}

static inline s32 scale_y(s32 y) { return kY[(y < -1024 ? -1024 : y > 2047 ? 2047 : y) + 1024]; }

static FAST void line(s32 x1, s32 x2, s32 y, u32 colour) {
    if (x1 < 0) x1 = 0;
    if (x2 >= W) x2 = W - 1;
    if (x1 > x2 || (u32)y >= H) return;
    u8 *p = draw + y * W + x1;
    if (colour >= 16) span_odd(p, x2 - x1 + 1, colour == 16); else span(p, x2 - x1 + 1, colour * 0x01010101);
}

static FAST void polygon(const u8 *d, u32 colour, u32 zoom, s32 px, s32 py) {
    static s16 xs[52], ys[52];
    const s32 bw = d[0] * zoom >> 6, bh = d[1] * zoom >> 6;
    const s32 n = d[2];
    d += 3;
    const s32 ox = px - (bw >> 1), oy = py - (bh >> 1);
    if (ox > 319 || ox + bw < 0 || oy > 199 || oy + bh < 0 || n < 4 || n > 50) return;
    // As it is on the screen in part, and is at most 1020 wide, the tables hold all of it.
    const s16 *kx = kX + 1024 + ox, *ky = kY + 1024 + oy;
    if (bw == 0 && bh == 1 && n == 4) { line(kx[0], kx[0], ky[0], colour); return; }
    const s32 half = n >> 1;
    for (s32 i = 0; i < half; ++i, d += 2) { xs[i] = kx[d[0] * zoom >> 6]; ys[i] = ky[d[1] * zoom >> 6]; }
    for (s32 i = half; i < n; ++i, d += 2) xs[i] = kx[d[0] * zoom >> 6]; // the other side has its corners on the same lines
    s32 at = ys[0];
    if (ys[half - 1] == at) { // too low to have a line of its own left at this size: give it one
        s32 lo = xs[0], hi = xs[0];
        for (s32 k = 1; k < n; ++k) { if (xs[k] < lo) lo = xs[k]; if (xs[k] > hi) hi = xs[k]; }
        line(lo, hi, at, colour);
        return;
    }
    const u32 c = colour * 0x01010101;
    const s16 *l = xs + n - 1, *r = xs, *y = ys;
    for (s32 left = half - 1; left; --left, ++y, ++r, --l) {
        s32 h = y[1] - y[0];
        if (h <= 0) continue;
        const s32 inv = h == 1 ? 0 : kInverse[h];
        s32 a = (l[0] << 16) | 0x7FFF, b = (r[0] << 16) | 0x8000;
        const s32 da = (l[-1] - l[0]) * inv, db = (r[1] - r[0]) * inv;
        if (at < 0) {
            const s32 skip = -at < h ? -at : h;
            a += da * skip; b += db * skip; h -= skip; at += skip;
        }
        if (at + h > H) h = H - at;
        if (h <= 0) { if (at >= H) return; continue; }
        u8 *row = draw + at * W;
        at += h;
        do {
            s32 x1 = a >> 16, x2 = b >> 16;
            a += da; b += db;
            if (x1 < 0) x1 = 0;
            if (x2 >= W) x2 = W - 1;
            if (x1 <= x2) { if (colour < 16) span(row + x1, x2 - x1 + 1, c); else span_odd(row + x1, x2 - x1 + 1, colour == 16); }
            row += W;
        } while (--h);
        if (at >= H) return;
    }
}

static FAST void shape(const u8 *d, u32 colour, u32 zoom, s32 x, s32 y) {
    const u32 kind = *d++;
    if (kind >= 0xC0) { polygon(d, colour & 0x80 ? kind & 0x3F : colour, zoom, x, y); return; }
    if ((kind & 0x3F) != 2) return;
    x -= d[0] * zoom >> 6; y -= d[1] * zoom >> 6;
    s32 left = d[2];
    d += 3;
    for (; left >= 0; --left) {
        const u32 at = d[0] << 8 | d[1];
        const s32 cx = x + (s32)(d[2] * zoom >> 6), cy = y + (s32)(d[3] * zoom >> 6);
        d += 4;
        u32 c = 0xFF;
        if (at & 0x8000) { c = d[0] & 0x7F; d += 2; }
        shape(bank + (u16)(at << 1), c, zoom, (s16)cx, (s16)cy);
    }
}

// --- drawing later, or not at all: see the Mega Drive's ----------------------------------------------------------------

typedef struct { const u8 *at, *bank; s16 x, y; u16 zoom; } Todo;
#define TODOS 255
static struct { Todo todo[TODOS]; u16 count; u8 base, from; u32 fill; } later[3] SLOW; // base: 0 nothing, 1 fill, 2 copy page `from`

static inline u32 number(const u8 *p) { return p == BACK ? 0 : p == WORK ? 1 : 2; }

static void finish(u32 n) {
    if (n && later[n].count && (later[0].base || later[0].count)) finish(0); // the shapes may show page 0 through themselves
    if (later[n].base == 1) fill_page(store[n], later[n].fill);
    else if (later[n].base == 2) copy_page(store[later[n].from], store[n]);
    later[n].base = 0;
    if (!later[n].count) return;
    u8 *const was = draw; const u8 *const old = bank;
    draw = store[n];
    const Todo *t = later[n].todo;
    for (u32 i = later[n].count; i; --i, ++t) { bank = t->bank; shape(t->at, 0xFF, t->zoom, t->x, t->y); }
    later[n].count = 0;
    draw = was; bank = old;
}

// Page n is about to change: whoever still has to read it as it is does so now.
static void changing(u32 n) {
    for (u32 i = 0; i < 3; ++i) if (i != n && ((later[i].base == 2 && later[i].from == n) || (n == 0 && later[i].count))) finish(i);
}

static void wipe(u8 *p, u32 c) {
    const u32 n = number(p);
    changing(n);
    later[n].count = 0; later[n].base = 1; later[n].fill = c;
}

static void duplicate(const u8 *from, u8 *to) {
    const u32 a = number(from), b = number(to);
    if (a == b) return;
    changing(b);
    if (later[a].base || later[a].count) finish(a);
    later[b].count = 0; later[b].base = 2; later[b].from = a;
}

static void add(const u8 *at, u16 zoom, s16 x, s16 y) {
    const u32 n = number(draw);
    changing(n);
    if (later[n].count == TODOS) finish(n);
    Todo *t = &later[n].todo[later[n].count++];
    t->at = at; t->bank = bank; t->zoom = zoom; t->x = x; t->y = y;
}

// --- sound, and what happens once a picture of the console's -----------------------------------------------------------

#define SAMPLES 304                   // in a picture; its 280896 cycles are 304 times the timer's 924
static s8 ring[2][SAMPLES] __attribute__((aligned(4)));
static struct { const s8 *at, *end; s32 again, volume; } voice[4]; // again: how far back it goes at its end, 0 for no further
static vu32 vblanks;
static volatile u8 flip;              // a finished picture is waiting to be shown
static volatile u16 tapped;           // keys pressed since the game last looked

static FAST void mix(s8 *out) {
    static s16 sum[SAMPLES];
    for (u32 *p = (u32 *)sum, *e = (u32 *)(sum + SAMPLES); p < e; p += 4) p[0] = p[1] = p[2] = p[3] = 0;
    for (u32 v = 0; v < 4; ++v) {
        const s8 *at = voice[v].at;
        if (!at) continue;
        const s32 volume = voice[v].volume;
        s16 *to = sum;
        s32 left = SAMPLES;
        while (left) {
            s32 n = voice[v].end - at;
            if (n > left) n = left;
            left -= n;
            for (; n >= 4; n -= 4, at += 4, to += 4) { to[0] += at[0] * volume; to[1] += at[1] * volume; to[2] += at[2] * volume; to[3] += at[3] * volume; }
            for (; n; --n) *to++ += *at++ * volume;
            if (at == voice[v].end) { if (!voice[v].again) { at = 0; break; } at -= voice[v].again; }
        }
        voice[v].at = at;
    }
    for (u32 i = 0; i < SAMPLES; ++i) { s32 s = sum[i] >> 7; if (s > 127) s = 127; else if (s < -128) s = -128; out[i] = s; }
}

FAST void vblank(void) {
    static u32 half;
    half ^= 1;
    if (!half) { IO16(0xC6) = 0; IO32(0xBC) = (u32)ring; IO32(0xC0) = 0x040000A0; IO16(0xC4) = 4; IO16(0xC6) = 0xB640; }
    if (flip) {
        IO16(0) = 0x0404 | hidden << 4;
        hidden ^= 1;
        if (colours) for (u32 i = 0; i < 16; ++i) PALETTE[i] = colours[i];
        flip = 0;
    }
    ++vblanks;
    tapped |= ~IO16(0x130) & 0x3FF;
    IO16(0x202) = 1; *(vu16 *)0x03007FF8 |= 1;
    mix(ring[half ^ 1]);
}

extern void irq(void);
static inline void doze(void) { __asm__ volatile("swi 0x020000" ::: "r0", "r1", "r2", "r3", "memory"); }

static void start(void) {
    IO16(0x204) = 0x4317;             // the cartridge's speed, and reading ahead
    IO16(0x208) = 0;
    PALETTE[0] = 0;
    memset(store, 0, sizeof store); memset(later, 0, sizeof later); // the console does not promise it is clear
    memset((void *)stats, 0, sizeof stats);
    fill_page((u8 *)SCREEN(0), 0xFFFFFFFF); fill_page((u8 *)SCREEN(0) + 2400, 0xFFFFFFFF); // colour 255 is the black around the picture
    fill_page((u8 *)SCREEN(1), 0xFFFFFFFF); fill_page((u8 *)SCREEN(1) + 2400, 0xFFFFFFFF);
    PALETTE[255] = 0;
    IO16(0) = 0x0404;                 // mode 4, background 2
    IO16(0x84) = 0x80; IO16(0x82) = 0x0B04; // the one sound channel, on both sides, at full volume, by timer 0
    *(vu32 *)0x03007FFC = (u32)irq;
    IO16(4) = 8; IO16(0x200) = 1; IO16(0x202) = 0xFFFF;
    while (IO16(6) != 100) {}         // far from where the interrupt sets the sound going again
    IO16(0x100) = 65536 - 924; IO16(0x102) = 0x80;
    IO16(0x208) = 1;
}

// --- the screen --------------------------------------------------------------------------------------------------------

static u32 due;                       // in 300ths of a second: 6 are one of the game's ticks
static inline u32 clock_now(void) { return vblanks * 5; }
#define LATE 6                        // later than this, a picture is left out
#define MOST 5                        // but no more than so many in a row
static u16 left_out;

static void show(u8 which) {
    if (which == 0xFF) front = WORK; else if (which != 0xFE) front = page_at[which & 3];
    var[0xF7] = 0;
    due += (u16)var[0xFF] * 6;
    const s32 late = clock_now() - due;
    if (late > (s32)stats[2] && vblanks > 600) stats[2] = late;
    const u16 *const next = pal_next != 0xFF ? palettes + (pal_next & 31) * 16 : 0;
    if (late > LATE && left_out < MOST) {
        ++left_out; ++stats[1];
        if (next) { while (flip) doze(); colours = next; pal_next = 0xFF; }
        return;
    }
    left_out = 0;
    finish(number(front));
    if (late > 100) due = clock_now(); // too far behind to catch up: do not try
    while (flip) doze();
    move(front, (void *)(SCREEN(hidden) + TOP * W), PAGE_BYTES, 0);
    if (next) { colours = next; pal_next = 0xFF; }
    while ((s32)(clock_now() - due) < 0) doze();
    ++stats[0];
    flip = 1;
}

// --- the machine -------------------------------------------------------------------------------------------------------

static void play(u16 res, u8 note, u8 volume, u8 channel) {
    channel &= 3;
    voice[channel].at = 0;
    if (!volume) return;
    for (u32 i = 0; i < COUNT_OF(kSounds); ++i)
        if (kSounds[i].res == res && kSounds[i].note == note) {
            const s8 *const at = (const s8 *)kSounds[i].data;
            voice[channel].volume = volume > 63 ? 63 : volume;
            voice[channel].end = at + kSounds[i].size;
            voice[channel].again = kSounds[i].again < 0 ? 0 : kSounds[i].size - kSounds[i].again;
            __asm__ volatile("" ::: "memory");
            voice[channel].at = at;   // last: from here on the interrupt plays it
            return;
        }
}

static void quiet(void) { for (u32 i = 0; i < 4; ++i) voice[i].at = 0; }

static void start_part(u32 n) {
    quiet();
    const u32 i = n == 16009 ? 8 : n - 16000;
    palettes = (const u16 *)kParts[i].pal; code = kParts[i].code; shapes = kParts[i].shapes; actors = kParts[i].actors;
    var[0xE4] = 20;
    memset(task, 0xFF, sizeof task); memset(task_next, 0xFF, sizeof task_next);
    memset(off, 0, sizeof off); memset(off_next, 0, sizeof off_next);
    task[0] = 0;
}

static u8 *page(u32 n) { return n == 0xFF ? WORK : n == 0xFE ? front : page_at[n & 3]; }

static FAST const u8 *run(const u8 *pc) {
    u32 sp = 0;
    #define B (*pc++)
    #define WORD (pc += 2, (u16)(pc[-2] << 8 | pc[-1]))
    for (;;) {
        const u32 op = B;
        if (op & 0x80) {
            const u16 at = (op << 8 | *pc) << 1; ++pc;
            s32 x = B, y = B;
            if (y > 199) { x += y - 199; y = 199; }
            bank = shapes; add(bank + at, 64, x, y);
            continue;
        }
        if (op & 0x40) {
            const u16 at = WORD << 1;
            s16 x = B, y;
            if (!(op & 0x20)) { if (!(op & 0x10)) { x = x << 8 | *pc; ++pc; } else x = var[x]; } else if (op & 0x10) x += 256;
            y = B;
            if (!(op & 8)) { if (!(op & 4)) { y = y << 8 | *pc; ++pc; } else y = var[y]; }
            u16 zoom = 64;
            bank = shapes;
            if ((op & 3) == 1) zoom = var[B]; else if ((op & 3) == 2) zoom = B; else if ((op & 3) == 3) bank = actors;
            add(bank + at, zoom, x, y);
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
            const u8 how = B; const s16 b = var[B]; s16 a = B; u32 yes = 0;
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
            u32 a = B, b = B & 63; const u8 what = B;
            for (; a <= b; ++a) if (what == 2) task_next[a] = 0xFFFE; else if (what < 2) off_next[a] = what;
            break;
        }
        case 0x0D: draw = page(B); break;
        case 0x0E: { u8 *p = page(B); const u32 c = (B & 15) * 0x01010101; wipe(p, c); break; }
        case 0x0F: {
            u32 from = B; u8 *to = page(B); const u8 *src;
            if (from >= 0xFE || !((from &= 0xBF) & 0x80)) { src = page(from); duplicate(src, to); break; }
            src = page(from & 3);
            const s32 v = var[0xF9];
            if (src == to || v < -199 || v > 199) break;
            const s32 s = v < 0 ? -scale_y(-v) : scale_y(v);
            if (!s) { duplicate(src, to); break; }
            changing(number(to)); finish(number(src)); finish(number(to));
            move(src + (s < 0 ? -s * W : 0), to + (s > 0 ? s * W : 0), (H - (s < 0 ? -s : s)) * W, 0);
            break;
        }
        case 0x10: show(B); break;
        case 0x11: return 0;
        case 0x12: pc += 5; break;
        case 0x13: { s16 *v = &var[B]; *v -= var[B]; break; }
        case 0x14: { s16 *v = &var[B]; *v &= WORD; break; }
        case 0x15: { s16 *v = &var[B]; *v |= WORD; break; }
        case 0x16: { s16 *v = &var[B]; *v = (u16)*v << (WORD & 15); break; }
        case 0x17: { s16 *v = &var[B]; *v = (u16)*v >> (WORD & 15); break; }
        case 0x18: { const u16 r = WORD; const u8 n = B, v = B, c = B; play(r, n, v, c); break; }
        case 0x19: { const u16 r = WORD; if (!r) quiet(); else if (r >= 16000) part_next = r; break; }
        case 0x1A: pc += 5; break;
        default: stopped = 1; return 0;
        }
    }
}

enum { K_A = 1, K_B = 2, K_START = 8, K_RIGHT = 16, K_LEFT = 32, K_UP = 64, K_DOWN = 128, K_R = 256 };

static u32 keys(void) { // right, left, down, up, action
#if defined(BTF_REPLAY)
    static u32 at, used;
    while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
    return at < kReplayRuns ? (++used, kReplay[at].keys) : 0;
#else
    static u32 before;
    IO16(0x208) = 0;                  // a tap can be over before a slow picture is done: those count too
    u32 k = tapped | (~IO16(0x130) & 0x3FF);
    tapped = 0;
    IO16(0x208) = 1;
    if (k & ~before & K_START) {      // pause
        IO16(0x82) = 0x0804;          // and the sound with it
        do { before = k; const u32 t = vblanks; while (t == vblanks) doze(); k = ~IO16(0x130) & 0x3FF; } while (!(k & ~before & K_START));
        IO16(0x82) = 0x0B04;
        due = clock_now(); tapped = 0;
    }
    before = k;
    return (k & K_RIGHT ? 1 : k & K_LEFT ? 2 : 0) | (k & K_DOWN ? 4 : 0) | (k & (K_UP | K_B) ? 8 : 0) | (k & (K_A | K_R) ? 16 : 0);
#endif
}

int main(void) {
    start();
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    pal_next = 0xFF; draw = front = WORK;
    part_next = 16001;
    due = clock_now();
    for (;;) {
        if (part_next) { start_part(part_next); part_next = 0; }
        for (u32 i = 0; i < 64; ++i) {
            off[i] = off_next[i];
            const u16 n = task_next[i];
            if (n != 0xFFFF) { task[i] = n == 0xFFFE ? 0xFFFF : n; task_next[i] = 0xFFFF; }
        }
        ++stats[3];
        const u32 k = keys();
        const s16 ud = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFB] = var[0xE5] = ud;
        var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0;
        var[0xFD] = k & 15;
        var[0xFA] = k & 16 ? 1 : 0;
        var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (u32 i = 0; i < 64 && !stopped; ++i) if (!off[i] && task[i] != 0xFFFF) {
            const u8 *pc = run(code + task[i]);
            task[i] = pc ? pc - code : 0xFFFF;
        }
        if (stopped) { left_out = MOST; show(0xFE); for (;;) doze(); }
    }
}
