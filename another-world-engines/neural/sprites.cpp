#include "neural/sprites.h"
#include "neural/shapes.h"
#include "neural/workers.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdio.h>

// index.txt: a figure's hash and "painted", "light" or "shadow" in each line. <hash>.sprite: one line of text,
// "sprite 1 WIDTH HEIGHT LEFT TOP SCALE", then 16 colours (RGB), then WIDTH x HEIGHT x RGBA, then as many of Sprite::cover
Sprites::Sprites(const std::string &folder) : _folder(folder), _drawn(65536), _key(65536, 0) {
    std::ifstream list(folder + "/index.txt");
    std::string line, name, kind;
    while (std::getline(list, line)) {
        std::istringstream in(line);
        if (!(in >> name >> kind) || name.size() != 16) continue;
        const uint64_t hash = strtoull(name.c_str(), nullptr, 16);
        if (_byHash.count(hash)) continue;
        SpriteFile f;
        f.hash = hash;
        f.kind = kind == "light" ? LIGHT : kind == "shadow" ? SHADOW : PAINTED;
        _byHash[hash] = int(_files.size());
        _files.push_back(std::move(f));
    }
    for (int i = 65535; i > 0; --i) _free.push_back(uint16_t(i));
}

bool Sprites::read(SpriteFile &f, uint64_t hash) {
    char name[32];
    snprintf(name, sizeof name, "/%016llx.sprite", (unsigned long long)hash);
    std::ifstream in(_folder + name, std::ios::binary);
    std::string magic;
    int version = 0;
    in >> magic >> version >> f.width >> f.height >> f.left >> f.top >> f.scale;
    in.get();
    if (!in || magic != "sprite" || version != 1 || f.width < 1 || f.height < 1 || f.width > 8192 || f.height > 8192 || !(f.scale > 0)) return false;
    uint8_t rgb[48];
    const size_t n = size_t(f.width) * f.height;
    f.colours.resize(n);
    f.cover.resize(n);
    in.read(reinterpret_cast<char *>(rgb), 48);
    in.read(reinterpret_cast<char *>(f.colours.data()), std::streamsize(n * 4));
    if (!in.read(reinterpret_cast<char *>(f.cover.data()), std::streamsize(n))) return false;
    size_t of[16] = {}, all = 0;
    for (uint8_t c : f.cover) if (c) { ++of[c & 15]; ++all; }
    for (int i = 0; i < 16; ++i) {
        f.palette[i] = uint32_t(rgb[i * 3]) << 16 | uint32_t(rgb[i * 3 + 1]) << 8 | rgb[i * 3 + 2];
        f.share[i] = all ? float(of[i]) / float(all) : 0;
    }
    f.under = f.kind == SHADOW;
    return all > 0;
}

void Sprites::readAll() {
    Workers::all().run(int(_files.size()), 4, [&](int first, int end) {
        for (int i = first; i < end; ++i) {
            SpriteFile &f = _files[size_t(i)];
            if (f.kind != LIGHT && !f.read) { f.read = true; f.there = read(f, f.hash); }
        }
    });
}

uint16_t Sprites::figure(const uint8_t *data, uint32_t at, int x, int y, int zoom, bool mirror, const Sprite **sprite) {
    uint64_t hash = 14695981039346656037ull;
    hashShape(data, at, hash);
    const auto known = _byHash.find(hash);
    if (known == _byHash.end() || _free.empty()) return 0;
    SpriteFile &f = _files[size_t(known->second)];
    if (f.kind != LIGHT) {
        if (!f.read) { f.read = true; f.there = read(f, hash); }
        if (!f.there) return 0;
        *sprite = &f;
    }
    const uint64_t key = (uint64_t(known->second) << 1 | mirror) << 48 ^ uint64_t(uint16_t(x)) << 32 ^ uint64_t(uint16_t(y)) << 16 ^ uint16_t(zoom);
    uint16_t &number = _places[key];
    if (!number) {
        number = _free.back();
        _free.pop_back();
        _key[number] = key;
        _news.push_back(number);
        Drawn &d = _drawn[number];
        const float size = float(zoom) / 64;
        d.file = known->second;
        d.down = f.scale / size;
        d.across = mirror ? -d.down : d.down;
        d.left = float(x) + 0.5f + (mirror ? -f.left : f.left) * size;
        d.top = float(y) + 0.5f + f.top * size;
    }
    return number;
}

void Sprites::inUse(const std::vector<bool> &used) {
    for (int i = 65535; i > 0; --i) {
        if (used[size_t(i)] || _drawn[size_t(i)].file < 0) continue;
        _places.erase(_key[size_t(i)]);
        _drawn[size_t(i)] = Drawn();
        _free.push_back(uint16_t(i));
    }
}
