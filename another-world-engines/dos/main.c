// Beyond the Fissure for DOS: the game's own bytecode, run and drawn by a PC of the time, from a 286 with an EGA card on.
//
// The engine is the one we made for the Mega Drive (../megadrive/main.c). The pages are in the card's memory, where eight pixels
// are a byte and the card fills, copies and shows by itself. It shows 320x200 in the 16 colours chosen for EGA, 320x175 in 16
// of its 64 where the monitor can (the timing of its text modes, which is the only one with 64), and our own colours on VGA.
//
// Built with RAM it is for a CGA card, which has room for one picture of four colours: the pages are in the PC's own memory, in
// all 16 colours, and on the way to the card each becomes a pattern of dots (tools/cga_palettes.py). Only lines that changed go.
// Built with TEXT as well, the pages become coloured text instead, 80 characters by 50, 43 or 25 (tools/text_palettes.py).
#include <conio.h>
#include <dos.h>
#include <fcntl.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32; typedef signed char s8; typedef short s16; typedef long s32;
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif
#define W 320
#if defined(RAM)
#define ROW 160
#else
#define ROW 40
#endif

extern s32 t_a, t_b, t_da, t_db; extern u16 t_h, t_row, t_seg, t_back;
extern u16 m_off, m_seg, m_to, m_n, m_frac, s_at; extern u32 m_step; extern s8 m_volume; extern volatile u8 s_busy;
extern void fill(void), see_through(void), mix_run(void), copy_bytes(u16 from_seg, u16 to_seg, u16 from, u16 to, u16 n);
extern void __interrupt __far speaker_tick(void);
#pragma aux copy_bytes __parm [__ax] [__dx] [__bx] [__cx] [__si] __modify [__ax __bx __cx __si]

// a signed times an unsigned number, all 32 bits; and what a size is at a zoom, 64 being as it is
extern s32 times(s16 a, u16 b);
#pragma aux times = "mov cx, ax" "mul bx" "or cx, cx" "jns ok" "sub dx, bx" "ok:" __parm [__ax] [__bx] __value [__dx __ax] __modify [__cx]
extern u16 zoomed(u16 a, u16 zoom);
#pragma aux zoomed = "mul dx" "shl ax, 1" "rcl dx, 1" "shl ax, 1" "rcl dx, 1" "mov al, ah" "mov ah, dl" __parm [__ax] [__dx] __value [__ax] __modify [__dx]

static enum { EGA, EGA64, VGA, CGA } card;
#if defined(RAM)
#define H 200
#define page_bytes 32000u
extern u8 t_colour[2], p_all, dots[4][256]; extern u16 p_new, p_old;
extern void ram_fill(void), ram_light(void), ram_back(void), to_cga(void);
#else
static u16 H = 200, page_bytes = 8000, triple;
static u16 before;                    // the page that may still be on the screen
static u32 flipped;
static s16 kY[3072];                  // lines, when there are 175
#endif
static u16 seg_of[3];                 // where the game's pages are: 0 the background, 1 where it draws, 2 another background
static u16 shown;                     // the page on the screen
static u16 kInverse[1024];

static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static u16 code_seg, bank_seg[2];     // the scenes' shapes and the actors'
static u16 part_next;
static u8 drawn, bank, stopped, pal_next;
#if defined(TEXT)
static struct { u8 edge[256]; struct { u16 fill[16]; u8 solid[16]; } text[32]; } palettes; // fill: a character and its colours
#elif defined(RAM)
static struct { struct { u8 set, ground, dots[16]; } cga[32]; } palettes; // dots: top left, top right, bottom left, bottom right
#else
static struct { u8 ega[32][16], ega64[32][16]; u16 vga[32][16]; } palettes;
#endif
volatile u32 ticks;                   // 200 a second

// --- drawing ---------------------------------------------------------------------------------------------------------

#if defined(RAM)
static u16 brush;
static void colour_of(u16 c) { brush = c; t_colour[0] = t_colour[1] = c * 17; }
static void fill_page(u16 seg, u16 c) { _fmemset(MK_FP(seg, 0), c * 17, page_bytes); }
static void copy_part(u16 from, u16 to, u16 at, u16 to_at, u16 n) { _fmemcpy(MK_FP(to, to_at), MK_FP(from, at), n); }
static void lines(void) { if (brush < 16) ram_fill(); else if (brush == 16) ram_light(); else ram_back(); }
#else
static u16 brush;                     // the colour that is set: 16 lightens what is there, 17 and more shows page 0 through

static void colour_of(u16 c) {
    if (c == brush) return;
    if (brush == 16) outpw(0x3C4, 0x0F02);
    if (brush > 16) outpw(0x3CE, 0x0F01);
    if (c < 16) outpw(0x3CE, c << 8);
    else if (c == 16) { outpw(0x3C4, 0x0802); outpw(0x3CE, 0x0F00); }
    else outpw(0x3CE, 0x0001);
    brush = c;
    outp(0x3CE, 8);
}

static void fill_page(u16 seg, u16 c) {
    colour_of(c);
    _fmemset(MK_FP(seg, 0), 0, page_bytes); // what is written does not matter: the card puts the colour there
}

static void copy_part(u16 from, u16 to, u16 at, u16 to_at, u16 n) {
    if (brush == 16) colour_of(0);
    outpw(0x3CE, 0x0105);
    copy_bytes(from, to, at, to_at, n);
    outpw(0x3CE, 0x0005);
    outp(0x3CE, 8);
}

static void lines(void) { if (brush > 16) { see_through(); outp(0x3CE, 8); } else fill(); }
#endif

