// Shapes: groups of groups of polygons, in the coordinates of the 320x200
// original, turned into 128x80 at the last moment so that neighbours still meet.
#include "Engine.h"

namespace raster {

uint8_t *target;
bool mirror;
const uint8_t *shades;
bool onPage0;
uint8_t page0;

static int16_t left[SCREEN_H], right[SCREEN_H];
struct Point { int16_t x, y; };

RAMFUNC(btf_copy) __attribute__((noinline, optimize("O2")))
void copy(uint8_t *to, const uint8_t *from, int bytes) {
    uint32_t *d = (uint32_t *)to, *end = (uint32_t *)(to + bytes);
    const uint32_t *s = (const uint32_t *)from;
    while (d < end) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d += 4; s += 4; }
}

void fill(uint8_t *page, uint8_t colour) {
    uint32_t w = (colour & 15) * 0x11111111u;
    for (uint32_t *p = (uint32_t *)page, *e = (uint32_t *)(page + PAGE_BYTES); p < e;) *p++ = w;
}

// A pixel of ours is 2.5 of theirs wide, and is filled if the point in its middle
// is: at 2.5 x + 0.75 in their coordinates, where pixel n reaches from n - 0.5 to
// n + 0.5. What falls between those points still gets a pixel, or legs and
// lettering would come apart.
static inline int firstRow(int y) { return y > 1 ? (y * 4 + 4) / 10 : 0; }              // (4 y - 5) / 10, rounded up
static inline int lastRow(int y) { return y < 1 ? -1 : (y * 4 - 1) / 10; }              // rounded down

RAMFUNC(btf_polygon) __attribute__((noinline, optimize("O2")))
static void polygon(const Point *v, int n, uint8_t colour) {
    int low = 0x7FFF, high = -0x7FFF;
    for (int i = 0; i < n; i++) {
        if (v[i].y < low) low = v[i].y;
        if (v[i].y > high) high = v[i].y;
    }
    int top = firstRow(low), bottom = lastRow(high);
    if (bottom >= SCREEN_H) bottom = SCREEN_H - 1;
    if (top > bottom) {             // between two rows: one line
        top = bottom = (low + high + 1) / 5;
        if (low < 0 || top >= SCREEN_H) return;
        int l = 0x7FFF, r = -0x7FFF;
        for (int i = 0; i < n; i++) {
            if (v[i].x < l) l = v[i].x;
            if (v[i].x > r) r = v[i].x;
        }
        left[top] = (int16_t)((l * 4 - 3) * 32 / 10);
        right[top] = (int16_t)((r * 4 - 3) * 32 / 10);
    } else {
        for (int y = top; y <= bottom; y++) { left[y] = 0x7FFF; right[y] = -0x7FFF; }
        const Point *a = v + n - 1;
        for (int i = 0; i < n; a = v + i++) {
            const Point *p = a, *q = v + i;
            if (p->y > q->y) { const Point *t = p; p = q; q = t; }
            int y = firstRow(p->y), end = lastRow(q->y);
            if (end > bottom) end = bottom;
            if (y > end) continue;
            int32_t x = (p->x * 4 - 3) * 6554, step = 0;                // 16.16, in our pixels
            if (p->x != q->x && p->y != q->y) {
                step = (int32_t)(q->x - p->x) * 65536 / (q->y - p->y);
                const int into = y * 10 + 3 - p->y * 4;
                if (into > 0) x += step * into / 10;
                else {              // the row's middle is just above the edge: its end counts there
                    int c = x >> 11;
                    if (c < left[y]) left[y] = (int16_t)c;
                    if (c > right[y]) right[y] = (int16_t)c;
                    if (++y > end) continue;
                    x += step * (into + 10) / 10;
                }
                if (end * 10 + 3 > q->y * 4) {      // and just below it
                    int c = (q->x * 4 - 3) * 6554 >> 11;
                    if (c < left[end]) left[end] = (int16_t)c;
                    if (c > right[end]) right[end] = (int16_t)c;
                    end--;
                }
            } else if (p->x != q->x) {              // level
                const int c = (q->x * 4 - 3) * 6554 >> 11;
                if (c < left[y]) left[y] = (int16_t)c;
                if (c > right[y]) right[y] = (int16_t)c;
            }
            for (int16_t *l = left + y, *r = right + y; y <= end; y++, l++, r++, x += step) {
                int c = x >> 11;    // 1/32 pixels
                if (c < *l) *l = (int16_t)c;
                if (c > *r) *r = (int16_t)c;
            }
        }
    }

    const uint8_t *map = colour == 0x12 ? shades : colour == 0x13 ? shades + 16 : nullptr;
    const uint8_t p = (uint8_t)((colour & 15) * 0x11);
    const uint32_t w = p * 0x01010101u;
    uint8_t *row = target + top * STRIDE;
    for (int y = top; y <= bottom; y++, row += STRIDE) {
        int x0 = (left[y] + 31 - 6) >> 5, x1 = ((right[y] + 6) >> 5) + 1;      // 6/32: half of theirs
        if (x0 >= x1) {
            if (left[y] > right[y]) continue;
            x0 = (left[y] + right[y] + 32) >> 6;
            x1 = x0 + 1;
        }
        if (x0 < 0) x0 = 0;
        if (x1 > SCREEN_W) x1 = SCREEN_W;
        if (x0 >= x1) continue;
        if (colour == 0x11) {       // what page 0 has there
            const uint8_t *from = page0 == 0xFF ? store::kept(y) : nullptr;
            for (; x0 < x1; x0++) {
                uint8_t *b = row + (x0 >> 1);
                const int s = (x0 & 1) * 4, c = from ? from[x0 >> 1] >> s & 15 : page0 & 15;
                *b = (uint8_t)((*b & (0xF0 >> s)) | c << s);
            }
            continue;
        }
        if (colour >= 16) {         // a highlight, or a shade of what is there
            for (; x0 < x1; x0++) {
                uint8_t *b = row + (x0 >> 1);
                int s = (x0 & 1) * 4, c = *b >> s & 15;
                c = map ? map[c] : c | 8;
                *b = (uint8_t)((*b & (0xF0 >> s)) | c << s);
            }
            continue;
        }
        if (x0 & 1) { uint8_t *b = row + (x0 >> 1); *b = (uint8_t)((*b & 0x0F) | (p & 0xF0)); x0++; }
        if (x1 & 1) { uint8_t *b = row + (x1 >> 1); *b = (uint8_t)((*b & 0xF0) | (p & 0x0F)); x1--; }
        uint8_t *b = row + (x0 >> 1), *e = row + (x1 >> 1);
        while (b < e && ((uintptr_t)b & 3)) *b++ = p;
        while (b + 4 <= e) { *(uint32_t *)b = w; b += 4; }
        while (b < e) *b++ = p;
    }
}

