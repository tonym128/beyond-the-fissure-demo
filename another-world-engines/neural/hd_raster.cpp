#include "neural/hd_raster.h"
#include "neural/rooms.h"
#include "neural/workers.h"

#include <algorithm>
#include <cmath>
#include <string.h>

static const int W = AW_SCREEN_WIDTH, H = AW_SCREEN_HEIGHT;

static void unpack(const uint8_t *from, uint8_t *to) {
    for (int i = 0; i < W * H / 2; ++i) { to[2 * i] = from[i] >> 4; to[2 * i + 1] = from[i] & 15; }
}

// For each of the game's pixels, which colours the rooms of a page have there or right beside it, a bit for each:
// edges are not where the room's pixels end. Worked out once for each background.
const uint16_t *HdRaster::near(int page) {
    std::vector<uint16_t> &out = _near[page];
    if (!out.empty()) return out.data();
    out.assign(size_t(W) * H, 0);
    std::vector<uint8_t> theirs(out.size());
    std::vector<uint16_t> beside(out.size());
    for (const Room &room : _rooms[page]) {
        unpack(room.page.data(), theirs.data());
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const uint8_t *o = &theirs[size_t(y) * W + x];
            beside[y * W + x] = uint16_t(1 << o[0] | 1 << o[x ? -1 : 0] | 1 << o[x < W - 1 ? 1 : 0]);
        }
        for (int y = room.top; y < room.bottom; ++y) {
            const int at = y - room.dy;
            const uint16_t *m = &beside[size_t(at) * W], *up = at ? m - W : m, *below = at < H - 1 ? m + W : m;
            for (int x = 0; x < W; ++x) out[y * W + x] = m[x] | up[x] | below[x];
        }
    }
    return out.data();
}

void HdRaster::resize(int width, int height) {
    if (width == _w && height == _h) return;
    const auto scale = [&](auto &page) {
        std::decay_t<decltype(page)> next(size_t(width) * height, 0);
        if (_w) {
            for (int y = 0; y < height; ++y) {
                const auto *from = &page[size_t(int64_t(y) * _h / height) * _w];
                for (int x = 0; x < width; ++x) next[size_t(y) * width + x] = from[int64_t(x) * _w / width];
            }
        }
        page.swap(next);
    };
    for (auto &page : _pages) scale(page);
    for (auto &page : _owner) scale(page);
    _w = width;
    _h = height;
    _column.resize(size_t(width));
    for (int x = 0; x < width; ++x) _column[size_t(x)] = uint16_t(x * W / width);
}

void HdRaster::fill(int page, uint8_t color) {
    Workers::all().run(_h, 64, [&](int first, int end) {
        memset(&_pages[page][size_t(first) * _w], color | DRAWN, size_t(end - first) * _w);
        memset(&_owner[page][size_t(first) * _w], 0, size_t(end - first) * _w * 2);
    });
    _numbers[page].clear();
    _rooms[page].clear();
    _near[page].clear();
}

void HdRaster::copy(int src, int dst, int dy) {
    if (src == dst) return;
    const int rows = int(std::lround(double(std::abs(dy)) * _h / AW_SCREEN_HEIGHT));
    // What is on it now is the background of what is drawn next
    const bool background = _video && std::abs(dy) < AW_SCREEN_HEIGHT;
    const uint8_t keep = background ? uint8_t(~(DRAWN | DARKER | LIGHTER)) : 0xFF;
    const int down = dy > 0 ? rows : 0, from = dy < 0 ? rows : 0;
    // Bytes that are written might be anything, as far as the compiler knows: what the loops use is copied first
    Workers::all().run(_h - rows, 64, [&, keep, w = _w](int first, int end) {
        for (int y = first; y < end; ++y) {
            const uint8_t *__restrict a = &_pages[src][size_t(y + from) * w];
            uint8_t *__restrict b = &_pages[dst][size_t(y + down) * w];
            const uint8_t mask = keep;
            for (int x = 0, n = w; x < n; ++x) b[x] = a[x] & mask;
            if (_figures) memcpy(&_owner[dst][size_t(y + down) * _w], &_owner[src][size_t(y + from) * _w], size_t(_w) * 2);
        }
    });
    if (rows) for (uint16_t n : _numbers[src]) note(dst, n);
    else _numbers[dst] = _numbers[src];
    std::vector<Room> &rooms = _rooms[dst];
    _near[dst].clear();
    if (!background) { rooms.clear(); return; }
    Room room;
    const uint8_t *page = _video->getPagePtr(uint8_t(src));
    room.hash = roomHash(page);
    room.page.assign(page, page + AW_PAGE_BUFFER_SIZE);
    room.dy = dy;
    room.top = std::max(dy, 0);
    room.bottom = AW_SCREEN_HEIGHT + std::min(dy, 0);
    // Of what was there before, the strip that this one leaves free
    for (Room &old : rooms) {
        if (dy > 0) old.bottom = std::min(old.bottom, room.top);
        else if (dy < 0) old.top = std::max(old.top, room.bottom);
        else old.bottom = old.top;
    }
    rooms.erase(std::remove_if(rooms.begin(), rooms.end(), [](const Room &r) { return r.top >= r.bottom; }), rooms.end());
    if (rooms.size() > 1) rooms.erase(rooms.begin());
    rooms.push_back(std::move(room));
}

