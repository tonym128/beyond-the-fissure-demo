// Runs the game's scripts and writes down what every picture is made of; and draws such pictures at any scale. A library for record.py.
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
typedef uint8_t u8; typedef int16_t s16; typedef uint16_t u16;
static u8 res[128][65536 + 16]; static int PART[9][4];
struct Item { int part, at, shape, x, y, z, col; bool operator<(const Item& o) const { return memcmp(this, &o, sizeof *this) < 0; } bool operator==(const Item& o) const { return !memcmp(this, &o, sizeof *this); } };
typedef std::vector<Item> List;
static std::map<List, int> number; static std::vector<const List*> lists;
// What the engine on the cartridge knows of each place in a script that draws: its number, and what becomes of it in a room:
// 0-15 a layer of tiles, 16 and on something else; + 64: it hides all that was there. vars: 1 x, 2 y, 4 size are not always the same.
static u16 site[9][65536]; static u8 used[9][65536], kind[9][65536], vars_[9][65536]; static u8 room[65536 * 9 / 8 + 1];
static u16 crc[256];
struct Key { u16 h; void add(int b) { int x = (h ^ b) & 255; h = h >> 8 ^ crc[x]; } };
struct Keys { u16 still; u16 all; u16 layer[16]; };
static int keep(const List& l) { auto r = number.emplace(l, (int)lists.size()); if (r.second) lists.push_back(&r.first->first); return r.first->second; }
struct Shown { int tick, part, pal, list, back, wait, sounds; Keys keys; s16 var[256]; };
struct Sound { int res, note, vol, chan; };
static std::vector<Shown> shown; static std::vector<Sound> sounds;
extern "C" {
int used_at(int part, int at) { return used[part][at]; }
void set_site(int part, int at, int number, int k, int v) { site[part][at] = number; kind[part][at] = k; vars_[part][at] = v; }
void init() { for (int i = 0; i < 256; ++i) { int c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? c >> 1 ^ 0xA001 : c >> 1; crc[i] = c; } }
void crc_get(int* out) { for (int i = 0; i < 256; ++i) out[i] = crc[i]; }
void set_resource(int n, const u8* d, int len) { memcpy(res[n], d, len); }
void set_part(int i, int pal, int code, int b1, int b2) { PART[i][0] = pal; PART[i][1] = code; PART[i][2] = b1; PART[i][3] = b2; }
int list_count() { return lists.size(); }
int list_size(int i) { return lists[i]->size(); }
void list_get(int i, int* out) { memcpy(out, lists[i]->data(), lists[i]->size() * sizeof(Item)); }
int list_add(const int* in, int n) { return keep(List((const Item*)in, (const Item*)in + n)); }
int shown_size() { return sizeof(Shown); }
void shown_get(void* out) { memcpy(out, shown.data(), shown.size() * sizeof(Shown)); }
int sounds_count() { return sounds.size(); }
void sounds_get(int* out) { memcpy(out, sounds.data(), sounds.size() * sizeof(Sound)); }

int record(const u8* keys, int total, int from) {
    shown.clear(); sounds.clear(); s16 var[256] = {}; var[0x54] = 0x81; var[0xBC] = 16; var[0xC6] = 128; var[0xF2] = 4000; var[0xDC] = 33;
    u16 task[64], next[64]; u8 off[64], off_next[64]; const u8* code = 0; int part = 0, wanted = 16001, pal = 0, pal_next = 255; List page[4]; Keys keys_[4]; int front = 2, back = 1, cur = 2;
    auto pg = [&](int p) { return p < 4 ? p : p == 0xFF ? back : p == 0xFE ? front : 0; };
    auto none = [&](int p) { for (auto& l : keys_[p].layer) l = 0xFFFF; keys_[p].all = 0xFFFF; };
    auto fill = [&](int p, int c) { none(p); keys_[p].still = c; page[p].assign(1, Item{part, -1, -1, 0, 0, 64, c}); };
    for (int i = 0; i < 4; ++i) fill(i, 0);
    for (int tick = 0; tick < total; ++tick) {
        if (wanted) { part = wanted == 16009 ? 8 : wanted - 16000; if (part < 0 || part > 8) return -3; code = res[PART[part][1]]; wanted = 0; var[0xE4] = 20; memset(task, 255, 128); memset(next, 255, 128); memset(off, 0, 64); memset(off_next, 0, 64); task[0] = 0; }
        for (int i = 0; i < 64; ++i) { off[i] = off_next[i]; if (next[i] != 65535) { task[i] = next[i] == 65534 ? 65535 : next[i]; next[i] = 65535; } }
        int k = keys[tick], ud = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFB] = var[0xE5] = ud; var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0; var[0xFD] = k & 15; var[0xFA] = k & 16 ? 1 : 0; var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (int i = 0; i < 64; ++i) if (!off[i] && task[i] != 65535) {
            const u8* pc = code + task[i]; u16 calls[64]; int depth = 0; task[i] = 65535;
            auto byte = [&] { return *pc++; }; auto word = [&] { pc += 2; return (u16)(pc[-2] << 8 | pc[-1]); };
            auto draw = [&](int at, int bank, int shape, int x, int y, int z) {
                int cls = kind[part][at], v = vars_[part][at]; Keys& K = keys_[cur]; if (cls & 64) { page[cur].clear(); none(cur); K.still = 0; }
                used[part][at] = 1; auto mix = [&](u16& h) { Key q{h}; q.add(site[part][at] & 255); q.add(site[part][at] >> 8); if (v & 1) q.add(x & 255), q.add(x >> 8 & 255); if (v & 2) q.add(y & 255), q.add(y >> 8 & 255); if (v & 4) q.add(z & 255), q.add(z >> 8 & 255); h = q.h; };
                if (cur == 0 || cur == 3) mix(K.still); else { mix(K.all); if ((cls & 63) < 16) mix(K.layer[cls & 15]); }
                page[cur].push_back(Item{part, at, bank << 16 | shape, x, y, z, 255}); if (page[cur].size() > 4000) page[cur].erase(page[cur].begin() + 1); };
            for (;;) {
                int at = pc - code; u8 op = byte();
                if (op & 0x80) { int s = ((op << 8 | byte()) << 1) & 0xFFFF, x = byte(), y = byte(); if (y > 199) { x += y - 199; y = 199; } draw(at, PART[part][2], s, x, y, 64); continue; }
                if (op & 0x40) {
                    int s = (word() << 1) & 0xFFFF; s16 x = byte(), y;
                    if (!(op & 0x20)) { if (!(op & 0x10)) x = x << 8 | byte(); else x = var[x]; } else if (op & 0x10) x += 256;
                    y = byte(); if (!(op & 8)) { if (!(op & 4)) y = y << 8 | byte(); else y = var[y]; }
                    int zoom = 64, bank = PART[part][2]; if ((op & 3) == 1) zoom = var[byte()]; else if ((op & 3) == 2) zoom = byte(); else if ((op & 3) == 3) bank = PART[part][3];
                    draw(at + 1, bank, s, x, y, zoom); continue;
                }
                if (op == 0x11) break;
                if (op == 6) { task[i] = pc - code; break; }
                s16* v = &var[*pc];
                switch (op) {
                case 0: ++pc; *v = word(); break;
                case 1: ++pc; *v = var[byte()]; break;
                case 2: ++pc; *v += var[byte()]; break;
                case 3: ++pc; *v += word(); break;
                case 4: { u16 t = word(); calls[depth++] = pc - code; pc = code + t; break; }
                case 5: pc = code + calls[--depth]; break;
                case 7: pc = code + word(); break;
                case 8: { u8 t = byte(); next[t & 63] = word(); break; }
                case 9: { ++pc; u16 t = word(); if (--*v) pc = code + t; break; }
                case 10: { u8 how = byte(); s16 b = var[byte()], a = byte(); if (how & 0x80) a = var[a]; else if (how & 0x40) a = a << 8 | byte(); u16 t = word();
                    bool y[8] = {b == a, b != a, b > a, b >= a, b < a, b <= a}; if (y[how & 7]) pc = code + t; break; }
                case 11: pal_next = byte(); ++pc; break;
                case 12: { u16 a = byte(), b = byte() & 63; u8 w = byte(); for (; a <= b; ++a) if (w == 2) next[a] = 65534; else if (w < 2) off_next[a] = w; break; }
                case 13: cur = pg(byte()); break;
                case 14: { int p = pg(byte()); fill(p, byte() & 15); break; }
                case 15: { int a = byte(), b = pg(byte()); if (a >= 0xFE || !((a &= 0xBF) & 0x80)) { a = pg(a); if (a != b) { keys_[b] = keys_[a]; page[b] = page[a]; if (a == 0 || a == 3) page[b].push_back(Item{part, -4, a, 0, 0, 0, 0}); } }
                    else { int f = pg(a & 3), dy = var[0xF9]; if (f != b && dy >= -199 && dy <= 199) { keys_[b] = keys_[f]; { Key q{keys_[b].all}; q.add(dy & 255); q.add(dy >> 8 & 255); keys_[b].all = q.h; } List l = page[f]; for (auto& i : l) if (i.at >= 0) i.y += dy; page[b].push_back(Item{part, -2, dy, 0, 0, 0, 0}); page[b].insert(page[b].end(), l.begin() + (l[0].at == -1), l.end()); page[b].push_back(Item{part, -3, 0, 0, 0, 0, 0}); } } break; }
                case 16: { int p = byte(); if (p != 0xFE) { if (p == 0xFF) std::swap(front, back); else front = pg(p); } if (pal_next != 255) pal = pal_next & 31, pal_next = 255; var[0xF7] = 0;
                    if (tick >= from) { Shown s; s.tick = tick; s.part = part; s.pal = pal; s.list = keep(page[front]); s.back = keep(page[0]); s.wait = var[0xFF]; s.keys = keys_[front]; s.sounds = sounds.size(); memcpy(s.var, var, 512); shown.push_back(s); } break; }
                case 18: case 26: pc += 5; break;
                case 19: ++pc; *v -= var[byte()]; break;
                case 20: ++pc; *v &= word(); break;
                case 21: ++pc; *v |= word(); break;
                case 22: ++pc; *v = (u16)*v << (word() & 15); break;
                case 23: ++pc; *v = (u16)*v >> (word() & 15); break;
                case 24: { Sound s; s.res = word(); s.note = byte(); s.vol = byte(); s.chan = byte(); if (tick >= from) sounds.push_back(s); break; }
                case 25: { u16 r = word(); if (r >= 16000) wanted = r; break; }
                default: return -4;
                }
            }
        }
    }
    return shown.size();
}

