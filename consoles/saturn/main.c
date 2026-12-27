// Beyond the Fissure for the Sega Saturn: the game's own bytecode, run and drawn by its first SH-2.
//
// The engine is the one we made for the Game Boy Advance (../gba/main.c), at the game's own 320x200. The sound chip plays the
// game's recordings out of its own memory by itself. What a part needs is read from the disc when it starts.
#include <yaul.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
typedef volatile u16 vu16; typedef volatile u32 vu32;
#include "data.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif

#define FAST __attribute__((noinline))
#define COUNT_OF(a) (sizeof(a) / sizeof *(a))
#define W 320
#define H 200
#define TOP 12                        // the picture's first line on the screen
#define PAGE_BYTES (W * H)

static u8 store[3][PAGE_BYTES] __attribute__((aligned(16)));
#define BACK store[0]
#define WORK store[1]
#define BACK2 store[2]
static u8 *const page_at[4] = {store[0], store[1], store[1], store[2]};

static struct { u16 colours[512]; u8 code[0xA000], shapes[0x10000], actors[0x10000]; u8 rest[2048]; } now __attribute__((aligned(16))); // the part
static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static const u8 *bank;
static u16 part_next, stopped;
static u8 *draw, *front;
static u16 colours[16];
static u8 pal_next, hidden = 1;     // hidden: the screen that is not shown, where the next picture goes
u32 stats[4];                         // for the tests: pictures shown, pictures left out, most late, ticks

// --- drawing ---------------------------------------------------------------------------------------------------------

static FAST void copy_page(const u8 *from, u8 *to) {
    const u32 *a = (const u32 *)from; u32 *b = (u32 *)to;
    for (u32 n = PAGE_BYTES / 32; n; --n, a += 8, b += 8) { b[0] = a[0]; b[1] = a[1]; b[2] = a[2]; b[3] = a[3]; b[4] = a[4]; b[5] = a[5]; b[6] = a[6]; b[7] = a[7]; }
}
static FAST void fill_page(u8 *to, u32 c) {
    u32 *b = (u32 *)to;
    for (u32 n = PAGE_BYTES / 32; n; --n, b += 8) { b[0] = c; b[1] = c; b[2] = c; b[3] = c; b[4] = c; b[5] = c; b[6] = c; b[7] = c; }
}

static inline __attribute__((always_inline)) void span(u8 *p, s32 n, u32 c) {
    if (n >= 8) {
        while ((u32)p & 3) { *p++ = c; --n; }
        for (; n >= 16; n -= 16, p += 16) { u32 *q = (u32 *)p; q[0] = c; q[1] = c; q[2] = c; q[3] = c; }
        for (; n >= 4; n -= 4, p += 4) *(u32 *)p = c;
    }
    for (; n > 0; --n) *p++ = c;
}
// Colour 16 lightens what is there, 17 and more shows the background through.
static FAST void span_odd(u8 *p, s32 n, u32 light) {
    const s32 under = BACK - draw;
    if (light) while (n--) *p++ |= 8;
    else while (n--) { *p = p[under]; ++p; }
}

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
    if (bw == 0 && bh == 1 && n == 4) { line(px, px, py, colour); return; }
    const s32 half = n >> 1;
    if (zoom == 64) {
        for (s32 i = 0; i < half; ++i, d += 2) { xs[i] = ox + d[0]; ys[i] = oy + d[1]; }
        for (s32 i = half; i < n; ++i, d += 2) xs[i] = ox + d[0]; // the other side has its corners on the same lines
    } else {
        for (s32 i = 0; i < half; ++i, d += 2) { xs[i] = ox + (d[0] * zoom >> 6); ys[i] = oy + (d[1] * zoom >> 6); }
        for (s32 i = half; i < n; ++i, d += 2) xs[i] = ox + (d[0] * zoom >> 6);
    }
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
static struct { Todo todo[TODOS]; u16 count; u8 base, from; u32 fill; } later[3]; // base: 0 nothing, 1 fill, 2 copy page `from`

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

// --- the sound chip: 32 voices, of which the game uses 4 ----------------------------------------------------------------