void HdRaster::span(int page, int y, int x1, int x2, uint8_t color, const uint8_t *blend) {
    x1 = std::max(x1, 0);
    x2 = std::min(x2, _w - 1);
    if (x1 > x2) return;
    uint8_t *row = &_pages[page][size_t(y) * _w];
    uint16_t *owner = &_owner[page][size_t(y) * _w];
    if (color == AW_COL_ALPHA) {
        for (int x = x1; x <= x2; ++x) row[x] |= 8 | LIGHTER;
    } else if (color == AW_COL_PAGE) {
        const uint8_t *from = &_pages[0][size_t(y) * _w];
        // Page 0 may hold another place than this page's background: the jungle that turns into a machine
        if (page == 0) return;
        const uint16_t *__restrict room = &_near[page][size_t(y * H / _h) * W], *__restrict column = _column.data();
        uint8_t *__restrict to = row;
        for (int x = x1; x <= x2; ++x) {
            const unsigned c = from[x] & (15 | TEXT);
            to[x] = uint8_t(c | (room[column[x]] >> (c & 15) & 1 ? 0 : DRAWN));
        }
        memset(owner + x1, 0, size_t(x2 - x1 + 1) * 2);
    } else if (blend) {
        for (int x = x1; x <= x2; ++x) row[x] = uint8_t(blend[row[x] & 15] | (row[x] & 0xF0) | (color == AW_COL_SHADE ? DARKER : LIGHTER));
    } else {
        memset(row + x1, (color & 15) | DRAWN, size_t(x2 - x1 + 1));
        std::fill(owner + x1, owner + x2 + 1, _now);
    }
}

// The figures there may be on a page: every one that is there, and perhaps some that have been covered since
void HdRaster::note(int page, uint16_t n) {
    std::vector<uint16_t> &all = _numbers[page];
    if (n && std::find(all.rbegin(), all.rend(), n) == all.rend()) all.push_back(n);
}

void HdRaster::shape(int page, const uint8_t *data, uint32_t at, int x, int y, int zoom, bool mirror) {
    if (!_figures) return;
    if (_figures->full()) {
        std::vector<bool> used(65536, false);
        for (const auto &p : _owner) for (uint16_t n : p) used[n] = true;
        _figures->inUse(used);
    }
    const Sprite *sprite = nullptr;
    _now = _figures->figure(data, at, x, y, zoom, mirror, &sprite);
    note(page, _now);
    if (!sprite) return;
    stamp(page, *sprite, x, y, zoom / 64.f, mirror);
    _instead = true;
}