// --- drawing: x' = (x - ox) * sx / 256
struct View { int w, h, ox, oy, s; u8* out; const u8* back; };
static inline int fl(long a, long b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }
static void span(const View& v, int y, int l, int r, int c) {
    if (y < 0 || y >= v.h || l > r) return; l = std::max(l, 0); r = std::min(r, v.w - 1); u8* d = v.out + y * v.w;
    if (c < 16) for (; l <= r; ++l) d[l] = c; else if (c == 16) for (; l <= r; ++l) d[l] |= 8; else if (v.back) for (; l <= r; ++l) d[l] = v.back[y * v.w + l];
}
static void polygon(const View& v, const u8* p, int c, int px, int py, int zoom) {
    int bw = p[0] * zoom >> 6, bh = p[1] * zoom >> 6, n = p[2]; if (n < 4 || n > 100) return; int ox = px - (bw >> 1), oy = py - (bh >> 1); int xs[100], ys[100];
    for (int i = 0; i < n; ++i) { xs[i] = fl((long)(ox + (p[3 + i * 2] * zoom >> 6) - v.ox) * v.s, 256); ys[i] = fl((long)(oy + (p[4 + i * 2] * zoom >> 6) - v.oy) * v.s, 256); }
    if (n == 4 && bw == 0 && bh <= 1) { span(v, ys[0], xs[0], xs[0], c); return; }
    if (ys[n / 2 - 1] == ys[0]) { int a = *std::min_element(xs, xs + n), b = *std::max_element(xs, xs + n); span(v, ys[0], a, b, c); return; }
    for (int i = 0; i < n / 2 - 1; ++i) { int h = ys[i + 1] - ys[i]; if (h <= 0) continue; int j = n - 1 - i;
        for (int k = 0; k < h; ++k) { int y = ys[i] + k; if (y < 0 || y >= v.h) continue; int a = xs[j] + fl((long)(xs[j - 1] - xs[j]) * k, h), b = xs[i] + fl((long)(xs[i + 1] - xs[i]) * k, h); span(v, y, std::min(a, b), std::max(a, b), c); } }
}
static void shape(const View& v, const u8* bank, int at, int x, int y, int c, int zoom) {
    int kind = bank[at++]; if (kind >= 0xC0) { polygon(v, bank + at, c & 0x80 ? kind & 0x3F : c, x, y, zoom); return; } if ((kind & 0x3F) != 2) return;
    x -= bank[at] * zoom >> 6; y -= bank[at + 1] * zoom >> 6; int left = bank[at + 2]; at += 3;
    for (; left >= 0; --left) { int to = bank[at] << 8 | bank[at + 1], cx = x + (bank[at + 2] * zoom >> 6), cy = y + (bank[at + 3] * zoom >> 6); at += 4; int d = 255; if (to & 0x8000) { d = bank[at] & 0x7F; at += 2; } shape(v, bank, (to << 1) & 0xFFFF, cx, cy, d, zoom); }
}
// items: n of them, 7 numbers each; back: the picture seen through; s: 256 is the game's own size
void draw(const int* items, int n, int w, int h, int ox, int oy, int s, const u8* back, u8* out) {
    View v{w, h, ox, oy, s, out, back}; const Item* it = (const Item*)items;
    for (int i = 0; i < n; ++i) { const Item& t = it[i]; if (t.at == -1) memset(out, t.col, w * h); else if (t.at < 0) continue; else shape(v, res[t.shape >> 16], t.shape & 0xFFFF, t.x, t.y, 255, t.z); }
}

// Tiles that are nearly alike become one: the first of them in the list. n tiles of 16 bytes, most: how many dots may differ; near(i): or, how many times
// more a tile may lose. Gives which one stands for each.
int merge(const u8* t, const float* slack, int n, int most, int* rep) {
    const uint64_t* v = (const uint64_t*)t; std::vector<int> reps; std::vector<std::vector<int>> by(65);
    for (int i = 0; i < n; ++i) {
        uint64_t a = v[2 * i], b = v[2 * i + 1]; int ink = __builtin_popcountll(a | b), T = (int)(most * slack[i]), best = -1, bd = T + 1;
        for (int k = std::max(0, ink - T); k <= std::min(64, ink + T); ++k) for (int r : by[k]) { int d = __builtin_popcountll((a ^ v[2 * r]) | (b ^ v[2 * r + 1])); if (d < bd) { bd = d; best = r; if (!d) goto done; } }
        done: if (best < 0) { by[ink].push_back(i); reps.push_back(i); best = i; } rep[i] = best;
    }
    return reps.size();
}
}
