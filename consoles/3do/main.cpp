// Beyond the Fissure for the 3DO: the game's own bytecode, run by the ARM60 and drawn by the cel engine.
//
// The engine is the one we made for the Game Boy Advance (../gba/main.c), at the game's own 320x200. A pixel is not a
// colour here but the number of one, in all three of its channels: the screen's colour table makes the palette of it.
#include "audio.h"
#include "blockfile.h"
#include "debug.h"
#include "displayutils.h"
#include "event.h"
#include "graphics.h"
#include "hardware.h"
#include "kernel.h"
#include "mem.h"
#include "string.h"
#include "types.h"
#include "data.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif

#define W 320
#define H 200
#define TOP 20                        // the picture's first line on the screen
#define PIXEL(c) (((c) + 1) * 0x0421) // colours are 1 to 16, as 0 would be see-through; 8 more is the same, lightened,
                                      // and white, 16, lightened twice stays at 31
#define AROUND 32                     // the screen's colour for pixels of 0, as there are around the picture

// Five bitmaps: the game's three pages, the one on the screen, and the one that was there before. A finished page is not copied to the
// screen: it is shown itself, and the page gets another bitmap. Most pages are wiped next, so the copy back is made only if it is needed.
static ScreenContext sc;
static u8 *pixels[5];                 // from the picture's first line on
static s32 bitmap[3] = {0, 1, 2}, shown = 3, resting = 4;
static const s32 page_at[4] = {0, 1, 1, 2};
#define BACK 0
#define WORK 1

static s16 var[256];
static u16 task[64], task_next[64], calls[64];
static u8 off[64], off_next[64];
static u8 *part;
static const u8 *code, *shapes, *actors, *bank;
static s32 part_next, stopped, part_now;
static s32 draw = WORK, front = WORK;
static const u8 *palette;             // 16 colours of the part's
static s32 pal_next = 0xFF;
static Item vbl_io, cue;

// --- the cel engine --------------------------------------------------------------------------------------------------

struct Cel { u32 flags; Cel *next; const void *source; void *plut; s32 x, y, hdx, hdy, vdx, vdy, hddx, hddy; u32 pixc, pre0, pre1; };
#define CELS 1500
static Cel *cels;
static s32 cel_count, cel_page;       // so many, for this bitmap
static u32 plain[17][2];              // one pixel of each colour, to be stretched
#define LIGHTEN 0x9F50                // what is there, times 8, by 8, and 8 more
#define CEL_FLAGS (CCB_NPABS | CCB_SPABS | CCB_PPABS | CCB_LDSIZE | CCB_LDPRS | CCB_LDPPMP | CCB_CCBPRE | CCB_YOXY | CCB_ACW | CCB_ACCW | CCB_ACE | CCB_BGND | CCB_NOBLK)

static void flush(void) {
    if (!cel_count) return;
    cels[cel_count - 1].flags |= CCB_LAST;
    DrawCels(sc.sc_BitmapItems[cel_page], (CCB *)cels);
    cel_count = 0;
}

static void flush_for(s32 to) { flush(); cel_page = to; }

// Lines y to y + h, from x and w wide at the top, moving by dx and growing by dw on the way down. All but y and h in 65536ths.
// The rest of the cel is as start_screen left it.
static inline void block(s32 page, s32 colour, s32 y, s32 h, s32 x, s32 w, s32 dx, s32 dw) {
    const s32 to = bitmap[page];
    if (cel_page != to || cel_count == CELS) flush_for(to);
    u32 *c = &cels[cel_count++].flags;
    c[0] = CEL_FLAGS;
    c[2] = (u32)plain[colour];
    c[4] = x; c[5] = y << 16; c[6] = w << 4; c[8] = dx; c[9] = h << 16; c[10] = dw << 4;
    c[12] = colour == 16 ? LIGHTEN * 0x10001 : PIXC_MODE_NORMAL * 0x10001;
}

