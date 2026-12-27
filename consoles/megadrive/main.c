// Beyond the Fissure for the Mega Drive: the game's own bytecode, run and drawn by the 68000.
//
// After the 1992 version, as Fabien Sanglard describes it (fabiensanglard.net/another_world_polygons_Genesis): the pages
// are in the 64 KB of RAM, and a finished picture is copied to video memory in one go. A picture is 208x160. Its bytes are
// already in the order of the tiles, column after column, so it needs no conversion. There is RAM for three pages. The
// game has four; 1 and 2, the picture on the screen and the next one, are the same here, as the one shown is in video memory.
#include <genesis.h>
#include "data.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif

#define W 208
#define H 160
#define COLS (W / 8)
#define COL_BYTES (H * 4)
#define PAGE_BYTES (COLS * COL_BYTES)
#define TOP 32                        // the picture's first line on the screen
#define TILE(b) (1 + (b) * (PAGE_BYTES / 32))
#define PLANE(b) ((b) ? 0xE000 : 0xC000)

#define Z80(a) ((vu8 *)(Z80_RAM + (a))) // bytes in the sound processor's memory

static u32 store[3][PAGE_BYTES / 4];
#define BACK ((u8 *)store[0])
#define WORK ((u8 *)store[1])
#define BACK2 ((u8 *)store[2])
static u8 *const page_at[4] = {(u8 *)store[0], (u8 *)store[1], (u8 *)store[1], (u8 *)store[2]};

static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static const u8 *code, *bank;
static u16 part, part_next, stopped;
static u8 *draw;
static u8 *front;
static const u16 *palettes;
static const u16 *colours;            // the palette in use: it may be of the part before this one
static u8 pal_next, hidden;

#if defined(BTF_PROFILE)
u32 prof[6]; // in 76800ths of a second: copying and filling, shapes, waiting, sending; and the pictures and ticks
#define TIMED(n, what) do { const u32 t0 = getSubTick(); what; prof[n] += getSubTick() - t0; } while (0)
#define COUNT(n) ++prof[n]
#else
#define TIMED(n, what) do { what; } while (0)
#define COUNT(n)
#endif

// --- drawing ---------------------------------------------------------------------------------------------------

static const u32 left_mask[8] = {0xFFFFFFFF, 0x0FFFFFFF, 0x00FFFFFF, 0x000FFFFF, 0x0000FFFF, 0x00000FFF, 0x000000FF, 0x0000000F};
static const u32 right_mask[8] = {0xF0000000, 0xFF000000, 0xFFF00000, 0xFFFF0000, 0xFFFFF000, 0xFFFFFF00, 0xFFFFFFF0, 0xFFFFFFFF};
static const u16 column[COLS] = {0, 640, 1280, 1920, 2560, 3200, 3840, 4480, 5120, 5760, 6400, 7040, 7680, 8320, 8960, 9600, 10240, 10880, 11520, 12160, 12800, 13440, 14080, 14720, 15360, 16000};

static void copy_page(const u8 *from, u8 *to) {
    u16 n = PAGE_BYTES / 40 - 1;
    asm volatile("1: movem.l (%0)+,%%d1-%%d7/%%a2-%%a4\n movem.l %%d1-%%d7/%%a2-%%a4,(%1)\n lea 40(%1),%1\n dbra %2,1b"
                 : "+a"(from), "+a"(to), "+d"(n) : : "d1", "d2", "d3", "d4", "d5", "d6", "d7", "a2", "a3", "a4", "memory", "cc");
}

static void fill_page(u8 *to, u32 c) {
    u16 n = PAGE_BYTES / 32 - 1;
    u32 *p = (u32 *)to;
    do { *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; } while (n--);
}

// SGDK's mulu() is a function call; this is the instruction.
static inline __attribute__((always_inline)) u32 times(u16 a, u16 b) { u32 r = a; __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b) : "cc"); return r; }

typedef struct { s32 a, b, da, db; u8 *row, *end; u32 colour; } Job; // for spans.s
extern void spans_inside(Job *);
extern void spans_clipped(Job *);

// Colour 16 lightens what is there, 17 and more shows the background through.
static void span_odd(u8 *row, s16 x1, s16 x2, bool light) {
    const s32 under = BACK - draw;
    for (u16 a = (u16)x1 >> 3, b = (u16)x2 >> 3, i = a; i <= b; ++i) {
        u32 m = 0xFFFFFFFF, *p = (u32 *)(row + column[i]);
        if (i == a) m = left_mask[x1 & 7];
        if (i == b) m &= right_mask[x2 & 7];
        if (light) *p |= m & 0x88888888; else *p = (*p & ~m) | (*(u32 *)((u8 *)p + under) & m);
    }
}

