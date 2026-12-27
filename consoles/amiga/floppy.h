// For the version on floppies, which has the machine to itself: where everything is, frames, keys, the disk drives, and unpacking.
#define COPPER_AT 0x400
#define TRACK_AT 0x600
#define TRACK_WORDS 6880              // a whole turn of the disk, and a sector more, as reading may begin inside one
#define TRACK2_AT (0x80000 - TRACK_WORDS * 2)
#define PAGES_AT 0x4000
#define SOUNDS_AT (PAGES_AT + PAGE_BYTES * (PAGES + 1))

// The library's ask the system what processor this is.
__attribute__((used, optimize("no-tree-loop-distribute-patterns"))) void *memcpy(void *to, const void *from, size_t n) {
    u8 *a = to; const u8 *b = from;
    if (!(((u32)a | (u32)b) & 1)) for (; n >= 4; n -= 4, a += 4, b += 4) *(u32 *)a = *(const u32 *)b;
    while (n--) *a++ = *b++;
    return to;
}
__attribute__((used, optimize("no-tree-loop-distribute-patterns"))) void *memset(void *to, int v, size_t n) { u8 *a = to; while (n--) *a++ = v; return to; }

static volatile u16 frames;
static u8 matrix[16];
extern void on_frame(void), on_key(void);
static void frame(void);
static void WaitTOF(void) { const u16 f = frames; while (frames == f) {} }
__attribute__((used)) void frame_begins(void) { ++frames; frame(); }

static void beam(u16 n) { while (n--) { const u8 v = hw.vhposr >> 8; while ((u8)(hw.vhposr >> 8) == v) {} } } // lines, 64 millionths of a second

__attribute__((used)) void key_comes(void) {
    if (!(ciaa.ciaicr & 8)) return;
    const u8 k = ~ciaa.ciasdr, key = k >> 1 | k << 7; // the lowest bit says released, and comes last
    ciaa.ciacra |= 0x40; beam(3); ciaa.ciacra &= ~0x40;
    if (key & 0x80) matrix[key >> 3 & 15] &= ~(1 << (key & 7)); else matrix[key >> 3] |= 1 << (key & 7);
}

static void machine_init(void) {
    ciaa.ciaicr = 0x7F; ciab.ciaicr = 0x7F; ciaa.ciacra &= ~0x40; (void)ciaa.ciaicr; (void)ciab.ciaicr;
    *(void (**)(void))0x68 = on_key; *(void (**)(void))0x6C = on_frame;
    ciaa.ciaicr = 0x88;
    hw.intreq = 0x7FFF; hw.intena = 0xC028;
    __asm__ volatile("move.w #0x2000,sr" : : : "cc");
}

// --- the disk drives ---------------------------------------------------------------------------------------------------

static struct { u8 absent, cylinder; } drive[4];
static u16 in_use;
static u16 *const tracks[2] = {(u16 *)TRACK_AT, (u16 *)TRACK2_AT}; // one is read while the other is made sense of

static void drive_on(u16 unit, u16 motor, u16 side) { // the motor is what it is at the moment of being selected
    ciab.ciaprb = motor ? 0x7F : 0xFF;
    ciab.ciaprb = (motor ? 0x7F : 0xFF) & ~(8 << unit) & ~(side ? 4 : 0);
}
static void step(u16 inwards) {
    if (inwards) ciab.ciaprb &= ~2; else ciab.ciaprb |= 2;
    ciab.ciaprb &= ~1; beam(1); ciab.ciaprb |= 1; beam(50);
}
static u16 home(u16 unit) { // to the outermost track; 0: there is no such drive
    for (u16 i = 0; i < 90; ++i) { if (!(ciaa.ciapra & 0x10)) { drive[unit].cylinder = 0; return 1; } step(0); }
    return 0;
}
static void motor_off(void) { drive_on(in_use, 0, 0); ciab.ciaprb = 0xFF; }

static u32 both(const u16 *p) { return (*(const u32 *)p & 0x55555555) << 1 | (*(const u32 *)(p + 2) & 0x55555555); }