// From a bitmap to a page.
static void picture(s32 from, s32 to, s32 y) {
    static Cel c;
    flush();
    c.flags = CEL_FLAGS | CCB_LAST; c.source = pixels[from]; c.pixc = PIXC_MODE_NORMAL * 0x10001;
    c.y = y << 16; c.hdx = 1 << 20; c.vdy = 1 << 16;
    c.pre0 = PRE0_LINEAR | PRE0_BPP_16 | (H / 2 - 1) << PRE0_VCNT_SHIFT;
    c.pre1 = PRE1_LRFORM | PRE1_TLLSB_PDC0 | (W - 2) << PRE1_WOFFSET10_SHIFT | (W - 1);
    DrawCels(sc.sc_BitmapItems[bitmap[to]], (CCB *)&c);
}

// --- drawing ---------------------------------------------------------------------------------------------------------

// Colour 17 and more shows the background through: the processor does that itself. Two lines are next to each other in a word.
static void span_through(s32 x1, s32 x2, s32 y) {
    if (x1 < 0) x1 = 0;
    if (x2 >= W) x2 = W - 1;
    if (x1 > x2 || y < 0 || y >= H) return;
    const s32 at = (y >> 1) * (W * 4) + x1 * 4;
    u32 *p = (u32 *)(pixels[bitmap[draw]] + at);
    const u32 *q = (const u32 *)(pixels[bitmap[BACK]] + at);
    const u32 mine = y & 1 ? 0x0000FFFF : 0xFFFF0000;
    s32 n = x2 - x1 + 1;
    do { const u32 v = *p; *p++ = v ^ ((v ^ *q++) & mine); } while (--n);
}

// The same for two lines next to each other, y even: where both have it, whole words.
static void spans_through(s32 a1, s32 a2, s32 b1, s32 b2, s32 y) {
    if (a1 < 0) a1 = 0;
    if (b1 < 0) b1 = 0;
    if (a2 >= W) a2 = W - 1;
    if (b2 >= W) b2 = W - 1;
    const s32 l = a1 > b1 ? a1 : b1, r = a2 < b2 ? a2 : b2;
    if (l > r) { span_through(a1, a2, y); span_through(b1, b2, y + 1); return; }
    if (a1 < l) span_through(a1, l - 1, y);
    if (b1 < l) span_through(b1, l - 1, y + 1);
    if (a2 > r) span_through(r + 1, a2, y);
    if (b2 > r) span_through(r + 1, b2, y + 1);
    const s32 at = (y >> 1) * (W * 4) + l * 4;
    memcpy(pixels[bitmap[draw]] + at, pixels[bitmap[BACK]] + at, (r - l + 1) * 4);
}