static void line(s16 x1, s16 x2, s16 y, u16 colour) {
    if (x1 > x2 || x2 < 0 || x1 >= W || (u16)y >= H) return;
    colour_of(colour);
    t_a = (s32)x1 << 16; t_b = (s32)x2 << 16; t_da = t_db = 0; t_h = 1; t_row = y * ROW;
    lines();
}

#if defined(RAM)
#define down(y) (y)
#else
static s16 down(s16 y) { return H == 200 ? y : kY[(y < -1024 ? -1024 : y > 2047 ? 2047 : y) + 1024]; }
#endif

static void polygon(const u8 __far *d, u16 colour, u16 zoom, s16 px, s16 py) {
    static s16 xs[52], ys[52];
    s16 bw, bh, n, ox, oy, half, i, at, left;
    const s16 *l, *r, *y;
    if (zoom == 64) { bw = d[0]; bh = d[1]; } else { bw = zoomed(d[0], zoom); bh = zoomed(d[1], zoom); }
    n = d[2]; d += 3;
    ox = px - (bw >> 1); oy = py - (bh >> 1);
    if (ox > 319 || ox + bw < 0 || oy > 199 || oy + bh < 0 || n < 4 || n > 50) return;
    if (bw == 0 && bh == 1 && n == 4) { line(ox, ox, down(oy), colour); return; }
    half = n >> 1;
    if (zoom == 64) {
        for (i = 0; i < half; ++i, d += 2) { xs[i] = ox + d[0]; ys[i] = oy + d[1]; }
        for (; i < n; ++i, d += 2) xs[i] = ox + d[0]; // the other side has its corners on the same lines
    } else {
        for (i = 0; i < half; ++i, d += 2) { xs[i] = ox + zoomed(d[0], zoom); ys[i] = oy + zoomed(d[1], zoom); }
        for (; i < n; ++i, d += 2) xs[i] = ox + zoomed(d[0], zoom);
    }
    if (H != 200) for (i = 0; i < half; ++i) ys[i] = down(ys[i]);
    at = ys[0];
    if (ys[half - 1] == at) { // too low to have a line of its own left at this size: give it one
        s16 lo = xs[0], hi = xs[0];
        for (i = 1; i < n; ++i) { if (xs[i] < lo) lo = xs[i]; if (xs[i] > hi) hi = xs[i]; }
        line(lo, hi, at, colour);
        return;
    }
    colour_of(colour);
    l = xs + n - 1; r = xs; y = ys;
    for (left = half - 1; left; --left, ++y, ++r, --l) {
        s16 h = y[1] - y[0]; u16 inv;
        if (h <= 0) continue;
        inv = h == 1 ? 0 : kInverse[h];
        t_a = ((s32)l[0] << 16) | 0x7FFF; t_b = ((s32)r[0] << 16) | 0x8000;
        t_da = times(l[-1] - l[0], inv); t_db = times(r[1] - r[0], inv);
        if (at < 0) {
            const s16 skip = -at < h ? -at : h;
            t_a += t_da * skip; t_b += t_db * skip; h -= skip; at += skip;
        }
        if (at + h > (s16)H) h = H - at;
        if (h <= 0) { if (at >= (s16)H) return; continue; }
        t_h = h; t_row = at * ROW;
        lines();
        at += h;
        if (at >= (s16)H) return;
    }
}

static void shape(u16 at, u16 colour, u16 zoom, s16 x, s16 y) {
    const u8 __far *d = MK_FP(bank_seg[bank], at);
    const u8 kind = *d++;
    s16 left;
    if (kind >= 0xC0) { polygon(d, colour & 0x80 ? kind & 0x3F : colour, zoom, x, y); return; }
    if ((kind & 0x3F) != 2) return;
    if (zoom == 64) { x -= d[0]; y -= d[1]; } else { x -= zoomed(d[0], zoom); y -= zoomed(d[1], zoom); }
    left = d[2]; d += 3;
    for (; left >= 0; --left) {
        const u16 to = d[0] << 8 | d[1];
        s16 cx, cy; u16 c = 0xFF;
        if (zoom == 64) { cx = x + d[2]; cy = y + d[3]; } else { cx = x + zoomed(d[2], zoom); cy = y + zoomed(d[3], zoom); }
        d += 4;
        if (to & 0x8000) { c = d[0] & 0x7F; d += 2; }
        shape(to << 1, c, zoom, cx, cy);
    }
}

// --- drawing later, or not at all: see the Mega Drive's ----------------------------------------------------------------

typedef struct { u16 at; s16 x, y; u16 zoom; u8 bank; } Todo;
#define TODOS 255
static struct { u16 count; u8 base, from, fill; Todo todo[TODOS]; } later[3]; // base: 0 nothing, 1 fill, 2 copy page `from`

static void finish(u16 n) {
    const Todo *t = later[n].todo; u16 i;
    if (n && later[n].count && (later[0].base || later[0].count)) finish(0); // the shapes may show page 0 through themselves
    if (later[n].base == 1) fill_page(seg_of[n], later[n].fill);
    else if (later[n].base == 2) copy_part(seg_of[later[n].from], seg_of[n], 0, 0, page_bytes);
    later[n].base = 0;
    t_seg = seg_of[n]; t_back = seg_of[0];
    for (i = later[n].count; i; --i, ++t) { bank = t->bank; shape(t->at, 0xFF, t->zoom, t->x, t->y); }
    later[n].count = 0;
}

// Page n is about to change: whoever still has to read it as it is does so now.
static void changing(u16 n) {
    u16 i;
    for (i = 0; i < 3; ++i) if (i != n && ((later[i].base == 2 && later[i].from == n) || (n == 0 && later[i].count))) finish(i);
}

static void wipe(u16 n, u8 c) { changing(n); later[n].count = 0; later[n].base = 1; later[n].fill = c; }

