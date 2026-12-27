#include "neural/photos.h"
#include "neural/workers.h"
#include "types.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdio.h>

namespace {
std::string hex(uint64_t hash) {
    char name[20];
    snprintf(name, sizeof name, "%016llx", (unsigned long long)hash);
    return name;
}
}

Photos::Photos(const std::string &folder) : _folder(folder) {
    std::ifstream list(folder + "/rooms.txt");
    std::string line;
    while (std::getline(list, line)) {
        std::istringstream in(line);
        std::string name, part, uses;
        in >> name >> part >> uses;
        std::error_code error;
        const bool second = name.size() == 18 && name.compare(16, 2, "-2") == 0;
        if ((name.size() != 16 && !second) || !std::filesystem::is_regular_file(folder + "/" + name + ".ppm", error)) continue;
        Photo p;
        p.file = name;
        bool good = true;
        for (uint32_t &c : p.palette) {
            unsigned v = 0;
            good &= bool(in >> std::hex >> v);
            c = (v >> 11) * 255 / 31 << 16 | (v >> 5 & 63) * 255 / 63 << 8 | (v & 31) * 255 / 31;
        }
        std::ifstream page(folder + "/" + name.substr(0, 16) + ".pgm", std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(page)), {});
        if (!good || bytes.size() < AW_SCREEN_SIZE) continue;
        p.page.assign(bytes.end() - AW_SCREEN_SIZE, bytes.end());
        const uint64_t hash = strtoull(name.substr(0, 16).c_str(), nullptr, 16);
        if (second) _otherLight[hash] = hash + 1;
        _rooms.emplace(hash + second, std::move(p));
    }
    // tools/room_motion.txt: the beginning of a hash, what moves, a box, and points of the colours that do
    const auto inside = [](int x, int y) { return x >= 0 && x < 320 && y >= 0 && y < 200; };
    std::ifstream motion(folder + "/motion.txt");
    while (std::getline(motion, line)) {
        std::istringstream in(line);
        std::string name, what, box, point;
        if (line.empty() || line[0] == '#' || !(in >> name >> what >> box)) continue;
        Area a{what == "liquid" ? LIQUID : what == "stream" ? STREAM : what == "air" ? AIR : STILL, 0, 0, 0, 0, 0, 0};
        if (sscanf(box.c_str(), "%d,%d,%d,%d", &a.left, &a.top, &a.right, &a.bottom) != 4) continue;
        if (a.what == STILL || !inside(a.left, a.top) || !inside(a.right, a.bottom)) continue;
        while (in >> point) {
            if (sscanf(point.c_str(), "%d,%d", &a.x, &a.y) != 2 || !inside(a.x, a.y)) continue;
            for (const auto &r : _rooms) if (hex(r.first).compare(0, name.size(), name) == 0) _moving.emplace(r.first, a);
        }
    }
}

void Photos::readAll() {
    std::vector<uint64_t> all;
    for (const auto &r : _rooms) all.push_back(r.first);
    Workers::all().run(int(all.size()), 1, [&](int first, int end) { for (int i = first; i < end; ++i) load(all[size_t(i)]); });
}