static void polygon(const u8 *d, s32 colour, s32 zoom, s32 px, s32 py) {
    static s32 xs[52], ys[52];
    const s32 bw = d[0] * zoom >> 6, bh = d[1] * zoom >> 6, n = d[2];
    d += 3;
    const s32 ox = px - (bw >> 1), oy = py - (bh >> 1);
    if (ox > 319 || ox + bw < 0 || oy > 199 || oy + bh < 0 || n < 4 || n > 50) return;
    const s32 through = colour > 16, half = n >> 1;
    s32 i;
    if (through) flush();
    if (bw == 0 && bh == 1 && n == 4) {
        if (through) span_through(ox, ox, oy); else block(draw, colour, oy, 1, ox << 16, 65536, 0, 0);
        return;
    }
    if (zoom == 64) {
        for (i = 0; i < half; ++i, d += 2) { xs[i] = ox + d[0]; ys[i] = oy + d[1]; }
        for (; i < n; ++i, d += 2) xs[i] = ox + d[0];
    } else {
        for (i = 0; i < half; ++i, d += 2) { xs[i] = ox + (d[0] * zoom >> 6); ys[i] = oy + (d[1] * zoom >> 6); }
        for (; i < n; ++i, d += 2) xs[i] = ox + (d[0] * zoom >> 6); // the other side has its corners on the same lines
    }
    s32 at = ys[0];
    if (ys[half - 1] == at) { // too low to have a line of its own left at this size: give it one
        s32 lo = xs[0], hi = xs[0];
        for (i = 1; i < n; ++i) { if (xs[i] < lo) lo = xs[i]; if (xs[i] > hi) hi = xs[i]; }
        if (lo < 0) lo = 0;
        if (hi >= W) hi = W - 1;
        if (lo > hi) return;
        if (through) span_through(lo, hi, at); else block(draw, colour, at, 1, lo << 16, (hi - lo + 1) << 16, 0, 0);
        return;
    }
    const s32 *l = xs + n - 1, *r = xs, *y = ys;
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
        if (through) {
            for (i = 0; i < h; ++i, a += da, b += db) {
                if (!(at + i & 1) && i + 1 < h) { spans_through(a >> 16, b >> 16, a + da >> 16, b + db >> 16, at + i); ++i; a += da; b += db; }
                else span_through(a >> 16, b >> 16, at + i);
            }
        } else {
            const s32 a2 = a + da * h, b2 = b + db * h;
            if ((b < 0 && b2 < 0) || (a >= W << 16 && a2 >= W << 16)) { at += h; if (at >= H) return; continue; }
            // The cel engine can stretch to 2047 pixels: what is wider is drawn line by line.
            if (a > -(1500 << 16) && a2 > -(1500 << 16) && b < (1500 << 16) && b2 < (1500 << 16) && b - a < (1900 << 16) && b2 - a2 < (1900 << 16)
                && b >= a - 65536 && b2 - db >= a2 - da - 65536)
{
                if (!da && !db) block(draw, colour, at, h, a & ~0xFFFF, (b & ~0xFFFF) - (a & ~0xFFFF) + 65536, 0, 0);
                else block(draw, colour, at, h, a, b - a + (b - a < 131072 && b2 - a2 < 131072 ? 32768 : 256), da * h, (db - da) * h); // a thin one must not vanish
            }
            else {
                s32 a1 = a, b1 = b;
                for (i = 0; i < h; ++i, a1 += da, b1 += db) {
                    s32 x1 = a1 >> 16, x2 = b1 >> 16;
                    if (x1 < 0) x1 = 0;
                    if (x2 >= W) x2 = W - 1;
                    if (x1 <= x2) block(draw, colour, at + i, 1, x1 << 16, (x2 - x1 + 1) << 16, 0, 0);
                }
            }
        }
        at += h;
        if (at >= H) return;
    }
}

static void shape(const u8 *d, s32 colour, s32 zoom, s32 x, s32 y) {
    const s32 kind = *d++;
    if (kind >= 0xC0) { polygon(d, colour & 0x80 ? kind & 0x3F : colour, zoom, x, y); return; }
    if ((kind & 0x3F) != 2) return;
    x -= d[0] * zoom >> 6; y -= d[1] * zoom >> 6;
    s32 left = d[2];
    d += 3;
    for (; left >= 0; --left) {
        const s32 at = d[0] << 8 | d[1], cx = x + (d[2] * zoom >> 6), cy = y + (d[3] * zoom >> 6);
        d += 4;
        s32 c = 0xFF;
        if (at & 0x8000) { c = d[0] & 0x7F; d += 2; }
        shape(bank + ((at << 1) & 0xFFFF), c, zoom, (s16)cx, (s16)cy);
    }
}

// --- drawing later, or not at all: see the Mega Drive's ----------------------------------------------------------------

struct Todo { const u8 *at, *bank; s32 x, y, zoom; };
#define TODOS 255
struct Later { Todo todo[TODOS]; s32 count, base, from, fill; }; // base: 0 nothing, 1 fill, 2 copy page `from`, 3 copy what is on the screen
static Later later[3];