// Its outline, in the colours the game has nearest to it; what the engine draws later covers it like anything else
void HdRaster::stamp(int page, const Sprite &s, float x, float y, float zoom, bool mirror) {
    // The game's pixel x covers x to x + 1 here (see polygon), so the point it is drawn at lies in the middle of one
    const float sx = float(_w) / AW_SCREEN_WIDTH, sy = float(_h) / AW_SCREEN_HEIGHT;
    const float left = (mirror ? x + 0.5f - (s.left + s.width / s.scale) * zoom : x + 0.5f + s.left * zoom) * sx;
    const float top = (y + 0.5f + s.top * zoom) * sy;
    const float w = s.width / s.scale * zoom * sx, h = s.height / s.scale * zoom * sy;
    if (w < 1 || h < 1) return;
    const int x1 = std::max(0, int(std::ceil(left - 0.5f))), x2 = std::min(_w, int(std::ceil(left + w - 0.5f)));
    const int y1 = std::max(0, int(std::ceil(top - 0.5f))), y2 = std::min(_h, int(std::ceil(top + h - 0.5f)));
    std::vector<int> from(size_t(std::max(x2 - x1, 0)));
    for (int i = x1; i < x2; ++i) {
        const int u = std::clamp(int((i + 0.5f - left) * s.width / w), 0, s.width - 1);
        from[size_t(i - x1)] = mirror ? s.width - 1 - u : u;
    }
    if (x2 <= x1) return;
    const int wide = x2 - x1;
    Workers::all().run(y2 - y1, 1 + 60000 / wide, [&](int first, int end) {
        std::vector<uint8_t> line(static_cast<size_t>(wide));
        int have = -1;
        for (int j = y1 + first; j < y1 + end; ++j) {
            // Its lines are larger than ours: each is spread out once and used for all that show it
            const int v = std::clamp(int((j + 0.5f - top) * s.height / h), 0, s.height - 1);
            if (v != have) {
                have = v;
                const uint8_t *cover = &s.cover[size_t(v) * s.width];
                for (int i = 0; i < wide; ++i) line[i] = cover[from[i]];
            }
            const uint8_t *__restrict c = line.data();
            uint8_t *__restrict row = &_pages[page][size_t(j) * _w + x1];
            uint16_t *__restrict owner = &_owner[page][size_t(j) * _w + x1];
            const uint16_t me = _now;
            const int n = wide;
            if (s.under) {
                for (int i = 0; i < n; ++i) owner[i] = c[i] && !(row[i] & (DRAWN | TEXT)) ? me : owner[i];
            } else {
                for (int i = 0; i < n; ++i) owner[i] = c[i] ? me : owner[i];
                for (int i = 0; i < n; ++i) row[i] = c[i] ? uint8_t((c[i] & 15) | DRAWN) : row[i];
            }
        }
    });
}

// The engine colours, in every line, all pixels from the leftmost edge to the rightmost, both included.
// A pixel is a square here, so a shape reaches half a pixel past its corners to every side; without that,
// shapes that touch would come apart and lines one pixel wide would vanish.
void HdRaster::polygon(int page, uint8_t color, const uint8_t *blend, const AWPoint *v, int n) {
    if (n < 3 || (_instead && color < 16)) return;
    int top = v[0].y, bottom = v[0].y;
    for (int i = 1; i < n; ++i) {
        top = std::min<int>(top, v[i].y);
        bottom = std::max<int>(bottom, v[i].y);
    }
    const float sx = float(_w) / AW_SCREEN_WIDTH, sy = float(_h) / AW_SCREEN_HEIGHT;
    const int first = std::max(0, int(std::ceil(top * sy - 0.5f)));
    const int last = std::min(_h - 1, int(std::floor((bottom + 1) * sy - 0.5f)));
    // A shape less than two lines high has no inside to measure a slope in: take all of it in every line.
    const bool flat = bottom - top < 2;

    const auto lines = [&](int begin, int end) { for (int y = first + begin; y < first + end; ++y) {
        const float line = std::min(std::max((y + 0.5f) / sy - 0.5f, float(top)), float(bottom));
        float left = 1e9f, right = -1e9f;
        const auto reach = [&](float x) { left = std::min(left, x); right = std::max(right, x); };
        for (int i = 0; i < n; ++i) {
            const AWPoint &a = v[i], &b = v[i + 1 == n ? 0 : i + 1];
            if (a.y == b.y || flat) {
                if (flat || a.y == line) { reach(a.x); reach(b.x); }
            } else if (line >= std::min(a.y, b.y) && line <= std::max(a.y, b.y)) {
                reach(a.x + (line - a.y) * (b.x - a.x) / float(b.y - a.y));
            }
        }
        if (left > right) continue;
        span(page, y, int(std::ceil(std::max(left * sx, -1.f) - 0.5f)),
             int(std::floor(std::min((right + 1) * sx, _w + 1.f) - 0.5f)), color, blend);
    } };
    int west = v[0].x, east = v[0].x;
    for (int i = 1; i < n; ++i) { west = std::min<int>(west, v[i].x); east = std::max<int>(east, v[i].x); }
    const float wide = std::min((east - west + 1) * sx, float(_w));
    if (last < first) return;
    if (color == AW_COL_PAGE) near(page);
    if (wide * (last - first + 1) < 200000) lines(0, last - first + 1);
    else Workers::all().run(last - first + 1, 64, lines);
}