static void duplicate(u16 a, u16 b) {
    if (a == b) return;
    changing(b);
    if (later[a].base || later[a].count) finish(a);
    later[b].count = 0; later[b].base = 2; later[b].from = a;
}

static void add(u8 which, u16 at, u16 zoom, s16 x, s16 y) {
    Todo *t;
    changing(drawn);
    if (later[drawn].count == TODOS) finish(drawn);
    t = &later[drawn].todo[later[drawn].count++];
    t->bank = which; t->at = at; t->zoom = zoom; t->x = x; t->y = y;
}

// --- sound: four voices mixed for a Sound Blaster, or for the PC's speaker -----------------------------------------------

#define HALF 256
static struct { u16 res; u8 note, pad; u16 rate, pad2; u32 at, size, again; } sounds[40];
static u16 sound_count, sound_seg, out_rate = 10000;
static struct { u32 at, end, again; u32 step; u16 frac; s8 volume; volatile u8 on; } voice[4];
static s16 sums[HALF];
u8 ring[HALF * 2];                    // for the speaker
static u8 dma_room[HALF * 4], *dma;
static u16 sb_port, sb_irq, sb_dma, sb_auto;
static enum { NONE, SPEAKER, BLASTER } device;
static u8 half, quiet_now, pulse[256];

static void mix(void) {
    u16 v;
    memset(sums, 0, sizeof sums);
    for (v = 0; v < 4; ++v) {
        u16 left = HALF;
        if (!voice[v].on || quiet_now) continue;
        m_to = (u16)sums; m_volume = voice[v].volume; m_step = voice[v].step; m_frac = voice[v].frac;
        while (left) {
            const u32 rest = voice[v].end - voice[v].at;
            const u16 wide = (u16)(voice[v].step >> 16) + 1;
            u16 n = left, was;
            if (rest < (u32)left * wide) { n = (u16)rest / wide; if (!n) n = 1; }
            m_seg = sound_seg + (u16)(voice[v].at >> 4); m_off = was = (u16)voice[v].at & 15; m_n = n;
            mix_run();
            voice[v].at += m_off - was; m_to += n * 2; left -= n;
            if (voice[v].at >= voice[v].end) { if (!voice[v].again) { voice[v].on = 0; break; } voice[v].at -= voice[v].again; }
        }
        voice[v].frac = m_frac;
    }
}

void more(void) {                     // the speaker's: the half that was just played, filled again
    u16 i; u8 *to = ring + (s_at & HALF ? 0 : HALF);
    mix();
    for (i = 0; i < HALF; ++i) { s16 s = sums[i] >> 7; to[i] = pulse[(u8)((s > 127 ? 127 : s < -128 ? -128 : s) + 128)]; }
}

static void blaster(u8 v) { u16 n = 60000; while (inp(sb_port + 12) & 0x80 && --n) {} outp(sb_port + 12, v); }

static void __interrupt __far blaster_tick(void) {
    static u8 busy; u16 i; u8 *to;
    inp(sb_port + 14);
    if (!sb_auto) { blaster(0x14); blaster((HALF - 1) & 255); blaster((HALF - 1) >> 8); }
    half ^= 1;
    if (sb_irq > 7) outp(0xA0, 0x20);
    outp(0x20, 0x20);
    if (busy) return;
    busy = 1; to = dma + (half ? 0 : HALF);
    _enable();
    mix();
    for (i = 0; i < HALF; ++i) { s16 s = sums[i] >> 7; to[i] = (u8)((s > 127 ? 127 : s < -128 ? -128 : s) + 128); }
    _disable();
    busy = 0;
}

static void __interrupt __far timer_tick(void) { ++ticks; outp(0x20, 0x20); }

static volatile u8 down_now[128], tapped[128];
static void __interrupt __far key_tick(void) {
    const u8 k = inp(0x60), a = inp(0x61);
    outp(0x61, a | 0x80); outp(0x61, a);
    if (k < 0x80) down_now[k] = tapped[k] = 1; else if (k != 0xE0 && k != 0xE1) down_now[k & 127] = 0;
    outp(0x20, 0x20);
}

static void (__interrupt __far *old_timer)(), (__interrupt __far *old_key)(), (__interrupt __far *old_sound)();
static u16 sb_vector, old_mask, old_mask2;

static void rate(u16 n) { outp(0x43, 0x36); outp(0x40, n & 255); outp(0x40, n >> 8); }