#define SOUND_RAM ((vu16 *)0x25A00000)
#define VOICE(n) ((vu16 *)(0x25B00000 + (n) * 0x20))
#define KEY 0x1000                    // looks at every voice's key
#define DOWN 0x0800

static void mute(u32 n) { VOICE(n)[0] = (VOICE(n)[0] & ~DOWN) | KEY; }
static void quiet(void) { for (u32 i = 0; i < 4; ++i) mute(i); }

static u16 sound_first, sound_last;   // the part's

static void play(u16 res, u8 note, u8 volume, u8 channel) {
    channel &= 3;
    mute(channel);
    if (!volume) return;
    for (u32 i = sound_first; i < sound_last; ++i)
        if (kSounds[i].res == res && kSounds[i].note == note) {
            vu16 *const v = VOICE(channel);
            v[1] = kSounds[i].at;
            v[2] = kSounds[i].loops ? kSounds[i].from : 0;
            v[3] = kSounds[i].end;
            v[4] = 0x001F;            // at once as loud as it gets, and stays so
            v[5] = 0x001F;            // and at once silent when let go
            v[6] = 0x0200 | kQuieter[volume > 63 ? 63 : volume];
            v[7] = 0; v[8] = kSounds[i].pitch; v[9] = 0; v[10] = 0;
            v[11] = 6 << 13;          // straight out, at half: 4 of them add up
            v[0] = KEY | DOWN | (kSounds[i].loops ? 0x20 : 0) | 0x10 | kSounds[i].at >> 16;
            return;
        }
}

// --- the disc ------------------------------------------------------------------------------------------------------------

// Whole sectors, from the 150th on. The kit's own reader takes them 16 bits at a time, which not every emulator can do.
static void read_disc(u32 sector, void *to, u32 n) {
    u32 *p = to;
    cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048);
    cd_block_cmd_selector_reset(0, 0);
    cd_block_cmd_cd_dev_connection_set(0);
    while (cd_block_cmd_disk_play(0, sector + 150, n)) {}
    while (n) {
        u32 there = cd_block_cmd_sector_number_get(0);
        if (!there) continue;
        if (there > n) there = n;
        if (cd_block_cmd_sector_data_get_delete(0, 0, there)) continue;
        while (!(*(vu16 *)0x25890008 & 2)) {} // ready to hand them over
        for (u32 i = there * 512; i; --i) *p++ = *(vu32 *)0x25818000;
        cd_block_cmd_data_transfer_end();
        n -= there;
    }
}

static u32 disc;                      // where GAME.DAT starts

static void find_disc(void) {
    static u8 some[2048] __attribute__((aligned(16)));
    #define BE32(p) ((u32)(p)[0] << 24 | (p)[1] << 16 | (p)[2] << 8 | (p)[3])
    read_disc(16, some, 1);           // what the disc is; it says where its list of files is
    read_disc(BE32(some + 156 + 6), some, 1);
    for (const u8 *p = some; p < some + 2000 && *p; p += *p) if (!memcmp(p + 33, "GAME.DAT", 8)) disc = BE32(p + 6);
}

static void load(u32 i) {
    static u8 some[16384] __attribute__((aligned(16)));
    read_disc(disc + kParts[i].sector, &now, (sizeof now - sizeof now.rest + 2047) / 2048);
    vu16 *to = SOUND_RAM;
    for (u32 at = 0; at < kParts[i].sound_bytes; at += sizeof some) {
        read_disc(disc + kParts[i].sounds + at / 2048, some, sizeof some / 2048);
        u32 n = kParts[i].sound_bytes - at; if (n > sizeof some) n = sizeof some;
        for (const u16 *p = (const u16 *)some, *e = (const u16 *)(some + ((n + 1) & ~1)); p < e;) *to++ = *p++;
    }
    sound_first = kParts[i].first; sound_last = kParts[i].last;
}

// --- the screen ----------------------------------------------------------------------------------------------------------

static vu32 vblanks;
static volatile u8 flip;              // a finished picture is waiting to be shown
static volatile u16 tapped, held;     // buttons pressed since the game last looked, and those that are now
enum { K_ACTION = 1, K_JUMP = 2, K_START = 4, K_RIGHT = 16, K_LEFT = 32, K_UP = 64, K_DOWN = 128 };