static void finish(s32 n) {
    Later &l = later[n];
    if (n && l.count && (later[0].base || later[0].count)) finish(0); // the shapes may show page 0 through themselves
    if (l.base == 1) block(n, l.fill, 0, H, 0, W << 16, 0, 0);
    else if (l.base == 2) picture(bitmap[l.from], n, 0);
    else if (l.base == 3) picture(shown, n, 0);
    l.base = 0;
    const s32 was = draw; const u8 *const old = bank;
    draw = n;
    const Todo *t = l.todo;
    for (s32 i = l.count; i; --i, ++t) { bank = t->bank; shape(t->at, 0xFF, t->zoom, t->x, t->y); }
    l.count = 0;
    draw = was; bank = old;
    flush();
}

// Page n is about to change: whoever still has to read it as it is does so now.
static void changing(s32 n) {
    for (s32 i = 0; i < 3; ++i) if (i != n && ((later[i].base == 2 && later[i].from == n) || (n == 0 && later[i].count))) finish(i);
}

static void wipe(s32 n, s32 c) {
    changing(n);
    later[n].count = 0; later[n].base = 1; later[n].fill = c;
}

static void duplicate(s32 a, s32 b) {
    if (a == b) return;
    changing(b);
    if (later[a].base || later[a].count) finish(a);
    later[b].count = 0; later[b].base = 2; later[b].from = a;
}

static void add(const u8 *at, s32 zoom, s32 x, s32 y) {
    changing(draw);
    if (later[draw].count == TODOS) finish(draw);
    Todo *t = &later[draw].todo[later[draw].count++];
    t->at = at; t->bank = bank; t->zoom = zoom; t->x = x; t->y = y;
}

// --- sound -------------------------------------------------------------------------------------------------------------

static struct { Item player, attached, left, right; s32 on; } voice[4];
static Item mixer, samples[sizeof kSounds / sizeof *kSounds];

static void gain(s32 v, s32 g) { TweakKnob(voice[v].left, g); TweakKnob(voice[v].right, g); }

// A sampler that is stopped keeps giving its last value, so its way through the mixer is closed too.
static void silence(s32 v) {
    if (!voice[v].on) return;
    gain(v, 0);
    StopInstrument(voice[v].player, 0);
    DetachSample(voice[v].attached);
    voice[v].on = 0;
}

static void quiet(void) { for (s32 v = 0; v < 4; ++v) silence(v); }

static void play(s32 res, s32 note, s32 volume, s32 channel) {
    channel &= 3;
    silence(channel);
    if (!volume) return;
    for (s32 i = kParts[part_now].first; i < kParts[part_now].last; ++i)
        if (kSounds[i].res == res && kSounds[i].note == note) {
            voice[channel].attached = AttachSample(voice[channel].player, samples[i], 0);
            if (voice[channel].attached < 0) return;
            voice[channel].on = 1;
            gain(channel, 0x4000);
            StartInstrumentVA(voice[channel].player, AF_TAG_AMPLITUDE, (volume > 63 ? 63 : volume) * 520, AF_TAG_RATE, kSounds[i].rate, TAG_END);
            return;
        }
}

static void start_sound(void) {
    static char left[] = "LeftGain0", right[] = "RightGain0", input[] = "Input0";
    OpenAudioFolio();
    cue = CreateItem(MKNODEID(AUDIONODE, AUDIO_CUE_NODE), 0);
    mixer = LoadInstrument("mixer4x2.dsp", 0, 100);
    for (s32 v = 0; v < 4; ++v) {
        left[8] = right[9] = input[5] = '0' + v;
        voice[v].player = LoadInstrument("varmono8.dsp", 0, 100);
        ConnectInstruments(voice[v].player, "Output", mixer, input);
        voice[v].left = GrabKnob(mixer, left); voice[v].right = GrabKnob(mixer, right);
        gain(v, 0);
    }
    StartInstrument(mixer, 0);
}

// --- the screen --------------------------------------------------------------------------------------------------------

