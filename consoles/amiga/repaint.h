// For the 68000, which cannot draw a whole picture in time: what every page in memory holds is remembered, as what it began with and
// the shapes on it. A new picture that begins the same is only painted again where the two lists differ. Most of a scene stands still.

typedef struct { s16 l, t, r, b; } Box;
typedef struct { Todo what; const s16 *list; Box box; } Shown;
#define ANYTHING 9 // as `base`: something else than a colour or a page
// root: another number whenever the page became something else, and not only got more shapes. State: that and how many there are.
typedef struct { const u8 *page; u32 root, from, under; u16 count, fill, sees; u8 base; Shown shapes[TODOS]; } Held;
static Held helds[PAGES + 1]; static u32 roots;

static void forget(Held *h) { h->count = 0; h->sees = 0; h->base = ANYTHING; h->root = ++roots; }
static Held *held(const u8 *page) {
    Held *h = helds;
    while (h->page != page) { if (!h->page) { h->page = page; forget(h); break; } ++h; }
    return h;
}
static u32 state(const u8 *page) { const Held *const h = held(page); return h->root << 8 | h->count; }
static void page_changed(const u8 *page) { forget(held(page)); }
static void all_changed(void);

// Does a shape show page 0 through itself (colours from 17 on)? Remembered, as the game asks for the same ones again and again.
static u16 seeing(const u8 *d, u16 colour) {
    const u8 kind = *d++;
    if (kind >= 0xC0) return (colour & 0x80 ? kind & 0x3F : colour) > 16;
    if ((kind & 0x3F) != 2) return 0;
    s16 left = d[2];
    d += 3;
    for (; left >= 0; --left) {
        const u16 at = d[0] << 8 | d[1]; u16 c = 0xFF;
        d += 4;
        if (at & 0x8000) { c = d[0] & 0x7F; d += 2; }
        if (seeing(bank + (u16)(at << 1), c)) return 1;
    }
    return 0;
}
static struct { const u8 *shape; u16 sees; } asked[256];
static u16 see_through(const u8 *from, u16 at) {
    const u16 k = (at >> 1 ^ at >> 9) & 255;
    if (asked[k].shape != from + at) { bank = from; asked[k].sees = seeing(from + at, 0xFF); asked[k].shape = from + at; }
    return asked[k].sees;
}

static void all_changed(void) { for (u16 i = 0; i <= PAGES; ++i) forget(&helds[i]); memset(asked, 0, sizeof asked); } // other shapes, too

static Box reach; // of a shape that was not made ahead: as shape(), but only the boxes
static void extent(const u8 *d, u16 zoom, s16 x, s16 y) {
    const u8 kind = *d++;
    if (kind >= 0xC0) {
        const s16 w = zoomed(d[0], zoom), h = zoomed(d[1], zoom), l = x - (w >> 1) - 1, t = y - (h >> 1), r = l + w + 2;
        s16 b = t + h, at = t + zoomed(d[4], zoom), last = at; // polygon() leaves out edges that go up again, and so comes out lower
        const u8 *p = d + 6; for (u16 i = d[2] >> 1; i > 1; --i, p += 2) { const s16 to = t + zoomed(p[0], zoom); if (to > last) at += to - last; last = to; }
        if (at > b) b = at;
        if (l < reach.l) reach.l = l;
        if (t < reach.t) reach.t = t;
        if (r > reach.r) reach.r = r;
        if (b > reach.b) reach.b = b;
        return;
    }
    if ((kind & 0x3F) != 2) return;
    x -= zoomed(d[0], zoom); y -= zoomed(d[1], zoom);
    s16 left = d[2];
    d += 3;
    for (; left >= 0; --left) {
        const u16 at = d[0] << 8 | d[1]; const s16 cx = x + zoomed(d[2], zoom), cy = y + zoomed(d[3], zoom);
        d += at & 0x8000 ? 6 : 4;
        extent(bank + (u16)(at << 1), zoom, cx, cy);
    }
}
static void look_up(Shown *s) {
    const s16 *const d = s->list = list_of(&s->what); const s16 x = s->what.x, y = s->what.y;
    if (d) { s->box.l = x + d[0]; s->box.t = y + d[1]; s->box.r = x + d[2]; s->box.b = y + d[3]; return; }
    reach.l = reach.t = 32000; reach.r = reach.b = -32000; bank = s->what.bank; extent(bank + s->what.at, s->what.zoom, x, y); s->box = reach;
}
static inline u16 same(const Todo *a, const Todo *b) { return a->at == b->at && a->x == b->x && a->y == b->y && a->zoom == b->zoom && a->bank == b->bank; }