void HdRaster::glyph(int page, const uint8_t *rows, int px, int py, uint8_t color) {
    const int x1 = px * _w / AW_SCREEN_WIDTH, x2 = (px + 8) * _w / AW_SCREEN_WIDTH;
    const int y1 = py * _h / AW_SCREEN_HEIGHT, y2 = (py + 8) * _h / AW_SCREEN_HEIGHT;
    for (int y = y1; y < std::min(y2, _h); ++y) {
        const uint8_t bits = rows[std::min(7, (y * AW_SCREEN_HEIGHT + AW_SCREEN_HEIGHT / 2) / _h - py)];
        uint8_t *row = &_pages[page][size_t(y) * _w];
        for (int x = x1; x < std::min(x2, _w); ++x) {
            const int bit = std::min(7, (x * AW_SCREEN_WIDTH + AW_SCREEN_WIDTH / 2) / _w - px);
            if (bits & (0x80 >> bit)) {
                row[x] = uint8_t((color & 15) | TEXT | DRAWN);
                _owner[page][size_t(y) * _w + x] = 0;
            }
        }
    }
}

void HdRaster::display(int page) {
    _shown = page;
    ++_pictures;
    if (_video && !_rooms[page].empty()) findScenery(page);
}

// The game also draws scenery again, such as the ends of a branch over whatever was there. Where at least 5x5 of its
// pixels are just what the room has, it is the room that is seen; in smaller spots it is chance, on him or an animal.
void HdRaster::findScenery(int page) {
    const uint8_t *now = _video->getPagePtr(uint8_t(page));
    std::vector<uint8_t> same(size_t(W) * H, 0), next(same.size()), mine(same.size()), theirs(same.size());
    unpack(now, mine.data());
    for (const Room &room : _rooms[page]) {
        unpack(room.page.data(), theirs.data());
        for (int y = room.top; y < room.bottom; ++y) {
            const uint8_t *a = &mine[size_t(y) * W], *b = &theirs[size_t(y - room.dy) * W];
            for (int x = 0; x < W; ++x) same[y * W + x] = a[x] == b[x];
        }
    }
    const uint16_t *const room = near(page);
    // Shrink by two pixels, then grow by two: along the rows, then along the columns
    for (const bool grow : {false, true}) for (const bool down : {false, true}) for (int y = 0; y < H; ++y) {
        const uint8_t *o = &same[size_t(y) * W];
        uint8_t *to = &next[size_t(y) * W];
        const auto both = [grow](int a, int b, int c, int d, int e) { return uint8_t(grow ? a | b | c | d | e : a & b & c & d & e); };
        if (down) {
            const uint8_t *a = o - std::min(y, 2) * W, *b = o - std::min(y, 1) * W, *c = o + std::min(H - 1 - y, 1) * W, *d = o + std::min(H - 1 - y, 2) * W;
            if (grow) for (int x = 0; x < W; ++x) to[x] = a[x] | b[x] | o[x] | c[x] | d[x];
            else for (int x = 0; x < W; ++x) to[x] = a[x] & b[x] & o[x] & c[x] & d[x];
        } else {
            for (int x = 0; x < W; ++x) to[x] = both(o[std::max(x - 2, 0)], o[std::max(x - 1, 0)], o[x], o[std::min(x + 1, W - 1)], o[std::min(x + 2, W - 1)]);
        }
        if (y == H - 1) same.swap(next);
    }
    std::vector<int> edge(size_t(W) + 1);                // where each of the game's columns begins
    for (int x = 0; x <= W; ++x) edge[x] = (x * _w + W - 1) / W;
    // In most places the room is as it was: skip that quickly, eight pixels at a time
    Workers::all().run(_h, 32, [&](int first, int end) { for (int y = first; y < end; ++y) {
        const int py = y * H / _h;
        uint8_t *row = &_pages[page][size_t(y) * _w];
        const uint16_t *owner = &_owner[page][size_t(y) * _w];      // a figure that is known is what it is
        for (int px = 0; px < W; ++px) {
            if (!same[py * W + px]) continue;
            const unsigned colours = room[size_t(py) * W + px];
            const int stop = edge[px + 1];
            for (int x = edge[px]; x < stop; ++x) {
                if (stop - x >= 8) {
                    uint64_t eight;
                    memcpy(&eight, row + x, 8);
                    if (!(eight & 0x2020202020202020ull)) { x += 7; continue; }
                }
                if (owner[x] || (row[x] & (DRAWN | TEXT)) != DRAWN) continue;
                if (colours >> (row[x] & 15) & 1) row[x] &= uint8_t(~(DRAWN | DARKER | LIGHTER));
            }
        }
    } });
}