// Goes to track n (cylinder * 2 + side), and begins to read it.
static void track_begin(u16 unit, u16 n, u16 *to) {
    drive_on(unit, 1, n & 1);
    const u8 cylinder = n >> 1;
    if (drive[unit].cylinder != cylinder) {
        while (drive[unit].cylinder < cylinder) { step(1); ++drive[unit].cylinder; }
        while (drive[unit].cylinder > cylinder) { step(0); --drive[unit].cylinder; }
        beam(280);
    }
    for (u16 i = 0; i < 60 && ciaa.ciapra & 0x20; ++i) beam(150); // up to speed
    beam(10);
    hw.dsklen = 0x4000; hw.dskpt = to; hw.adkcon = 0x7F00; hw.adkcon = 0x9500; hw.dsksync = 0x4489;
    hw.intreq = 2; hw.dmacon = 0x8210; hw.dsklen = 0x8000 | TRACK_WORDS; hw.dsklen = 0x8000 | TRACK_WORDS;
}
static u16 track_done(void) {
    u16 wait = 0;
    while (!(hw.intreqr & 2) && ++wait < 5000) beam(1);
    hw.dsklen = 0x4000; hw.dmacon = 0x0010;
    return wait < 5000;
}
// Copies the sectors wanted of track n to where they belong; says which were good.
static u16 track_sectors(const u16 *const track, u16 n, u16 first, u16 last, u8 *to) {
    u16 good = 0; const u16 want = (2 << last) - (1 << first);
    for (const u16 *p = track, *const end = track + TRACK_WORDS - 540; p < end && good != want;) {
        if (*p == 0x4489) { ++p; continue; }
        if (p != track && p[-1] != 0x4489) { ++p; continue; }
        const u32 info = both(p); const u16 s = info >> 8 & 0xFF;
        u32 sum = 0; for (u16 i = 0; i < 20; i += 2) sum ^= *(const u32 *)(p + i);
        if ((sum & 0x55555555) != both(p + 20) || info >> 24 != 0xFF || (info >> 16 & 0xFF) != n || s > 10) { ++p; continue; }
        if (s >= first && s <= last && !(good >> s & 1)) {
            const u32 *a = (const u32 *)(p + 28), *b = a + 128; u32 *out = (u32 *)(to + (u32)(s - first) * 512); sum = 0;
            for (u16 i = 128; i; --i) { const u32 x = *a++, y = *b++; sum ^= x ^ y; *out++ = (x & 0x55555555) << 1 | (y & 0x55555555); }
            if ((sum & 0x55555555) == both(p + 24)) good |= 1 << s;
        }
        p += 28 + 512;
    }
    return good;
}
static u16 read_track(u16 unit, u16 n, u16 first, u16 last, u8 *to) {
    track_begin(unit, n, tracks[0]);
    return track_done() ? track_sectors(tracks[0], n, first, last, to) : 0;
}

static u16 is_disk(u16 unit, u16 number) { // the first sector after the boot sectors says
    static u32 s[128];
    if (drive[unit].absent) return 0;
    drive_on(unit, 1, 0);
    if (!home(unit)) { drive[unit].absent = unit != 0; drive_on(unit, 0, 0); ciab.ciaprb = 0xFF; return 0; }
    for (u16 i = 0; i < 3; ++i) if (read_track(unit, 0, 2, 2, (u8 *)s)) {
        if (s[0] == 0x42544621 && s[1] >> 16 == number) { in_use = unit; return 1; }
        break;
    }
    drive_on(unit, 0, 0); ciab.ciaprb = 0xFF;
    return 0;
}

static void say(u16 what) {
    static const u16 plain[16] = {0x000, 0x888};
    flipped(); fill_page(spare, 0);
    for (u16 y = 0; y < 32; ++y) memcpy(spare + (84 + y) * ROW, kWords[what] + y * 40, 40);
    next_colours = plain; next = spare; flipped();
}
static void say_nothing(void) { // black, whatever is drawn on that page next
    static const u16 black[16];
    next_colours = black; next = spare; flipped();
}
static void find_disk(u16 number) {
    if (is_disk(in_use, number)) return;
    for (u16 asked = 0;; asked = 1) {
        for (u16 i = 0; i < 4; ++i) if (is_disk(i, number)) { if (asked) say(DISKS); return; }
        if (!asked) say(number - 1);
        for (u16 i = 0; i < 40; ++i) WaitTOF();
    }
}

// What is read comes track by track: disk_more() gives one, and has the next read meanwhile. All before `arrived` is there.
static const u8 *arrived; static u8 *coming; static u16 from_sector, sectors_left, buffer;

static void disk_begin(u16 sector, u8 *to, u32 bytes) {
    arrived = coming = to; from_sector = sector; sectors_left = (bytes + 511) >> 9; buffer = 0;
    track_begin(in_use, sector / 11, tracks[0]);
}
static void disk_more(void) {
    if (!sectors_left) return;
    const u16 n = from_sector / 11, first = from_sector % 11, last = first + sectors_left > 11 ? 10 : first + sectors_left - 1, want = (2 << last) - (1 << first), count = last - first + 1;
    const u16 *const have = tracks[buffer]; const u16 fine = track_done();
    sectors_left -= count; from_sector += count; buffer ^= 1;
    if (sectors_left) track_begin(in_use, n + 1, tracks[buffer]);
    if (!fine || (track_sectors(have, n, first, last, coming) & want) != want) { // again and again
        if (sectors_left) track_done();
        for (u16 tries = 1; (read_track(in_use, n, first, last, coming) & want) != want; ++tries) if (!(tries & 3)) home(in_use);
        if (sectors_left) track_begin(in_use, n + 1, tracks[buffer]);
    }
    coming += (u32)count * 512; arrived = coming;
}