// Where to paint: a few boxes that do not touch each other, their sides at whole words.
#define BOXES 20
static Box boxes[BOXES + 1]; static u16 box_count;
static inline u16 apart(const Box *a, const Box *b) { return a->l > b->r || b->l > a->r || a->t > b->b + 1 || b->t > a->b + 1; }
static void join(Box *a, const Box *b) {
    if (b->l < a->l) a->l = b->l;
    if (b->t < a->t) a->t = b->t;
    if (b->r > a->r) a->r = b->r;
    if (b->b > a->b) a->b = b->b;
}
static s32 area(const Box *a) { return (s32)((a->r - a->l + 1) >> 4) * (a->b - a->t + 1); } // in words
static void differs(const Box *b) {
    Box n = *b;
    if (n.l >= W || n.r < 0 || n.t >= H || n.b < 0 || n.l > n.r) return;
    n.l = n.l < 0 ? 0 : n.l & ~15; n.r = n.r >= W ? W - 1 : n.r | 15;
    if (n.t < 0) n.t = 0;
    if (n.b >= H) n.b = H - 1;
    for (;;) {
        u16 i = 0;
        while (i < box_count && apart(&boxes[i], &n)) ++i;
        if (i == box_count) {
            if (box_count < BOXES) { boxes[box_count++] = n; return; }
            s32 least = 0x7FFFFFFF; // with the one that grows least by it
            for (u16 k = 0; k < BOXES; ++k) { Box u = boxes[k]; join(&u, &n); const s32 more = area(&u) - area(&boxes[k]); if (more < least) { least = more; i = k; } }
        }
        join(&n, &boxes[i]); boxes[i] = boxes[--box_count];
    }
}

static void blitter_wait(void) { while (hw.dmaconr & DMAF_BLTDONE) {} while (hw.dmaconr & DMAF_BLTDONE) {} }
static void base_box(const u8 *from, u8 *to, u16 colour, const Box *b) { // from: a page, or NULL for the colour
    const u16 words = (b->r - b->l + 1) >> 4, lines = b->b - b->t + 1; const u32 at = (u32)b->t * ROW + (b->l >> 3);
    blitter_wait();
    hw.dmacon = DMAF_SETCLR | DMAF_BLITTER | DMAF_BLITHOG;
    hw.bltcon1 = 0; hw.bltafwm = 0xFFFF; hw.bltalwm = 0xFFFF;
    if (from) {
        hw.bltcon0 = 0x09F0; hw.bltamod = hw.bltdmod = PLANE - words * 2;
        hw.bltapt = (APTR)(from + at); hw.bltdpt = to + at; hw.bltsize = (lines * 4) << 6 | words;
    } else for (u16 p = 0; p < 4; ++p) {
        blitter_wait();
        hw.bltcon0 = colour >> p & 1 ? 0x01FF : 0x0100; hw.bltdmod = ROW - words * 2;
        hw.bltdpt = to + at + p * PLANE; hw.bltsize = lines << 6 | words;
    }
    blitter_wait();
    hw.dmacon = DMAF_BLITHOG;
}