static inline s16 scale_x(s16 x) { return kX[(x < -1024 ? -1024 : x > 2047 ? 2047 : x) + 1024]; }
static inline s16 scale_y(s16 y) { return kY[(y < -1024 ? -1024 : y > 2047 ? 2047 : y) + 1024]; }
static inline s16 zoomed(u8 v, u16 zoom) { return zoom == 64 ? v : (s16)(times(v, zoom) >> 6); }

static void line(s16 x1, s16 x2, s16 y, u16 colour, u32 c) {
    if (x2 < 0 || x1 >= W || (u16)y >= H) return;
    if (x1 < 0) x1 = 0;
    if (x2 >= W) x2 = W - 1;
    u8 *row = draw + (y << 2);
    if (colour >= 16) { span_odd(row, x1, x2, colour == 16); return; }
    Job job = {(s32)x1 << 16, (s32)x2 << 16, 0, 0, row, row + 4, c};
    spans_inside(&job);
}

// Both edges upright: a column at a time, which has nothing to work out for a line.
static void box(u8 *row, s16 x1, s16 x2, u16 h, u32 c) {
    const u16 a = (u16)x1 >> 3, b = (u16)x2 >> 3;
    for (u16 i = a; i <= b; ++i) {
        u32 *p = (u32 *)(row + column[i]), m = 0xFFFFFFFF;
        if (i == a) m = left_mask[x1 & 7];
        if (i == b) m &= right_mask[x2 & 7];
        u16 n = h;
        if (m == 0xFFFFFFFF) {
            for (; n >= 8; n -= 8) { *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; *p++ = c; }
            for (; n; --n) *p++ = c;
        } else {
            const u32 set = c & m, keep = ~m;
            for (; n; --n) { *p = (*p & keep) | set; ++p; }
        }
    }
}