#define SCREEN(n) (0x25E00000 + (n) * 0x40000)

static void vblank_in(void *work __unused) {
    ++vblanks;
    if (flip) {
        *(vu16 *)0x25F8003C = hidden * 2; // which 128 KB of its memory the picture is in
        hidden ^= 1;
        for (u32 i = 0; i < 16; ++i) ((vu16 *)0x25F00000)[i] = colours[i];
        flip = 0;
    }
}

static void vblank_out(void *work __unused) { smpc_peripheral_intback_issue(); }

static void look(void) {              // the pad
    static smpc_peripheral_digital_t pad;
    smpc_peripheral_process();
    smpc_peripheral_digital_port(1, &pad);
    u16 k = 0;
    if (pad.connected) {
        const u16 p = pad.pressed.raw;
        k = (p & PERIPHERAL_DIGITAL_RIGHT ? K_RIGHT : 0) | (p & PERIPHERAL_DIGITAL_LEFT ? K_LEFT : 0) | (p & PERIPHERAL_DIGITAL_UP ? K_UP : 0)
            | (p & PERIPHERAL_DIGITAL_DOWN ? K_DOWN : 0) | (p & (PERIPHERAL_DIGITAL_A | PERIPHERAL_DIGITAL_C) ? K_ACTION : 0)
            | (p & PERIPHERAL_DIGITAL_B ? K_JUMP : 0) | (p & PERIPHERAL_DIGITAL_START ? K_START : 0);
    }
    held = k; tapped |= k;
}
static void doze(void) { const u32 t = vblanks; while (t == vblanks) {} look(); }

void user_init(void) {
    const vdp2_scrn_bitmap_format_t format = {
        .scroll_screen = VDP2_SCRN_NBG0, .ccc = VDP2_SCRN_CCC_PALETTE_256, .bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
        .palette_base = 0, .bitmap_base = VDP2_VRAM_ADDR(0, 0)
    };
    vdp2_scrn_bitmap_format_set(&format);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 7);
    vdp2_scrn_display_set(VDP2_SCRN_DISP_NBG0); // colour 0 is a colour like the others, not a hole
    vdp2_vram_cycp_t cycles;
    for (u32 i = 0; i < 4; ++i) cycles.pt[i].raw = 0x44EEEEEE; // twice a dot's worth for this screen, the rest for us
    vdp2_vram_cycp_set(&cycles);
    for (u32 n = 0; n < 2; ++n) for (vu32 *p = (vu32 *)SCREEN(n), *e = p + 0x8000; p < e; ++p) *p = 0x10101010; // colour 16 is the black around the picture
    for (u32 i = 0; i < 32; ++i) ((vu16 *)0x25F00000)[i] = 0x8000;
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp_sync_vblank_in_set(vblank_in, NULL);
    vdp_sync_vblank_out_set(vblank_out, NULL);
    cd_block_init();
    smpc_peripheral_init();
    vdp2_tvmd_display_set();
    vdp2_sync(); vdp2_sync_wait();    // all of the above goes to the chip here, once
}

static u32 due;                       // in 300ths of a second: 6 are one of the game's ticks
static inline u32 clock_now(void) { return vblanks * 5; }
#define LATE 6                        // later than this, a picture is left out
#define MOST 5                        // but no more than so many in a row
static u16 left_out;

static FAST void present(const u8 *from, u32 n) {
    const u32 *a = (const u32 *)from; vu32 *b = (vu32 *)(SCREEN(n) + TOP * 512);
    for (u32 y = H; y; --y, b += (512 - W) / 4) for (u32 x = W / 16; x; --x, a += 4, b += 4) { b[0] = a[0]; b[1] = a[1]; b[2] = a[2]; b[3] = a[3]; }
}

static void take_colours(void) { memcpy(colours, now.colours + (pal_next & 31) * 16, sizeof colours); pal_next = 0xFF; }

