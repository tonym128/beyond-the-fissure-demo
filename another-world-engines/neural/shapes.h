#pragma once

#include <stdint.h>
#include <vector>

// A whole figure as the game's data has it: its pieces, and a name made of everything it consists of, so that the same
// pose is known again in whatever part of the game and at whatever size it is drawn
struct ShapePiece {
    uint8_t colour;
    std::vector<float> x, y;       // from the point it is drawn at, at zoom 64
};
struct Shape {
    uint64_t hash = 14695981039346656037ull;
    std::vector<ShapePiece> pieces;
};

inline void readShape(const uint8_t *data, uint32_t at, Shape &s, float x = 0, float y = 0, uint8_t colour = 0xFF, int depth = 0) {
    const auto add = [&s](uint8_t b) { s.hash = (s.hash ^ b) * 1099511628211ull; };
    const uint8_t *p = data + at;
    const uint8_t kind = *p++;
    if (kind >= 0xC0) {
        ShapePiece piece;
        piece.colour = colour & 0x80 ? kind & 0x3F : colour;
        const int w = *p++, h = *p++, n = *p++;
        add(piece.colour); add(uint8_t(w)); add(uint8_t(h)); add(uint8_t(n));
        for (int i = 0; i < n; ++i, p += 2) {
            add(p[0]); add(p[1]);
            piece.x.push_back(x - w / 2.f + p[0]);
            piece.y.push_back(y - h / 2.f + p[1]);
        }
        if (n >= 3) s.pieces.push_back(piece);
    } else if ((kind & 0x3F) == 2 && depth < 8) {
        x -= *p++;
        y -= *p++;
        for (int n = *p++; n >= 0; --n) {
            const uint16_t next = uint16_t(p[0] << 8 | p[1]);
            const float dx = p[2], dy = p[3];
            add(p[2]); add(p[3]);
            p += 4;
            uint8_t c = 0xFF;
            if (next & 0x8000) { c = p[0] & 0x7F; p += 2; }
            readShape(data, uint32_t(next & 0x7FFF) << 1, s, x + dx, y + dy, c, depth + 1);
        }
    }
}

// Only its name, which takes no memory
inline void hashShape(const uint8_t *data, uint32_t at, uint64_t &hash, uint8_t colour = 0xFF, int depth = 0) {
    const auto add = [&hash](uint8_t b) { hash = (hash ^ b) * 1099511628211ull; };
    const uint8_t *p = data + at;
    const uint8_t kind = *p++;
    if (kind >= 0xC0) {
        add(colour & 0x80 ? kind & 0x3F : colour);
        for (int i = 0, n = 3 + 2 * p[2]; i < n; ++i) add(p[i]);
    } else if ((kind & 0x3F) == 2 && depth < 8) {
        p += 2;
        for (int n = *p++; n >= 0; --n) {
            const uint16_t next = uint16_t(p[0] << 8 | p[1]);
            add(p[2]); add(p[3]);
            p += 4;
            uint8_t c = 0xFF;
            if (next & 0x8000) { c = p[0] & 0x7F; p += 2; }
            hashShape(data, uint32_t(next & 0x7FFF) << 1, hash, c, depth + 1);
        }
    }
}