static void polygon(const u8 *d, u16 colour, u16 zoom, s16 px, s16 py) {
    static s16 xs[52], ys[52];
    static const u32 full[16] = {0, 0x11111111, 0x22222222, 0x33333333, 0x44444444, 0x55555555, 0x66666666, 0x77777777, 0x88888888, 0x99999999, 0xAAAAAAAA, 0xBBBBBBBB, 0xCCCCCCCC, 0xDDDDDDDD, 0xEEEEEEEE, 0xFFFFFFFF};
    const s16 bw = zoomed(d[0], zoom), bh = zoomed(d[1], zoom);
    const u16 n = d[2];
    const u32 c = full[colour & 15];
    d += 3;
    if (bw == 0 && bh == 1 && n == 4) { const s16 x = scale_x(px); line(x, x, scale_y(py), colour, c); return; }
    const s16 ox = px - (bw >> 1), oy = py - (bh >> 1);
    if (ox > 319 || ox + bw < 0 || oy > 199 || oy + bh < 0 || n < 4 || n > 50) return;
    // As it is on the screen in part, and is at most 1020 wide, the tables hold all of it.
    const s16 *kx = kX + 1024 + ox, *ky = kY + 1024 + oy;
    const u16 half = n >> 1;
    s16 *x = xs, *y = ys;
    s16 beyond = 0; // negative as soon as a corner is off the picture at the left or right
    #define X(v) { const s16 at_x = kx[v]; *x++ = at_x; beyond |= at_x | (W - 1 - at_x); }
    if (zoom == 64) {
        for (u16 i = half; i; --i, d += 2) { X(d[0]) *y++ = ky[d[1]]; }
        for (u16 i = half; i; --i, d += 2) X(d[0]) // the other side has its corners on the same lines
    } else {
        for (u16 i = half; i; --i, d += 2) { X(zoomed(d[0], zoom)) *y++ = ky[zoomed(d[1], zoom)]; }
        for (u16 i = half; i; --i, d += 2) X(zoomed(d[0], zoom))
    }
    s16 at = ys[0];
    if (ys[half - 1] == at) { // too low to have a line of its own left at this size: give it one
        s16 lo = xs[0], hi = xs[0];
        for (u16 k = 1; k < n; ++k) { if (xs[k] < lo) lo = xs[k]; if (xs[k] > hi) hi = xs[k]; }
        line(lo, hi, at, colour, c);
        return;
    }
    const bool inside = beyond >= 0;
    Job job;
    job.colour = c;
    const s16 *l = xs + n - 1, *r = xs;
    y = ys;
    for (u16 left = half - 1; left; --left, ++y, ++r, --l) {
        s16 h = y[1] - y[0];
        if (h <= 0) continue;
        const s16 dl = l[-1] - l[0], dr = r[1] - r[0];
        job.a = ((s32)l[0] << 16) | 0x7FFF; job.b = ((s32)r[0] << 16) | 0x8000;
        if (h == 1) { job.da = 0; job.db = 0; }
        else {
            const u16 inv = kInverse[h];
            job.da = dl < 0 ? -(s32)times(-dl, inv) : (s32)times(dl, inv);
            job.db = dr < 0 ? -(s32)times(-dr, inv) : (s32)times(dr, inv);
        }
        if (at < 0) {
            s16 skip = -at; if (skip > h) skip = h;
            for (s16 k = skip; k; --k) { job.a += job.da; job.b += job.db; }
            h -= skip; at += skip;
        }
        if (at + h > H) h = H - at;
        if (h <= 0) { if (at >= H) return; continue; }
        job.row = draw + (at << 2);
        at += h;
        if (colour < 16) {
            if (!dl && !dr && h > 2) {
                s16 x1 = l[0], x2 = r[0];
                if (x1 < 0) x1 = 0;
                if (x2 >= W) x2 = W - 1;
                if (x1 <= x2) box(job.row, x1, x2, h, c);
                if (at >= H) return;
                continue;
            }
            job.end = job.row + (h << 2);
            if (inside) spans_inside(&job); else spans_clipped(&job);
        } else do {
            s16 x1 = job.a >> 16, x2 = job.b >> 16;
            job.a += job.da; job.b += job.db;
            if (x1 < W && x2 >= 0) { if (x1 < 0) x1 = 0; if (x2 >= W) x2 = W - 1; if (x1 <= x2) span_odd(job.row, x1, x2, colour == 16); }
            job.row += 4;
        } while (--h);
        if (at >= H) return;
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

// --- shapes drawn ahead of time (ready.py, ready.s) -----------------------------------------------------------------

typedef struct { u16 kind, count; const u8 *polygons, *file; u32 ways[]; } Item; // kind 0: in its place; 1: moves; 2: changes its size; 3: polygons only
typedef struct { s16 columns, left, top, lines; u16 at[]; } Ready;
extern const Item *const items[];
extern void ready_columns(const Ready *shape, const u16 *columns, u8 *to, s32 under, u32 count);

static void ready(const Ready *r, s16 col, s16 y) {
    s16 n = r->columns, h = r->lines; const u16 *at = r->at;
    col += r->left; y += r->top;
    if (col < 0) { at -= col; n += col; col = 0; }
    if (col + n > COLS) n = COLS - col;
    if (n <= 0 || y >= H || y + h <= 0) return;
    const s32 under = BACK - draw;
    u8 *to = draw + column[col];
    if (y >= 0 && y + h <= H) { ready_columns(r, at, to + (y << 2), under, n); return; }
    // Beyond the top or bottom: what is on the page is brought to where there is room, a column at a time.
    static u32 room[TALL];
    const s16 from = y < 0 ? 0 : y, end = y + h > H ? H : y + h;
    for (; n; --n, ++at, to += COL_BYTES) {
        if (!*at) continue;
        u32 *a = (u32 *)to + from, *b = room + (from - y);
        for (s16 k = end - from; k; --k) *b++ = *a++;
        ready_columns(r, at, (u8 *)room, to + ((s32)y << 2) + under - (u8 *)room, 1);
        a = (u32 *)to + from; b = room + (from - y);
        for (s16 k = end - from; k; --k) *a++ = *b++;
    }
}

static void item(const Item *i, u16 zoom, s16 x, s16 y) {
    if (i->kind == 0) { ready((const Ready *)i->ways[0], 0, 0); return; }
    if (i->kind < 3) {
        const s16 px = scale_x(x); u32 r = 0;
        if (i->kind == 1) r = i->ways[px & 7];
        else {
            const u16 want = zoom << 3 | (px & 7); u16 a = 0, b = i->count;
            while (a < b) { const u16 m = (a + b) >> 1; if ((u16)i->ways[m * 2] < want) a = m + 1; else b = m; }
            if (a < i->count && (u16)i->ways[a * 2] == want) r = i->ways[a * 2 + 1];
        }
        if (r) { ready((const Ready *)r, px >> 3, scale_y(y)); return; }
    }
    bank = i->file; shape(i->polygons, 0xFF, zoom, x, y);
}

// --- drawing later, or not at all ------------------------------------------------------------------------------------
// What is to be done to a page is written down, and done when somebody looks at the page: when it is shown, or copied
// after changes. A page that is wiped first was never needed. So when the game runs late it can leave out pictures, and
// with them nearly all of the work, while the script and its music go on in time. The result is the same to the pixel.

typedef struct { const Item *item; s16 x, y; u16 zoom; } Todo;
#define TODOS 80
static struct { Todo todo[TODOS]; u16 count; u8 base, from; u32 fill; } later[3]; // base: 0 nothing, 1 fill, 2 copy page `from`

static inline u16 number(const u8 *p) { return p == BACK ? 0 : p == WORK ? 1 : 2; }

static void finish(u16 n) {
    if (n && later[n].count && (later[0].base || later[0].count)) finish(0); // the shapes may show page 0 through themselves
    u8 *const p = (u8 *)store[n];
    if (later[n].base == 1) TIMED(0, fill_page(p, later[n].fill));
    else if (later[n].base == 2) TIMED(0, copy_page((u8 *)store[later[n].from], p));
    later[n].base = 0;
    if (!later[n].count) return;
    u8 *const was = draw;
    draw = p;
    const Todo *t = later[n].todo;
    TIMED(1, for (u16 i = later[n].count; i; --i, ++t) item(t->item, t->zoom, t->x, t->y););
    later[n].count = 0;
    draw = was;
}

// Page n is about to change: whoever still has to read it as it is does so now. Shapes can show page 0 through themselves.
static void changing(u16 n) {
    for (u16 i = 0; i < 3; ++i) if (i != n && ((later[i].base == 2 && later[i].from == n) || (n == 0 && later[i].count))) finish(i);
}

static void wipe(u8 *p, u32 c) {
    const u16 n = number(p);
    changing(n);
    later[n].count = 0; later[n].base = 1; later[n].fill = c;
}

static void duplicate(const u8 *from, u8 *to) {
    const u16 a = number(from), b = number(to);
    if (a == b) return;
    changing(b);
    if (later[a].base || later[a].count) finish(a);
    later[b].count = 0; later[b].base = 2; later[b].from = a;
}

static void add(u16 which, u16 zoom, s16 x, s16 y) {
    const u16 n = number(draw);
    changing(n);
    if (later[n].count == TODOS) finish(n);
    Todo *t = &later[n].todo[later[n].count++];
    t->item = items[which]; t->zoom = zoom; t->x = x; t->y = y;
}

// --- the screen --------------------------------------------------------------------------------------------------

static void screen_init(void) {
    static const u32 black[8] = {0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111, 0x11111111};
    VDP_setScreenWidth256();
    VDP_setPlaneSize(32, 32, FALSE);
    VDP_setWindowOff();
    const u16 border = TILE(2);
    VDP_loadTileData(black, border, 1, CPU);
    VDP_setBGBAddress(0xF000); VDP_clearPlane(BG_B, TRUE); // nothing on it
    VDP_setAutoInc(2); // the clearing leaves it at 1
    for (u16 b = 0; b < 2; ++b) for (u16 y = 0; y < 32; ++y) {
        *(vu32 *)0xC00004 = VDP_WRITE_VRAM_ADDR((u32)PLANE(b) + y * 64);
        for (u16 x = 0; x < 32; ++x) {
            const u16 c = x - 3, r = y - TOP / 8;
            *(vu16 *)0xC00000 = c < COLS && r < H / 8 ? TILE(b) + c * (H / 8) + r : TILE_ATTR_FULL(PAL1, 0, 0, 0, border);
        }
    }
    PAL_setColor(17, 0);
}

#define REG(n, v) (*(vu16 *)0xC00004 = 0x8000 | (n) << 8 | (v))
static u32 due; // in 300ths of a second: 6 are one of the game's ticks
static inline u32 clock_now(void) { return vtimer * (IS_PAL_SYSTEM ? 6 : 5); }

#define LATE 6                        // 300ths of a second: later than this, a picture is left out
#define MOST 5                        // but no more than so many in a row
static u16 left_out;

static void show(u8 which) {
    if (which == 0xFF) front = WORK; else if (which != 0xFE) front = page_at[which & 3];
    var[0xF7] = 0;
    if (pal_next != 0xFF) { colours = palettes + (pal_next & 31) * 16; pal_next = 0xFF; }
    due += (u16)var[0xFF] * 6;
    const s32 late = clock_now() - due;
    if (late > LATE && left_out < MOST) { ++left_out; return; }
    left_out = 0;
    finish(number(front));
    if (late > 100) due = clock_now(); // too far behind to catch up: do not try
    TIMED(2, while ((s32)(clock_now() - due) < 0) {});
    // The picture is copied while its lines are not on the screen: the border below and above it is switched off for longer.
    // The Z80 is told some lines before, and keeps off the cartridge: it would stand still, and with it the sound.
    // Interrupts stay on until then: with one frame's missed, the clock would lose time.
    TIMED(2, while ((u8)(GET_VCOUNTER - (TOP + H - 4)) > 2) {}); // read once: it can go back to 0 between two readings
    SYS_disableInts();
    Z80_requestBus(TRUE); *Z80(BUSY) = 1; Z80_releaseBus();
    while ((u8)(GET_VCOUNTER - (TOP + H)) > 1) {}
    REG(7, 17); REG(1, 0x34);
    DMA_doDmaFast(DMA_VRAM, front, TILE(hidden) * 32, PAGE_BYTES / 2, 2);
    Z80_requestBus(TRUE); *Z80(BUSY) = 0; Z80_releaseBus();
    REG(2, PLANE(hidden) >> 10);
    hidden ^= 1;
    if (colours) {
        const u16 *p = colours;
        *(vu32 *)0xC00004 = VDP_WRITE_CRAM_ADDR((u32)0);
        for (u16 i = 0; i < 16; ++i) *(vu16 *)0xC00000 = *p++;
    }
    REG(1, 0x74); REG(7, 0);
    SYS_enableInts();
}

// --- the machine ---------------------------------------------------------------------------------------------------

// The Z80 has a program of ours (z80.py): 4 voices, mixed ahead, so that the sound goes on while a picture is copied.
static void sound_init(void) {
    SYS_disableInts();
    Z80_requestBus(TRUE);
    for (u16 i = 0; i < 0x2000; ++i) *Z80(i) = i < Z80_CODE ? z80_code[i] : i >= VOLUMES && i < VOLUMES + 4096 ? z80_volumes[i - VOLUMES] : 0;
    Z80_startReset();
    for (vu16 i = 0; i < 50; ++i) {}
    Z80_releaseBus();
    Z80_endReset();
    SYS_enableInts();
}

static void voice(u16 n, const u8 *data, u16 blocks, u8 again, u8 volume) {
    vu8 *v = Z80(VOICES + n * 16);
    const u32 at = (u32)data;
    SYS_disableInts();
    Z80_requestBus(TRUE);
    v[8] = at; v[9] = 0x80 | (at >> 8 & 0x7F); v[10] = at >> 15; v[11] = blocks; v[12] = blocks >> 8; v[13] = again; v[14] = (VOLUMES >> 8) + volume;
    v[7] = 1;
    Z80_releaseBus();
    SYS_enableInts();
}

static void play(u16 res, u8 note, u8 volume, u8 channel) {
    channel &= 3;
    if (!volume) { voice(channel, silence, 1, 0, 0); return; }
    for (u16 i = 0; i < sizeof kSounds / sizeof *kSounds; ++i)
        if (kSounds[i].res == res && kSounds[i].note == note) {
            volume >>= 2; if (volume > 15) volume = 15;
            voice(channel, kSounds[i].data, kSounds[i].blocks, kSounds[i].loop, volume);
            return;
        }
}

static void quiet(void) { for (u16 i = 0; i < 4; ++i) voice(i, silence, 1, 0, 0); }

static void start_part(u16 n) {
    quiet();
    part = n;
    const u16 i = n == 16009 ? 8 : n - 16000;
    palettes = (const u16 *)kParts[i].pal; code = kParts[i].code;
    var[0xE4] = 20;
    memsetU16(task, 0xFFFF, 64); memsetU16(task_next, 0xFFFF, 64);
    memset(off, 0, 64); memset(off_next, 0, 64);
    task[0] = 0;
}

static u8 *page(u8 n) { return n == 0xFF ? WORK : n == 0xFE ? front : page_at[n & 3]; }

static const u8 *run(const u8 *pc) {
    u16 sp = 0;
    #define B (*pc++)
    #define WORD (pc += 2, (u16)(pc[-2] << 8 | pc[-1]))
    for (;;) {
        const u8 op = B;
        if (op & 0x80) {
            const u16 at = (op & 0x7F) << 8 | *pc; ++pc;
            s16 x = B, y = B;
            if (y > 199) { x += y - 199; y = 199; }
            add(at, 64, x, y);
            continue;
        }
        if (op & 0x40) {
            const u16 at = WORD;
            s16 x = B, y;
            if (!(op & 0x20)) { if (!(op & 0x10)) { x = x << 8 | *pc; ++pc; } else x = var[x]; } else if (op & 0x10) x += 256;
            y = B;
            if (!(op & 8)) { if (!(op & 4)) { y = y << 8 | *pc; ++pc; } else y = var[y]; }
            u16 zoom = 64;
            if ((op & 3) == 1) zoom = var[B]; else if ((op & 3) == 2) zoom = B;
            add(at, zoom, x, y);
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
            const u8 how = B; const s16 b = var[B]; s16 a = B; bool yes = FALSE;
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
        case 0x0D: draw = page(B); break;
        case 0x0E: { u8 *p = page(B); const u32 c = (B & 15) * 0x11111111UL; wipe(p, c); break; }
        case 0x0F: {
            u8 from = B; u8 *to = page(B); const u8 *src;
            if (from >= 0xFE || !((from &= 0xBF) & 0x80)) { src = page(from); duplicate(src, to); break; }
            src = page(from & 3);
            const s16 v = var[0xF9];
            if (src == to || v < -199 || v > 199) break;
            const s16 s = v < 0 ? -scale_y(-v) : scale_y(v);
            if (!s) { duplicate(src, to); break; }
            changing(number(to)); finish(number(src)); finish(number(to));
            const u16 rows = H - (s < 0 ? -s : s);
            for (u16 c = 0; c < COLS; ++c, src += COL_BYTES, to += COL_BYTES) memcpy(to + (s > 0 ? s * 4 : 0), src + (s < 0 ? -s * 4 : 0), rows * 4);
            break;
        }
        case 0x10: { const u8 n = B; COUNT(4); TIMED(3, show(n)); break; }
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

// A tap can be over before a slow picture is done, so what is pressed is gathered in the meantime.
static vu16 tapped;
static void gather(void) { JOY_update(); tapped |= JOY_readJoypad(JOY_1); }

static u16 keys(void) { // right, left, down, up, action
#if defined(BTF_REPLAY)
    static u32 at; static u16 used;
    while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
    return at < kReplayRuns ? (++used, kReplay[at].keys) : 0;
#else
    static u16 before;
    SYS_disableInts();
    u16 j = tapped | JOY_readJoypad(JOY_1);
    tapped = 0;
    SYS_enableInts();
    if (j & ~before & BUTTON_START) { // pause
        do { SYS_doVBlankProcess(); before = j; j = JOY_readJoypad(JOY_1); } while (!(j & ~before & BUTTON_START));
        due = clock_now(); tapped = 0;
    }
    before = j;
    return (j & BUTTON_RIGHT ? 1 : j & BUTTON_LEFT ? 2 : 0) | (j & BUTTON_DOWN ? 4 : 0) | (j & (BUTTON_UP | BUTTON_C) ? 8 : 0) | (j & (BUTTON_A | BUTTON_B) ? 16 : 0);
#endif
}

int main(bool hard) {
    (void)hard;
    screen_init();
    sound_init();
    SYS_setVIntCallback(gather);
    memset(var, 0, sizeof var);
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    pal_next = 0xFF; draw = front = WORK;
    part_next = 16001;
    due = clock_now();
    for (;;) {
        if (part_next) { start_part(part_next); part_next = 0; }
        for (u16 i = 0; i < 64; ++i) {
            off[i] = off_next[i];
            const u16 n = task_next[i];
            if (n != 0xFFFF) { task[i] = n == 0xFFFE ? 0xFFFF : n; task_next[i] = 0xFFFF; }
        }
        COUNT(5);
        const u16 k = keys();
        const s16 ud = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFB] = var[0xE5] = ud;
        var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0;
        var[0xFD] = k & 15;
        var[0xFA] = k & 16 ? 1 : 0;
        var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (u16 i = 0; i < 64 && !stopped; ++i) if (!off[i] && task[i] != 0xFFFF) {
            const u8 *pc = run(code + task[i]);
            task[i] = pc ? pc - code : 0xFFFF;
        }
        if (stopped) { left_out = MOST; show(0xFE); }
        if (stopped) for (;;) SYS_doVBlankProcess();
    }
    return 0;
}