static s32 due;                       // in 300ths of a second: 6 are one of the game's ticks
static s32 clock_now(void) { return (s32)(GetAudioTime() * 5 >> 2); }
#define LATE 6                        // later than this, a picture is left out
#define MOST 5                        // but no more than so many in a row
static s32 left_out, flipped_at;
static const u8 *table_of[5];         // the palette each screen has

static void show(s32 which) {
    if (which == 0xFF) front = WORK; else if (which != 0xFE) front = page_at[which & 3];
    var[0xF7] = 0;
    due += (u16)var[0xFF] * 6;
    const s32 late = clock_now() - due;
    if (pal_next != 0xFF) { palette = part + (pal_next & 31) * 32; pal_next = 0xFF; }
    if (late > LATE && left_out < MOST) { ++left_out; return; }
    left_out = 0;
    finish(front);
    if (late > 100) due = clock_now(); // too far behind to catch up: do not try
    for (s32 i = 0; i < 3; ++i) if (later[i].base == 3) finish(i); // what is on the screen goes
    const s32 next = bitmap[front];
    if (palette && table_of[next] != palette) {
        u32 c[31];
        for (s32 i = 0; i < 31; ++i) {
            const s32 n = i < 16 ? i : i == 30 ? 15 : 8 + (i & 7), r = palette[n * 2] & 15, gb = palette[n * 2 + 1];
            c[i] = MakeCLUTColorEntry(i + 1, r * 17, (gb >> 4) * 17, (gb & 15) * 17);
        }
        SetScreenColors(sc.sc_Screens[next], c, 31);
        table_of[next] = palette;
    }
    if (clock_now() < due) SleepUntilTime(cue, (due * 4 + 4) / 5);
    if (clock_now() - flipped_at < 6) WaitVBL(vbl_io, 1); // the resting one may still be on the screen
    DisplayScreen(sc.sc_Screens[next], 0);
    flipped_at = clock_now();
    bitmap[front] = resting; resting = shown; shown = next;
    later[front].base = 3;
}

static void start_screen(void) {
    s32 i;
    CreateBasicDisplay(&sc, DI_TYPE_DEFAULT, 5);
    vbl_io = GetVBLIOReq();
    cels = (Cel *)AllocMem(CELS * sizeof(Cel), MEMTYPE_CEL);
    for (i = 0; i < CELS; ++i) { cels[i].next = &cels[i + 1]; cels[i].plut = 0; cels[i].hdy = cels[i].hddy = 0; cels[i].pre0 = PRE0_LINEAR | PRE0_BPP_16; cels[i].pre1 = PRE1_TLLSB_PDC0; }
    for (i = 0; i < 17; ++i) plain[i][0] = plain[i][1] = PIXEL(i) * 0x10001;
    for (i = 0; i < 5; ++i) {
        pixels[i] = (u8 *)sc.sc_Bitmaps[i]->bm_Buffer;
        for (u32 *p = (u32 *)pixels[i], *e = p + W * 120; p < e; ++p) *p = 0;
        SetScreenColor(sc.sc_Screens[i], MakeCLUTColorEntry(AROUND, 0, 0, 0));
        DisableHAVG(sc.sc_Screens[i]); DisableVAVG(sc.sc_Screens[i]);
        SetClipHeight(sc.sc_BitmapItems[i], H); SetClipOrigin(sc.sc_BitmapItems[i], 0, TOP);
        pixels[i] += TOP / 2 * W * 4;
    }
    DisplayScreen(sc.sc_Screens[shown], 0);
}

// --- the machine -------------------------------------------------------------------------------------------------------