static void show(u8 which) {
    if (which == 0xFF) front = WORK; else if (which != 0xFE) front = page_at[which & 3];
    var[0xF7] = 0;
    due += (u16)var[0xFF] * 6;
    const s32 late = clock_now() - due;
    if (late > (s32)stats[2] && vblanks > 600) stats[2] = late;
    if (late > LATE && left_out < MOST) {
        ++left_out; ++stats[1];
        if (pal_next != 0xFF) { while (flip) doze(); take_colours(); }
        return;
    }
    left_out = 0;
    finish(number(front));
    if (late > 100) due = clock_now(); // too far behind to catch up: do not try
    while (flip) doze();
    present(front, hidden);
    if (pal_next != 0xFF) take_colours();
    while ((s32)(clock_now() - due) < 0) doze();
    ++stats[0];
    flip = 1;
}

// --- the machine -------------------------------------------------------------------------------------------------------

static void start_part(u32 n) {
    quiet();
    while (flip) doze();
    load(n == 16009 ? 8 : n - 16000);
    due = clock_now();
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
            bank = now.shapes; add(bank + at, 64, x, y);
            continue;
        }
        if (op & 0x40) {
            const u16 at = WORD << 1;
            s16 x = B, y;
            if (!(op & 0x20)) { if (!(op & 0x10)) { x = x << 8 | *pc; ++pc; } else x = var[x]; } else if (op & 0x10) x += 256;
            y = B;
            if (!(op & 8)) { if (!(op & 4)) { y = y << 8 | *pc; ++pc; } else y = var[y]; }
            u16 zoom = 64;
            bank = now.shapes;
            if ((op & 3) == 1) zoom = var[B]; else if ((op & 3) == 2) zoom = B; else if ((op & 3) == 3) bank = now.actors;
            add(bank + at, zoom, x, y);
            continue;
        }
        switch (op) {
        case 0x00: { s16 *v = &var[B]; *v = WORD; break; }
        case 0x01: { s16 *v = &var[B]; *v = var[B]; break; }
        case 0x02: { s16 *v = &var[B]; *v += var[B]; break; }
        case 0x03: { s16 *v = &var[B]; *v += WORD; break; }
        case 0x04: { const u16 to = WORD; calls[sp++ & 63] = pc - now.code; pc = now.code + to; break; }
        case 0x05: pc = now.code + calls[--sp & 63]; break;
        case 0x06: return pc;
        case 0x07: { const u16 to = WORD; pc = now.code + to; break; }
        case 0x08: { const u8 t = B; task_next[t & 63] = WORD; break; }
        case 0x09: { s16 *v = &var[B]; const u16 to = WORD; if (--*v) pc = now.code + to; break; }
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
            if (yes) pc = now.code + to;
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
            const s32 s = v;
            if (!s) { duplicate(src, to); break; }
            changing(number(to)); finish(number(src)); finish(number(to));
            memmove(to + (s > 0 ? s * W : 0), src + (s < 0 ? -s * W : 0), (H - (s < 0 ? -s : s)) * W);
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

static u32 keys(void) { // right, left, down, up, action
#if defined(BTF_REPLAY)
    static u32 at, used;
    while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
    return at < kReplayRuns ? (++used, kReplay[at].keys) : 0;
#else
    static u32 before;
    look();
    u32 k = tapped;                   // a tap can be over before a slow picture is done: those count too
    tapped = 0;
    if (k & ~before & K_START) {      // pause, and the sound with it
        *(vu16 *)0x25B00400 = 0x0200;
        do { before = k; doze(); k = held; } while (!(k & ~before & K_START));
        *(vu16 *)0x25B00400 = 0x020F;
        due = clock_now(); tapped = 0;
    }
    before = k;
    return (k & K_RIGHT ? 1 : k & K_LEFT ? 2 : 0) | (k & K_DOWN ? 4 : 0) | (k & (K_UP | K_JUMP) ? 8 : 0) | (k & K_ACTION ? 16 : 0);
#endif
}

int main(void) {
    smpc_smc_sndoff_call();           // the sound chip needs no program of its own
    for (u32 i = 0; i < 32 * 16; ++i) ((vu16 *)0x25B00000)[i] = 0;
    *(vu16 *)0x25B00400 = 0x020F;     // all of its memory, and as loud as it gets
    find_disc();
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
            const u8 *pc = run(now.code + task[i]);
            task[i] = pc ? pc - now.code : 0xFFFF;
        }
        if (stopped) { left_out = MOST; show(0xFE); for (;;) doze(); }
    }
}