static __attribute__((noinline)) void paint(u16 n, u16 count) {
    static Shown fresh[TODOS];
    u8 *const page = store[n]; Held *const h = held(page);
    const u8 base = later[n].base;
    draw = page;
    const u32 under = n ? state(store[0]) : 0;
    if (!base) { // more shapes on what is there
        if (h->count + count > TODOS || (h->sees && h->under != under)) forget(h);
        for (u16 i = 0; i < count; ++i) { Shown *const s = &h->shapes[h->count++]; s->what = later[n].todo[i]; look_up(s); draw_one(&s->what, s->list); }
        h->sees |= sees[n]; h->under = under;
        return;
    }
    const u8 *const from = base == 2 ? store[later[n].from] : NULL; const u32 from_state = from ? state(from) : 0;
    box_count = 0;
    u16 alike = h->base == base && (!h->sees || h->under == under);
    if (!from) alike = alike && h->fill == later[n].fill;
    else if (alike && h->from != from_state) { // the page below may only have got some more shapes since
        const Held *const f = held(from); const u16 knew = h->from & 255;
        alike = h->from >> 8 == from_state >> 8 && knew <= f->count;
        if (alike) for (u16 k = knew; k < f->count; ++k) differs(&f->shapes[k].box);
    }
    u16 i = 0; const u16 had = alike ? h->count : 0;
    for (u16 k = 0; k < count; ++k) {
        Shown *const s = &fresh[k]; const Todo *const t = &later[n].todo[k];
        u16 j = i; const u16 far = had - i > 12 ? i + 12 : had;
        while (j < far && !same(t, &h->shapes[j].what)) ++j;
        if (j < far) { *s = h->shapes[j]; for (; i < j; ++i) differs(&h->shapes[i].box); ++i; }
        else { s->what = *t; look_up(s); if (alike) differs(&s->box); }
    }
    for (; i < had; ++i) differs(&h->shapes[i].box);
    s32 words = 0;
    if (alike) for (u16 k = 0; k < box_count; ++k) words += area(&boxes[k]);
    if (!alike || words > 20 * H * 3 / 4) { box_count = 1; boxes[0].l = boxes[0].t = 0; boxes[0].r = W - 1; boxes[0].b = H - 1; }
    for (u16 k = 0; k < box_count; ++k) {
        const Box *const b = &boxes[k];
        SPENT(1, base_box(from, page, later[n].fill, b));
        box_l = b->l; box_r = b->r; box_over = b->r + 1; box_t = b->t; box_b = b->b;
        const Shown *s = fresh;
        for (u16 m = count; m; --m, ++s) if (s->box.l <= b->r && s->box.r >= b->l && s->box.t <= b->b && s->box.b >= b->t) draw_one(&s->what, s->list);
    }
    box_l = box_t = 0; box_r = W - 1; box_b = H - 1; box_over = W;
#if defined(BTF_VERIFY) // the same picture in one piece
    if (alike) {
        if (from) memcpy(whole, from, PAGE_BYTES); else fill_page(whole, later[n].fill);
        draw = whole; for (u16 k = 0; k < count; ++k) draw_one(&later[n].todo[k], list_of(&later[n].todo[k]));
        draw = page; for (u16 k = 0; k < PAGE_BYTES / 4; ++k) if (((u32 *)whole)[k] != ((u32 *)page)[k]) { // where and what, for the tests
            s16 *o = (s16 *)0x3BC0; *o++ = 0x7E57; *o++ = k / 40; *o++ = k % 10 * 32; *o++ = box_count; *o++ = count;
            for (u16 m = 0; m < box_count; ++m) { *(Box *)o = boxes[m]; o += 4; }
            for (u16 m = 0; m < count && m < 60; ++m) { *o++ = fresh[m].what.at; *o++ = fresh[m].what.zoom; *o++ = fresh[m].what.x; *o++ = fresh[m].what.y; *(Box *)o = fresh[m].box; o += 4; *o++ = fresh[m].list != NULL; }
            o = (s16 *)0x3BC0 + 480; *(u32 *)o = k; *(u32 *)(o + 2) = ((u32 *)whole)[k]; *(u32 *)(o + 4) = ((u32 *)page)[k]; if (from) *(u32 *)(o + 6) = ((u32 *)from)[k];
            if (from) copy_page(from, page); else fill_page(page, later[n].fill); // and in one piece the other way
            for (u16 m = 0; m < count; ++m) draw_one(&fresh[m].what, fresh[m].list);
            *(u32 *)(o + 8) = ((u32 *)page)[k];
            for (;;) hw.color[0] = 0xF0F;
        }
    }
#endif
    if (box_count || count != h->count) h->root = ++roots;
    memcpy(h->shapes, fresh, count * sizeof *fresh);
    h->count = count; h->base = base; h->fill = later[n].fill; h->from = from_state; h->under = under; h->sees = sees[n];
}