static void start_part(s32 n) {
    static char name[] = "$boot/Parts/0";
    s32 i, size;
    quiet();
    for (i = kParts[part_now].first; i < kParts[part_now].last; ++i) if (samples[i] > 0) { UnloadSample(samples[i]); samples[i] = 0; }
    part_now = n == 16009 ? 8 : n - 16000;
    name[sizeof name - 2] = '0' + part_now;
    palette = 0;                      // the screens keep the one they have
    for (i = 0; i < 5; ++i) table_of[i] = 0;
    for (i = 0; i < 3; ++i) finish(i); // these are in the part that goes
    LoadFileHere(name, &size, part, PART_BYTES);
    code = part + kParts[part_now].code; shapes = part + kParts[part_now].shapes; actors = part + kParts[part_now].actors;
    for (i = kParts[part_now].first; i < kParts[part_now].last; ++i)
        samples[i] = CreateSampleVA(AF_TAG_ADDRESS, part + kSounds[i].at, AF_TAG_NUMBYTES, kSounds[i].size, AF_TAG_WIDTH, 1, AF_TAG_CHANNELS, 1,
                                    AF_TAG_SUSTAINBEGIN, kSounds[i].begin, AF_TAG_SUSTAINEND, kSounds[i].end, TAG_END);
    due = clock_now();
    var[0xE4] = 20;
    memset(task, 0xFF, sizeof task); memset(task_next, 0xFF, sizeof task_next);
    memset(off, 0, sizeof off); memset(off_next, 0, sizeof off_next);
    task[0] = 0;
}

static s32 page(s32 n) { return n == 0xFF ? WORK : n == 0xFE ? front : page_at[n & 3]; }

static const u8 *run(const u8 *pc) {
    s32 sp = 0, to, x, y, zoom;
    s16 *v;
    #define B (*pc++)
    #define WORD (pc += 2, pc[-2] << 8 | pc[-1])
    #define SIGNED ((s16)WORD)
    for (;;) {
        const s32 op = B;
        if (op & 0x80) {
            to = ((op << 8 | *pc) << 1) & 0xFFFF; ++pc;
            x = B; y = B;
            if (y > 199) { x += y - 199; y = 199; }
            bank = shapes; add(bank + to, 64, x, y);
            continue;
        }
        if (op & 0x40) {
            to = (WORD << 1) & 0xFFFF;
            x = B;
            if (!(op & 0x20)) { if (!(op & 0x10)) { x = (s16)(x << 8 | *pc); ++pc; } else x = var[x]; } else if (op & 0x10) x += 256;
            y = B;
            if (!(op & 8)) { if (!(op & 4)) { y = (s16)(y << 8 | *pc); ++pc; } else y = var[y]; }
            zoom = 64;
            bank = shapes;
            if ((op & 3) == 1) zoom = (u16)var[B]; else if ((op & 3) == 2) zoom = B; else if ((op & 3) == 3) bank = actors;
            add(bank + to, zoom, x, y);
            continue;
        }
        switch (op) {
        case 0x00: v = &var[B]; *v = WORD; break;
        case 0x01: v = &var[B]; *v = var[B]; break;
        case 0x02: v = &var[B]; *v += var[B]; break;
        case 0x03: v = &var[B]; *v += WORD; break;
        case 0x04: to = WORD; calls[sp++ & 63] = pc - code; pc = code + to; break;
        case 0x05: pc = code + calls[--sp & 63]; break;
        case 0x06: return pc;
        case 0x07: to = WORD; pc = code + to; break;
        case 0x08: x = B; task_next[x & 63] = WORD; break;
        case 0x09: v = &var[B]; to = WORD; if (--*v) pc = code + to; break;
        case 0x0A: {
            const s32 how = B, b = var[B]; s32 a = B, yes = 0;
            if (how & 0x80) a = var[a]; else if (how & 0x40) { a = (s16)(a << 8 | *pc); ++pc; }
            to = WORD;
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
            s32 a = B; const s32 b = B & 63, what = B;
            for (; a <= b; ++a) if (what == 2) task_next[a] = 0xFFFE; else if (what < 2) off_next[a] = what;
            break;
        }
        case 0x0D: draw = page(B); break;
        case 0x0E: to = page(B); wipe(to, B & 15); break;
        case 0x0F: {
            s32 from = B; to = page(B);
            if (from >= 0xFE || !((from &= 0xBF) & 0x80)) { duplicate(page(from), to); break; }
            from = page(from & 3);
            const s32 s = var[0xF9];
            if (from == to || s < -199 || s > 199) break;
            if (!s) { duplicate(from, to); break; }
            changing(to); finish(from); finish(to);
            picture(bitmap[from], to, s); flush();
            break;
        }
        case 0x10: show(B); break;
        case 0x11: return 0;
        case 0x12: pc += 5; break;
        case 0x13: v = &var[B]; *v -= var[B]; break;
        case 0x14: v = &var[B]; *v &= WORD; break;
        case 0x15: v = &var[B]; *v |= WORD; break;
        case 0x16: v = &var[B]; to = WORD; *v = (u16)*v << (to & 15); break;
        case 0x17: v = &var[B]; to = WORD; *v = (u16)*v >> (to & 15); break;
        case 0x18: { const s32 r = WORD, n = B, l = B, c = B; play(r, n, l, c); break; }
        case 0x19: to = WORD; if (!to) quiet(); else if (to >= 16000) part_next = to; break;
        case 0x1A: pc += 5; break;
        default: stopped = 1; return 0;
        }
    }
}