static u16 find_blaster(void) {       // from the BLASTER variable that its driver sets
    const char *s = getenv("BLASTER"); u16 n; u8 lo, hi;
    static const u8 page_port[4] = {0x87, 0x83, 0x81, 0x82};
    u32 where;
    if (!s) return 0;
    for (; *s; ++s) {
        if ((*s | 32) == 'a') sb_port = (u16)strtoul(s + 1, 0, 16);
        else if ((*s | 32) == 'i') sb_irq = atoi(s + 1);
        else if ((*s | 32) == 'd') sb_dma = atoi(s + 1);
        while (s[1] && *s != ' ') ++s;
    }
    if (!sb_port || sb_irq < 2 || sb_irq > 15 || sb_dma > 3 || sb_dma == 2) return 0;
    outp(sb_port + 6, 1); for (n = 0; n < 200; ++n) inp(sb_port + 6); outp(sb_port + 6, 0);
    for (n = 0; n < 2000 && !(inp(sb_port + 14) & 0x80); ++n) {}
    if (n == 2000 || inp(sb_port + 10) != 0xAA) return 0;
    blaster(0xE1);
    for (n = 0; n < 2000 && !(inp(sb_port + 14) & 0x80); ++n) {}
    hi = inp(sb_port + 10); for (n = 0; n < 200; ++n) inp(sb_port + 14);
    lo = inp(sb_port + 10); (void)lo; sb_auto = hi >= 2;
    dma = dma_room; where = ((u32)FP_SEG((void __far *)dma) << 4) + (u16)dma;
    if ((where ^ (where + HALF * 2 - 1)) >> 16) { dma += HALF * 2; where += HALF * 2; } // it cannot cross 64 KB
    memset(dma, 128, HALF * 2);
    old_mask = inp(0x21); old_mask2 = inp(0xA1);
    sb_vector = sb_irq < 8 ? 8 + sb_irq : 0x68 + sb_irq;
    old_sound = _dos_getvect(sb_vector); _dos_setvect(sb_vector, blaster_tick);
    if (sb_irq < 8) outp(0x21, old_mask & ~(1 << sb_irq)); else { outp(0xA1, old_mask2 & ~(1 << (sb_irq - 8))); outp(0x21, old_mask & ~4); }
    outp(10, 4 | sb_dma); outp(12, 0); outp(11, 0x58 | sb_dma);
    outp(sb_dma * 2, where & 255); outp(sb_dma * 2, where >> 8 & 255); outp(page_port[sb_dma], where >> 16);
    outp(sb_dma * 2 + 1, (HALF * 2 - 1) & 255); outp(sb_dma * 2 + 1, (HALF * 2 - 1) >> 8); outp(10, sb_dma);
    blaster(0xD1); blaster(0x40); blaster(156); // 10000 a second
    if (sb_auto) { blaster(0x48); blaster((HALF - 1) & 255); blaster((HALF - 1) >> 8); blaster(0x1C); }
    else { blaster(0x14); blaster((HALF - 1) & 255); blaster((HALF - 1) >> 8); }
    return 1;
}

static void quiet(void) { u16 i; for (i = 0; i < 4; ++i) voice[i].on = 0; }

static void play(u16 res, u8 note, u8 volume, u8 channel) {
    u16 i;
    channel &= 3; voice[channel].on = 0;
    if (!volume || device == NONE) return;
    for (i = 0; i < sound_count; ++i) if (sounds[i].res == res && sounds[i].note == note) {
        _disable();
        voice[channel].at = sounds[i].at; voice[channel].end = sounds[i].at + sounds[i].size; voice[channel].again = sounds[i].again;
        voice[channel].step = ((u32)sounds[i].rate << 16) / out_rate; voice[channel].frac = 0;
        voice[channel].volume = volume > 63 ? 63 : volume; voice[channel].on = 1;
        _enable();
        return;
    }
}

// --- the machine: taking it, and giving it back as it was ------------------------------------------------------------------

static u8 running;
static u16 room_seg, room;            // all the memory there is, in 16 bytes

static void leave(const char *why) {
    if (running) {
        union REGS r; u32 __far *clock = MK_FP(0x40, 0x6C);
        _disable(); rate(0); _dos_setvect(8, old_timer); _dos_setvect(9, old_key); _enable();
        *clock += ticks * 91 / 1000;  // DOS's own clock stood still
        outp(0x61, inp(0x61) & ~3);
        if (device == BLASTER) {
            blaster(0xD0); if (sb_auto) blaster(0xDA); blaster(0xD3); outp(10, 4 | sb_dma);
            outp(sb_port + 6, 1); delay(1); outp(sb_port + 6, 0);
            outp(0x21, old_mask); outp(0xA1, old_mask2); _dos_setvect(sb_vector, old_sound);
        }
        r.x.ax = 3; int86(0x10, &r, &r);
    }
    while (*why) { bdos(2, *why, 0); ++why; }
    exit(running ? 0 : 1);
}

#if defined(TEXT)

static u16 rows, line_of[50], step;   // the first line of every row in the page, and how far apart the four are that are looked at
static u16 made, screen, screen_bytes; // the segment where the text is made, and which of the card's four screens is next
static u8 colours_now;

static void set_colours(u16 n) { colours_now = (u8)n; p_all = 1; }

static u16 cell(const u16 *w) {       // four lines of four pixels in more than one colour
    static u8 n[16]; u16 i, a = 0, d = 0, m = 0, bits = 0; u8 f, b; const u8 *p = (const u8 *)w;
    const u16 *fill = palettes.text[colours_now].fill; const u8 *solid = palettes.text[colours_now].solid;
    memset(n, 0, 16);
    for (i = 0; i < 8; ++i) { ++n[p[i] >> 4]; ++n[p[i] & 15]; }
    for (i = 1; i < 16; ++i) if (n[i] > n[a]) a = i;
    if (n[a] >= 14) return fill[a];
    n[a] = 0;
    for (i = 1; i < 16; ++i) if (n[i] > n[d]) d = i;
    for (i = 0; i < 8; ++i) if (p[i] != a * 17) { m |= 1 << i; ++bits; }
    f = solid[d]; b = solid[a];
    if (f == b) { f = fill[d] >> 8 & 15; if (f == b) f = fill[d] >> 12; }
    if (bits > 4) { m ^= 255; i = f; f = b; b = (u8)i; }
    return (u16)(b << 12) | (u16)(f << 8) | palettes.edge[m];
}

