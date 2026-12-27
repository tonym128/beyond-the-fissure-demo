#pragma once

#include "neural/hd_raster.h"
#include <stdint.h>
#include <string>
#include <unordered_map>
#include <vector>

enum FigureKind { PAINTED, LIGHT, SHADOW };   // a photograph; something that shines; the shadow at someone's feet

// A figure repainted as a photograph (tools/paint_figures.py), or what else is known about it
struct SpriteFile : Sprite {
    FigureKind kind = PAINTED;
    uint64_t hash = 0;
    bool read = false, there = false;
    float share[16] = {};              // of the game's colours in it
    uint32_t palette[16] = {};         // those colours when it was painted, 0xRRGGBB
};

// Where a figure is on the screen: what the raster's owners() are numbers of
struct Drawn {
    int file = -1;
    float left = 0, top = 0;           // of its first pixel, on the game's 320x200 screen
    float across = 1, down = 1;        // its pixels to one of the game's; across is negative when it is mirrored
};

// The painted figures in a folder, found by what the game's data for them says (shapes.h)
class Sprites : public Figures {
public:
    explicit Sprites(const std::string &folder);
    // Reads them all now, not when they are first seen: about a second, and as much memory as the folder is large
    void readAll();
    size_t count() const { return _files.size(); }
    uint16_t figure(const uint8_t *data, uint32_t at, int x, int y, int zoom, bool mirror, const Sprite **sprite) override;
    void inUse(const std::vector<bool> &used) override;
    bool full() const override { return _free.empty(); }

    const std::vector<SpriteFile> &files() const { return _files; }
    const std::vector<Drawn> &drawn() const { return _drawn; }
    // The numbers that have a new meaning since the last call
    std::vector<uint16_t> news() { std::vector<uint16_t> n; n.swap(_news); return n; }

private:
    bool read(SpriteFile &f, uint64_t hash);
    std::string _folder;
    std::unordered_map<uint64_t, int> _byHash;
    std::vector<SpriteFile> _files;
    std::vector<Drawn> _drawn;
    std::unordered_map<uint64_t, uint16_t> _places;    // of a file at a place
    std::vector<uint64_t> _key;                        // in _places
    std::vector<uint16_t> _free, _news;
};