// What is held, and what was pressed since the last look: a tap can be over before a slow picture is done.
#if !defined(BTF_REPLAY)
static u32 pad(void) {
    static u32 held;
    ControlPadEventData e;
    u32 k = 0;
    while (GetControlPad(1, FALSE, &e) > 0) { held = e.cped_ButtonBits; k |= held; }
    return k | held;
}
#endif

static s32 keys(void) { // right, left, down, up, action
#if defined(BTF_REPLAY)
    static s32 at, used;
    while (at < kReplayRuns && used == kReplay[at].count) { ++at; used = 0; }
    return at < kReplayRuns ? (++used, kReplay[at].keys) : 0;
#else
    static u32 before;
    u32 k = pad();
    s32 v;
    if (k & ~before & ControlStart) { // pause, and the sound with it
        for (v = 0; v < 4; ++v) PauseInstrument(voice[v].player);
        do { before = k; WaitVBL(vbl_io, 1); k = pad(); } while (!(k & ~before & ControlStart));
        for (v = 0; v < 4; ++v) ResumeInstrument(voice[v].player);
        due = clock_now();
    }
    before = k;
    return (k & ControlRight ? 1 : k & ControlLeft ? 2 : 0) | (k & ControlDown ? 4 : 0) | (k & (ControlUp | ControlB) ? 8 : 0)
         | (k & (ControlA | ControlC | ControlRightShift) ? 16 : 0);
#endif
}

int main(int, char **) {
    s32 i;
    part = (u8 *)AllocMem(PART_BYTES, MEMTYPE_DRAM | MEMTYPE_AUDIO | MEMTYPE_DMA);
    if (!part) { kprintf("no memory for the game\n"); return 1; }
    start_screen();
    start_sound();
    InitEventUtility(1, 0, LC_ISFOCUSED);
    var[0x54] = 0x81; var[0xBC] = 0x10; var[0xC6] = 0x80; var[0xF2] = 4000; var[0xDC] = 33;
    part_next = 16001;
    for (;;) {
        if (part_next) { start_part(part_next); part_next = 0; }
        for (i = 0; i < 64; ++i) {
            off[i] = off_next[i];
            const u16 n = task_next[i];
            if (n != 0xFFFF) { task[i] = n == 0xFFFE ? 0xFFFF : n; task_next[i] = 0xFFFF; }
        }
        const s32 k = keys(), ud = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFB] = var[0xE5] = ud;
        var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0;
        var[0xFD] = k & 15;
        var[0xFA] = k & 16 ? 1 : 0;
        var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (i = 0; i < 64 && !stopped; ++i) if (!off[i] && task[i] != 0xFFFF) {
            const u8 *pc = run(code + task[i]);
            task[i] = pc ? pc - code : 0xFFFF;
        }
        if (stopped) { left_out = MOST; show(0xFE); for (;;) WaitVBL(vbl_io, 60); }
    }
}