static void to_text(void) {
    u16 r, c, i, w[4]; const u16 *fill = palettes.text[colours_now].fill;
    for (r = 0; r < rows; ++r) {
        const u16 __far *from = MK_FP(p_new, line_of[r] * ROW); u16 __far *to = MK_FP(made, r * 160);
        const u16 next = step * (ROW / 2);
        if (!p_all) {
            for (i = 0; i < 4; ++i) { const u16 at = (line_of[r] + i * step) * ROW; if (_fmemcmp(MK_FP(p_new, at), MK_FP(p_old, at), ROW)) break; }
            if (i == 4) continue;
        }
        for (c = 80; c; --c, ++from, ++to) {
            const u16 a = from[0]; const u8 one = (u8)a & 15;
            if (a == one * 0x1111 && from[next] == a && from[next * 2] == a && from[next * 3] == a) { *to = fill[one]; continue; }
            w[0] = a; w[1] = from[next]; w[2] = from[next * 2]; w[3] = from[next * 3];
            *to = cell(w);
        }
    }
    _fmemcpy(MK_FP(0xB800, screen * screen_bytes), MK_FP(made, 0), rows * 160); // whole, and out of sight
    outp(0x3D4, 12); outp(0x3D5, screen * (screen_bytes >> 9)); // seen from the next picture of the monitor on; the low half is always 0
    screen = (screen + 1) & 3;
}
#define to_cga to_text

#elif defined(RAM)

static void set_colours(u16 n) {
    static const u8 mode[6] = {0x0A, 0x0A, 0x0E, 0x0A, 0x0A, 0x0E}, select[6] = {0, 0x20, 0x20, 0x10, 0x30, 0x30};
    static const u8 three[6][3] = {{2, 4, 6}, {3, 5, 7}, {3, 4, 7}, {10, 12, 14}, {11, 13, 15}, {11, 12, 15}};
    const u8 *d = palettes.cga[n].dots, set = palettes.cga[n].set, ground = palettes.cga[n].ground; u16 i;
    for (i = 0; i < 256; ++i) {
        const u8 a = d[i >> 4], b = d[i & 15];
        const u8 top = (a >> 4 & 12) | (b >> 4 & 3), low = (a & 12) | (b & 3);
        dots[0][i] = top << 4; dots[1][i] = top; dots[2][i] = low << 4; dots[3][i] = low;
    }
    if (card == CGA) { outp(0x3D8, mode[set]); outp(0x3D9, ground | select[set]); }
    else {                            // the newer cards do not know its sets, but they can show any colours
        _disable(); inp(0x3DA);
        for (i = 0; i < 4; ++i) { const u8 c = i ? three[set][i - 1] : ground; outp(0x3C0, i); outp(0x3C0, (c & 7) | (c & 8) << 1); }
        outp(0x3C0, 0x20); _enable();
    }
    p_all = 1;
}

#endif
#if defined(RAM)

static void start_card(int want) {
    union REGS r; u16 i;
    (void)want;
    r.h.ah = 0x0F; int86(0x10, &r, &r);
    if (r.h.al == 7) leave("This needs a CGA card, or a later one that shows colours.\r\n");
    r.h.ah = 0x12; r.h.bl = 0x10; int86(0x10, &r, &r);
    card = r.h.bl == 0x10 ? CGA : EGA;
#if defined(TEXT)
    r.x.ax = 3; int86(0x10, &r, &r);
    rows = 25;
    if (card == CGA) outp(0x3D8, 9);  // no blinking: 16 colours behind the characters too
    else {
        r.x.ax = 0x1112; r.x.bx = 0; int86(0x10, &r, &r); // the small characters
        r.x.ax = 0x1003; r.x.bx = 0; int86(0x10, &r, &r);
        rows = *(u8 __far *)MK_FP(0x40, 0x84) + 1; if (rows > 50) rows = 50;
    }
    r.h.ah = 1; r.x.cx = 0x2000; int86(0x10, &r, &r); // no cursor
    step = rows == 25 ? 2 : 1;
    for (i = 0; i < rows; ++i) line_of[i] = i * 200 / rows;
    screen_bytes = rows == 25 ? 4096 : 8192; screen = 1; // a CGA card has 16 KB
    if (room < 8512) leave("There is too little memory free below 640 KB.\r\n");
    made = room_seg; room_seg += 512; room -= 512;
    outp(0x3D4, 13); outp(0x3D5, 0);
#else
    r.x.ax = 4; int86(0x10, &r, &r);
#endif
    if (room < 8000) leave("There is too little memory free below 640 KB.\r\n");
    for (i = 0; i < 4; ++i) { (i < 3 ? seg_of : &shown)[i % 3] = room_seg; fill_page(room_seg, 0); room_seg += 2000; room -= 2000; }
    p_all = 1;
}

#else

static void retrace(void) { while (inp(0x3DA) & 8) {} while (!(inp(0x3DA) & 8)) {} }

static void set_colours(u16 n) {      // while the beam is on its way back
    u16 i;
    _disable();
    if (card == VGA) {
        outp(0x3C8, 0);
        for (i = 0; i < 16; ++i) { const u16 c = palettes.vga[n][i]; outp(0x3C9, (c >> 8 & 15) * 17 >> 2); outp(0x3C9, (c >> 4 & 15) * 17 >> 2); outp(0x3C9, (c & 15) * 17 >> 2); }
    } else {
        const u8 *c = card == EGA ? palettes.ega[n] : palettes.ega64[n];
        inp(0x3DA);
        for (i = 0; i < 16; ++i) { outp(0x3C0, i); outp(0x3C0, card == EGA ? (c[i] & 7) | (c[i] & 8) << 1 : c[i]); }
        outp(0x3C0, 0x20);
    }
    _enable();
}

