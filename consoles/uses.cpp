// What the scripts draw in the recorded playthrough: uses KEYS_FILE CODE_FILE... (one for each part). Nothing is drawn.
// Prints for each drawing instruction and stretch of 100 ticks: part, where the shape's number is, x, y, size, stretch, times.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <array>
#include <map>
#include <vector>
typedef uint8_t u8; typedef int16_t s16; typedef uint16_t u16;
static std::vector<u8> read(const char* n) { FILE* f = fopen(n, "rb"); if (!f) exit(2); std::vector<u8> r; int c; while ((c = fgetc(f)) != EOF) r.push_back(c); fclose(f); r.resize(r.size() + 8); return r; }

int main(int argc, char** argv) {
    std::vector<int> keys; std::vector<u8> text = read(argv[1]); text.push_back(0);
    long total = 0; for (const char* s = strchr((char*)text.data(), '='); s && (s = strchr(s + 1, '{'));) { int n, k; if (sscanf(s, "{%d,%d}", &n, &k) == 2) while (n--) keys.push_back(k), ++total; }
    std::vector<std::vector<u8>> codes; for (int i = 2; i < argc; ++i) codes.push_back(read(argv[i]));
    std::map<std::array<int, 6>, int> uses;
    s16 var[256] = {}; var[0x54] = 0x81; var[0xBC] = 16; var[0xC6] = 128; var[0xF2] = 4000; var[0xDC] = 33;
    u16 task[64], next[64]; u8 off[64], off_next[64]; const u8* code = 0; int part = 0, wanted = 16001;
    for (long tick = 0; tick < total; ++tick) {
        if (wanted) { part = wanted == 16009 ? 8 : wanted - 16000; if (part < 0 || part >= (int)codes.size()) return 3; code = codes[part].data(); wanted = 0; var[0xE4] = 20; memset(task, 255, 128); memset(next, 255, 128); memset(off, 0, 64); memset(off_next, 0, 64); task[0] = 0; }
        for (int i = 0; i < 64; ++i) { off[i] = off_next[i]; if (next[i] != 65535) { task[i] = next[i] == 65534 ? 65535 : next[i]; next[i] = 65535; } }
        int k = keys[tick], ud = k & 8 ? -1 : k & 4 ? 1 : 0;
        var[0xFB] = var[0xE5] = ud; var[0xFC] = k & 1 ? 1 : k & 2 ? -1 : 0; var[0xFD] = k & 15; var[0xFA] = k & 16 ? 1 : 0; var[0xFE] = (k & 15) | (k & 16 ? 0x80 : 0);
        for (int i = 0; i < 64; ++i) if (!off[i] && task[i] != 65535) {
            const u8* pc = code + task[i]; u16 calls[64]; int depth = 0; task[i] = 65535;
            auto byte = [&] { return *pc++; }; auto word = [&] { pc += 2; return (u16)(pc[-2] << 8 | pc[-1]); };
            for (;;) {
                int at = pc - code; u8 op = byte();
                if (op & 0x80) { ++pc; int x = byte(), y = byte(); if (y > 199) { x += y - 199; y = 199; } ++uses[{part, at, x, y, 64, (int)(tick / 100)}]; continue; }
                if (op & 0x40) {
                    pc += 2; s16 x = byte(), y;
                    if (!(op & 0x20)) { if (!(op & 0x10)) x = x << 8 | byte(); else x = var[x]; } else if (op & 0x10) x += 256;
                    y = byte(); if (!(op & 8)) { if (!(op & 4)) y = y << 8 | byte(); else y = var[y]; }
                    int zoom = 64; if ((op & 3) == 1) zoom = var[byte()]; else if ((op & 3) == 2) zoom = byte();
                    ++uses[{part, at + 1, x, y, zoom, (int)(tick / 100)}]; continue;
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
                case 12: { u16 a = byte(), b = byte() & 63; u8 w = byte(); for (; a <= b; ++a) if (w == 2) next[a] = 65534; else if (w < 2) off_next[a] = w; break; }
                case 13: ++pc; break;
                case 16: ++pc; var[0xF7] = 0; break;
                case 11: case 14: case 15: pc += 2; break;
                case 18: case 24: case 26: pc += 5; break;
                case 19: ++pc; *v -= var[byte()]; break;
                case 20: ++pc; *v &= word(); break;
                case 21: ++pc; *v |= word(); break;
                case 22: ++pc; *v = (u16)*v << (word() & 15); break;
                case 23: ++pc; *v = (u16)*v >> (word() & 15); break;
                case 25: { u16 r = word(); if (r >= 16000) wanted = r; break; }
                default: return 4;
                }
            }
        }
    }
    for (auto& u : uses) printf("%d %d %d %d %d %d %d\n", u.first[0], u.first[1], u.first[2], u.first[3], u.first[4], u.first[5], u.second);
}