static inline const uint8_t *data(uint32_t at) {
    return store::block((uint8_t)(pack.shapes + at / BLOCK)) + at % BLOCK;
}

static inline int scaled(int v, int zoom) { return zoom == 64 ? v : v * zoom / 64; }

void shape(uint32_t at, int zoom, int x, int y, uint8_t colour) {
    if (!target) return;
    const uint8_t *p = data(at);
    if (p[0] >= 0xC0) {
        if (colour & 0x80) colour = p[0] & 0x3F;
        if (colour == 0x11 && onPage0) return;
        const int w = scaled(p[1], zoom), h = scaled(p[2], zoom), n = p[3] & 0x7F;
        const int x0 = x - w / 2, x1 = x + w / 2, y0 = y - h / 2;
        if (x0 > 319 || x1 < 0 || y0 > 199 || y + h / 2 < 0) return;
        const bool halved = p[3] & 0x80, nibbles = halved || (p[1] < 16 && p[2] < 16);
        Point v[72];
        p += 4;
        for (int i = 0; i < n; i++) {
            int dx, dy;
            if (nibbles) { dx = *p >> 4; dy = *p++ & 15; }
            else { dx = *p++; dy = *p++; }
            if (halved) { dx *= 2; dy *= 2; }
            dx = scaled(dx, zoom);
            v[i].x = (int16_t)(mirror ? x1 - dx : x0 + dx);
            v[i].y = (int16_t)(y0 + scaled(dy, zoom));
        }
        polygon(v, n, colour);
        return;
    }
    const int side = mirror ? -1 : 1, step = p[0] == 3 ? 5 : 4, n = p[3];
    x -= side * scaled(p[1], zoom);
    y -= scaled(p[2], zoom);
    for (int i = 0, k = 4; i < n; i++, k += step) {
        p = data(at) + k;           // looked up again: a child may have pushed it out
        shape((uint32_t)(p[0] | p[1] << 8) << 1, zoom, x + side * scaled(p[2], zoom), y + scaled(p[3], zoom), step == 5 ? p[4] : 0xFF);
    }
}

}  // namespace raster