static void start_card(int want) {
    union REGS r; u16 i, kb;
    r.x.ax = 0x1A00; int86(0x10, &r, &r);
    if (r.h.al == 0x1A && (r.h.bl == 7 || r.h.bl == 8)) { card = VGA; kb = 3; if (want >= 0) card = want; if (card == EGA64) card = EGA; }
    else {
        r.h.ah = 0x12; r.h.bl = 0x10; int86(0x10, &r, &r);
        if (r.h.bl == 0x10) leave("This needs an EGA or a VGA card.\r\n");
        kb = r.h.bl; i = r.h.cl & 15;
        if (r.h.bh || kb < 1) leave("The EGA card needs a colour monitor and 128 KB of its own.\r\n");
        card = i == 3 || i == 9 ? EGA64 : EGA; // how the card's switches are set: for the better monitor, or not
        if (want == EGA) card = EGA; else if (want == EGA64) card = EGA64;
    }
    triple = kb >= 2;
    r.x.ax = 0x0D; int86(0x10, &r, &r);
    if (card == EGA64) {              // the timing of the 350 lines of its text modes, each of ours twice: only then it has 64 colours
        static const u8 crtc[0x17] = {0x2D, 0x27, 0x2B, 0x2D, 0x28, 0x6D, 0x6C, 0x1F, 0, 0x01, 0x20, 0, 0, 0, 0, 0, 0x5E, 0x2B, 0x5D, 0x14, 0, 0x5E, 0x0A};
        H = 175; page_bytes = 7000;
        _disable(); outpw(0x3C4, 0x0100); outp(0x3C2, 0xA7); outpw(0x3C4, 0x0300); _enable();
        outp(0x3D4, 0x11); outp(0x3D5, 0x2B);
        for (i = 0; i < sizeof crtc; ++i) { outp(0x3D4, i); outp(0x3D5, crtc[i]); }
        for (i = 0; i < 3072; ++i) { const s32 y = ((s32)i - 1024) * 350 + 200; kY[i] = (s16)(y >= 0 ? y / 400 : -((399 - y) / 400)); }
    }
    if (card == VGA) { inp(0x3DA); for (i = 0; i < 16; ++i) { outp(0x3C0, i); outp(0x3C0, i); } outp(0x3C0, 0x20); }
    outpw(0x3CE, 0x0F01); outpw(0x3CE, 0xFF08); outpw(0x3CE, 0x0005); outpw(0x3CE, 0x0003); outpw(0x3C4, 0x0F02); outpw(0x3CE, 0); outp(0x3CE, 8);
    brush = 0;
    seg_of[0] = 0xA000; seg_of[2] = 0xA200; seg_of[1] = 0xA400; shown = before = 0xA600;
    for (i = 0; i < 5u - !triple; ++i) fill_page(0xA000 + i * 0x200, 0);
    outpw(0x3D4, 0x600C); outpw(0x3D4, 0x000D);
}

#endif

static void start(int want_card, int want_sound) {
    u16 i;
    for (i = 2; i < 1024; ++i) kInverse[i] = (u16)(65536L / i);
    kInverse[0] = kInverse[1] = 65535;
    start_card(want_card);
    running = 1;
    old_timer = _dos_getvect(8); old_key = _dos_getvect(9);
    device = want_sound;
    if (device == BLASTER && !find_blaster()) device = SPEAKER;
    _disable();
    if (device == SPEAKER) {
        for (i = 0; i < 256; ++i) { s16 v = (s16)i - 128; v += v >> 1; v = v < -118 / 2 * 2 ? -118 : v > 118 ? 118 : v; pulse[i] = (u8)(1 + (v + 118) * 117L / 236); } // 1 to 118 of 120
        memset(ring, 59, sizeof ring);
        out_rate = 9943;
        outp(0x43, 0xB0); outp(0x42, 1); outp(0x42, 0); outp(0x43, 0x90); outp(0x61, inp(0x61) | 3);
        _dos_setvect(8, speaker_tick); rate(120);
    } else { _dos_setvect(8, timer_tick); rate(5966); }
    _dos_setvect(9, key_tick);
    _enable();
}

// --- the screen --------------------------------------------------------------------------------------------------------

static u32 due;
#define LATE 4                        // in 200ths of a second: later than this, a picture is left out
#define MOST 5                        // but no more than so many in a row
static u16 left_out;

#if defined(RAM)

static void show(u8 which) {
    var[0xF7] = 0;
    due += (u32)(u16)var[0xFF] * 4;
    if ((s32)(ticks - due) > LATE && left_out < MOST) { ++left_out; return; } // new colours wait for a picture that is shown
    left_out = 0;
    finish(which == 0 ? 0 : which == 3 ? 2 : 1);
    if ((s32)(ticks - due) > 60) due = ticks;
    while ((s32)(ticks - due) < 0) {}
    if (which == 0 || which == 3) copy_part(seg_of[which ? 2 : 0], seg_of[1], 0, 0, page_bytes);
    if (pal_next != 0xFF) { set_colours(pal_next & 31); pal_next = 0xFF; }
    p_new = seg_of[1]; p_old = shown;
    to_cga();
    p_all = 0; seg_of[1] = shown; shown = p_new;
}

#else

static void show(u8 which) {
    s32 late; u16 next = pal_next;
    var[0xF7] = 0;
    due += (u32)(u16)var[0xFF] * 4;
    late = ticks - due;
    if (late > LATE && left_out < MOST) {
        ++left_out;
        if (next != 0xFF) { retrace(); set_colours(next & 31); pal_next = 0xFF; }
        return;
    }
    left_out = 0;
    finish(which == 0 ? 0 : which == 3 ? 2 : 1);
    if (late > 60) due = ticks;       // too far behind to catch up: do not try
    while ((s32)(ticks - due) < 0) {}
    if (triple) while (ticks - flipped < 4) {} // the last picture has to be up before the one after it
    if (which == 0 || which == 3) {   // a background itself: put it where pictures are shown from
        copy_part(seg_of[which ? 2 : 0], seg_of[1], 0, 0, page_bytes);
    }
    _disable(); outp(0x3D4, 12); outp(0x3D5, (seg_of[1] - 0xA000) >> 4); _enable(); // the pages lie so that one write is enough
    outp(0x3CE, 8);
    before = shown; shown = seg_of[1]; flipped = ticks;
    if (triple) seg_of[1] = 0xA400 + 0xA600 + 0xA800 - before - shown; else seg_of[1] = before;
    if (next != 0xFF) { retrace(); set_colours(next & 31); pal_next = 0xFF; }
    else if (!triple) retrace();
}