bool Photos::load(uint64_t hash) {
    Photo &p = _rooms.at(hash);
    if (p.width) return true;
    std::ifstream in(_folder + "/" + p.file + ".ppm", std::ios::binary);
    std::string magic;
    int w = 0, h = 0, top = 0;
    in >> magic >> w >> h >> top;
    in.get();
    if (!in || magic != "P6" || w < 1 || h < 1 || w > 8192 || h > 8192 || top != 255) return false;
    std::vector<uint8_t> rgb(size_t(w) * h * 3);
    if (!in.read(reinterpret_cast<char *>(rgb.data()), std::streamsize(rgb.size()))) return false;
    p.pixels.resize(size_t(w) * h);
    for (size_t i = 0; i < p.pixels.size(); ++i)
        p.pixels[i] = uint32_t(rgb[i * 3 + 2]) << 16 | uint32_t(rgb[i * 3 + 1]) << 8 | rgb[i * 3];
    // The shapes that move, softened inwards from their edges so that nothing else is drawn along
    const auto range = _moving.equal_range(hash);
    std::vector<uint8_t> kind(AW_SCREEN_SIZE, 0);
    for (auto it = range.first; it != range.second; ++it) {
        const Area &a = it->second;
        const uint8_t colour = p.page[size_t(a.y) * 320 + a.x];
        for (int y = a.top; y <= a.bottom; ++y) for (int x = a.left; x <= a.right; ++x)
            if (p.page[size_t(y) * 320 + x] == colour) kind[size_t(y) * 320 + x] = a.what;
        p.moves = true;
    }
    if (p.moves) {
        std::vector<float> much(AW_SCREEN_SIZE);
        for (int y = 0; y < 200; ++y) for (int x = 0; x < 320; ++x) {
            const int reach = kind[y * 320 + x] == STREAM ? 1 : 4;
            int in = 0, all = 0;
            for (int j = -reach; j <= reach; ++j) for (int i = -reach; i <= reach; ++i, ++all)
                in += kind[std::clamp(y + j, 0, 199) * 320 + std::clamp(x + i, 0, 319)] == kind[y * 320 + x];
            much[y * 320 + x] = kind[y * 320 + x] ? std::max(0.f, 2.f * in / all - 1.f) : 0;
        }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const float fx = std::clamp((x + 0.5f) * 320 / w - 0.5f, 0.f, 318.99f), fy = std::clamp((y + 0.5f) * 200 / h - 0.5f, 0.f, 198.99f);
            const int i = int(fy) * 320 + int(fx), near = int(fy + 0.5f) * 320 + int(fx + 0.5f);
            const float a = fx - int(fx), b = fy - int(fy);
            const float m = (much[i] * (1 - a) + much[i + 1] * a) * (1 - b) + (much[i + 320] * (1 - a) + much[i + 321] * a) * b;
            uint32_t &c = p.pixels[size_t(y) * w + x];
            c = (c & 0xFFFFFF) | uint32_t(kind[near] << 6 | int(m * 63)) << 24;
        }
    }
    p.width = w;
    p.height = h;
    return true;
}

const Photo *Photos::find(uint64_t hash, const uint8_t *page, bool *exact, const uint8_t (*palette)[3]) {
    *exact = _rooms.count(hash);
    uint64_t which = hash;
    if (!*exact) {
        const auto known = _nearest.find(hash);
        if (known != _nearest.end()) {
            which = known->second;
        } else {
            int best = AW_SCREEN_SIZE * 9 / 10;        // less in common than this is another place
            which = 0;
            for (const auto &r : _rooms) {
                if (r.second.file.size() != 16) continue;
                int same = 0;
                for (int i = 0; i < AW_SCREEN_SIZE; ++i) same += r.second.page[i] == (page[i / 2] >> (i & 1 ? 0 : 4) & 15);
                if (same > best) { best = same; which = r.first; }
            }
            _nearest[hash] = which;
        }
        if (!which) return nullptr;
    }
    const auto other = _otherLight.find(which);
    if (other != _otherLight.end() && palette) {
        // How far the colours are from those it was painted in, however much they are faded
        const auto far = [&](const Photo &p) {
            float was[48], now[48], a = 1e-6f, b = 1e-6f, both = 0;
            for (int i = 0; i < 48; ++i) {
                was[i] = std::pow(float(p.palette[i / 3] >> (16 - i % 3 * 8) & 255) / 255, 2.2f);
                now[i] = std::pow(float(palette[i / 3][i % 3]) / 255, 2.2f);
                a += was[i] * was[i]; b += now[i] * now[i]; both += was[i] * now[i];
            }
            return -both / std::sqrt(a * b);
        };
        if (far(_rooms.at(other->second)) < far(_rooms.at(which)) && load(other->second)) return &_rooms.at(other->second);
    }
    return load(which) ? &_rooms.at(which) : nullptr;
}