#endif

// --- the game ----------------------------------------------------------------------------------------------------------

static void take(int f, u16 seg, u32 n) {
    while (n) {
        const u16 want = n > 32768 ? 32768 : (u16)n; unsigned got;
        if (_dos_read(f, MK_FP(seg, 0), want, &got) || got != want) leave("A file of the game is cut short.\r\n");
        seg += want >> 4; n -= want;
    }
}

static void load(u16 n) {
    static char name[] = "PART0.DAT"; int f; unsigned got; u16 seg = room_seg;
    static struct { u16 code, shapes, actors, sounds; u32 sound; } h; // in 16 bytes, the sounds' in bytes
    name[4] = '0' + n;
    if (_dos_open(name, O_RDONLY, &f)) leave("The PART files have to be in the same folder, and it the current one.\r\n");
    _dos_read(f, (void __far *)&h, sizeof h, &got);
    if (h.code + h.shapes + h.actors + (u16)((h.sound + 15) >> 4) > room) {
        if (h.code + h.shapes + h.actors > room) leave("There is too little memory free below 640 KB.\r\n");
        device = NONE;                // the game itself fits: play it without sound
    }
    _dos_read(f, (void __far *)&palettes, sizeof palettes, &got);
    _dos_read(f, (void __far *)sounds, sizeof *sounds * h.sounds, &got); sound_count = h.sounds;
    code_seg = seg; take(f, seg, (u32)h.code << 4); seg += h.code;
    bank_seg[0] = seg; take(f, seg, (u32)h.shapes << 4); seg += h.shapes;
    bank_seg[1] = seg; take(f, seg, (u32)h.actors << 4); seg += h.actors;
    sound_seg = seg; if (device != NONE) take(f, seg, h.sound);
    _dos_close(f);
}

static void start_part(u16 n) {
    static u16 there = 99; u16 i = n == 16009 ? 8 : n - 16000;
    if (i == 0) i = 1;
    quiet();
    if (i != there) { load(i); there = i; due = ticks; }
    var[0xE4] = 20;
    memset(task, 0xFF, sizeof task); memset(task_next, 0xFF, sizeof task_next);
    memset(off, 0, sizeof off); memset(off_next, 0, sizeof off_next);
    task[0] = 0;
}

static u8 page(u8 n) { return n >= 0xFE ? 1 : (n & 3) == 0 ? 0 : (n & 3) == 3 ? 2 : 1; }

static u16 run(u16 at) {              // gives where it goes on, 0xFFFF for nowhere
    u16 sp = 0;
    const u8 __far *pc = MK_FP(code_seg, at);
    #define B (*pc++)
    #define WORD (pc += 2, (u16)(pc[-2] << 8 | pc[-1]))
    #define GO(to) (pc = MK_FP(code_seg, (to)))
    for (;;) {
        const u8 op = B;
        if (op & 0x80) {
            const u16 to = (op << 8 | *pc) << 1; s16 x, y;
            ++pc; x = B; y = B;
            if (y > 199) { x += y - 199; y = 199; }
            add(0, to, 64, x, y);
            continue;
        }
        if (op & 0x40) {
            const u16 to = WORD << 1; s16 x = B, y; u16 zoom = 64; u8 which = 0;
            if (!(op & 0x20)) { if (!(op & 0x10)) { x = x << 8 | *pc; ++pc; } else x = var[x]; } else if (op & 0x10) x += 256;
            y = B;
            if (!(op & 8)) { if (!(op & 4)) { y = y << 8 | *pc; ++pc; } else y = var[y]; }
            if ((op & 3) == 1) zoom = var[B]; else if ((op & 3) == 2) zoom = B; else if ((op & 3) == 3) which = 1;
            add(which, to, zoom, x, y);
            continue;
        }
        switch (op) {
        case 0x00: { s16 *v = &var[B]; *v = WORD; break; }
        case 0x01: { s16 *v = &var[B]; *v = var[B]; break; }
        case 0x02: { s16 *v = &var[B]; *v += var[B]; break; }
        case 0x03: { s16 *v = &var[B]; *v += WORD; break; }
        case 0x04: { const u16 to = WORD; calls[sp++ & 63] = FP_OFF(pc); GO(to); break; }
        case 0x05: GO(calls[--sp & 63]); break;
        case 0x06: return FP_OFF(pc);
        case 0x07: { const u16 to = WORD; GO(to); break; }
        case 0x08: { const u8 t = B; task_next[t & 63] = WORD; break; }
        case 0x09: { s16 *v = &var[B]; const u16 to = WORD; if (--*v) GO(to); break; }
        case 0x0A: {
            const u8 how = B; const s16 b = var[B]; s16 a = B; u8 yes = 0; u16 to;
            if (how & 0x80) a = var[a]; else if (how & 0x40) { a = a << 8 | *pc; ++pc; }
            to = WORD;
            switch (how & 7) {
            case 0: yes = b == a; break;
            case 1: yes = b != a; break;
            case 2: yes = b > a; break;
            case 3: yes = b >= a; break;
            case 4: yes = b < a; break;
            case 5: yes = b <= a; break;
            }
            if (yes) GO(to);
            break;
        }
        case 0x0B: pal_next = B; ++pc; break;
        case 0x0C: {
            u16 a = B; const u16 b = B & 63; const u8 what = B;
            for (; a <= b; ++a) if (what == 2) task_next[a] = 0xFFFE; else if (what < 2) off_next[a] = what;
            break;
        }
        case 0x0D: drawn = page(B); break;
        case 0x0E: { const u8 p = page(B); wipe(p, B & 15); break; }
        case 0x0F: {
            u8 from = B; const u8 to = page(B); s16 s;
            if (from >= 0xFE || !((from &= 0xBF) & 0x80)) { duplicate(page(from), to); break; }
            from = page(from & 3); s = var[0xF9];
            if (from == to || s < -199 || s > 199) break;
            s = s < 0 ? -down(-s) : down(s);
            if (!s) { duplicate(from, to); break; }
            changing(to); finish(from); finish(to);
            if (s < 0) copy_part(seg_of[from], seg_of[to], -s * ROW, 0, page_bytes + s * ROW);
            else copy_part(seg_of[from], seg_of[to], 0, s * ROW, page_bytes - s * ROW);
            break;
        }
        case 0x10: show(B); break;
        case 0x11: return 0xFFFF;
        case 0x12: pc += 5; break;
        case 0x13: { s16 *v = &var[B]; *v -= var[B]; break; }
        case 0x14: { s16 *v = &var[B]; *v &= WORD; break; }
        case 0x15: { s16 *v = &var[B]; *v |= WORD; break; }
        case 0x16: { s16 *v = &var[B]; *v = (u16)*v << (WORD & 15); break; }
        case 0x17: { s16 *v = &var[B]; *v = (u16)*v >> (WORD & 15); break; }
        case 0x18: { const u16 r = WORD; const u8 n = B, v = B, c = B; play(r, n, v, c); break; }
        case 0x19: { const u16 r = WORD; if (!r) quiet(); else if (r >= 16000) part_next = r; break; }
        case 0x1A: pc += 5; break;
        default: stopped = 1; return 0xFFFF;
        }
    }
}

enum { ESC = 0x01, ENTER = 0x1C, CTRL = 0x1D, P = 0x19, SPACE = 0x39, UP = 0x48, LEFT = 0x4B, RIGHT = 0x4D, DOWN = 0x50 };

static u8 held(u8 k) { const u8 r = down_now[k] | tapped[k]; tapped[k] = 0; return r; } // a tap can be over before a slow picture is done

static u16 keys(void) {               // right, left, down, up, action
    if (tapped[ESC]) leave("Beyond the Fissure\r\n");
#if defined(BTF_REPLAY)
    { static u16 at, used;
      while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
      return at < kReplayRuns ? (++used, kReplay[at].keys) : 0; }
#else
    { u8 r, l, u, d, a;
      if (tapped[P]) {                // pause, and the sound with it
          tapped[P] = 0; quiet_now = 1;
          while (!tapped[P] && !tapped[ESC]) {}
          memset((void *)tapped, 0, ESC); tapped[P] = 0; quiet_now = 0; due = ticks;
          if (tapped[ESC]) leave("Beyond the Fissure\r\n");
      }
      r = held(RIGHT); l = held(LEFT); u = held(UP); d = held(DOWN); a = held(SPACE); a |= held(ENTER); a |= held(CTRL);
      return (r ? 1 : l ? 2 : 0) | (d ? 4 : 0) | (u ? 8 : 0) | (a ? 16 : 0); }
#endif
}

#if defined(RAM)
#if defined(TEXT)
#define CARDS "FISSTEXT "
#else
#define CARDS "FISSCGA "
#endif
#define CARD_HELP ""
#else
#define CARDS "FISSURE [/EGA | /EGA64] "
#define CARD_HELP "/EGA      16 colours, for any EGA monitor\r\n/EGA64    16 of 64 colours, only for a monitor made for EGA's 350 lines\r\n"
#endif

int main(int count, char **words) {
    int want_card = -1, want_sound = BLASTER, i;
    for (i = 1; i < count; ++i) {
        const char *w = words[i] + (*words[i] == '/' || *words[i] == '-');
#if defined(RAM)
        if (!stricmp(w, "cga")) want_card = CGA;
#else
        if (!stricmp(w, "ega")) want_card = EGA; else if (!stricmp(w, "ega64")) want_card = EGA64; else if (!stricmp(w, "vga")) want_card = VGA;
#endif
        else if (!stricmp(w, "speaker")) want_sound = SPEAKER; else if (!stricmp(w, "nosound")) want_sound = NONE;
        else leave("Beyond the Fissure\r\n\r\n" CARDS "[/SPEAKER | /NOSOUND]\r\n\r\n" CARD_HELP
                   "/SPEAKER  sound from the PC's own speaker\r\n/NOSOUND  no sound: the fastest\r\n\r\n"
                   "Arrow keys, and Space or Enter to act. P pauses, Esc leaves.\r\n");
    }
    { unsigned most, seg; _dos_allocmem(0xFFFF, &most); if (_dos_allocmem(most, &seg)) leave("There is no memory free.\r\n"); room = most; room_seg = seg; }
    start(want_card, want_sound);
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    pal_next = 0xFF; drawn = 1;
    part_next = 16001;
    due = ticks;
    for (;;) {
        u16 k, i;
        if (part_next) { const u16 n = part_next; part_next = 0; start_part(n); }
        for (i = 0; i < 64; ++i) {
            const u16 n = task_next[i];
            off[i] = off_next[i];
            if (n != 0xFFFF) { task[i] = n == 0xFFFE ? 0xFFFF : n; task_next[i] = 0xFFFF; }
        }
        k = keys();
        var[0xFB] = var[0xE5] = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0;
        var[0xFD] = k & 15;
        var[0xFA] = k & 16 ? 1 : 0;
        var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (i = 0; i < 64 && !stopped; ++i) if (!off[i] && task[i] != 0xFFFF) task[i] = run(task[i]);
        if (stopped) leave("The game's data is damaged.\r\n");
    }
}
