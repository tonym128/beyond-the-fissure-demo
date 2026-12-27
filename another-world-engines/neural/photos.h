#pragma once

#include <map>
#include <stdint.h>
#include <string>
#include <vector>

enum Moves { STILL, LIQUID, STREAM, AIR };   // lakes; lava and water running down; mist and heat

// A photograph on the screen: moved down by dy, and seen from row top to bottom of the screen's 200
struct Photo;
struct PhotoLayer {
    const Photo *photo;
    bool exact;                // it is of this very room, not of one like it
    int dy, top, bottom;
};

// Backgrounds repainted as photographs (tools/repaint_rooms.py). Each is found by the room's own picture.
struct Photo {
    std::vector<uint32_t> pixels;      // 0xMMBBGGRR; M: what moves here (2 bits, Moves) and how much (6 bits)
    int width = 0, height = 0;
    uint32_t palette[16];              // the colours the room had when it was painted, 0xRRGGBB
    bool moves = false;
    std::string file;                  // <hash>, or <hash>-2 for the same room in another light
    std::vector<uint8_t> page;         // the room as the game drew it, 320x200 palette indices
};

class Photos {
public:
    // Reads <hash>.pgm and rooms.txt; the photographs themselves are read when they are first needed
    explicit Photos(const std::string &folder);
    // Reads them all now, not when they are first seen: the game would stumble
    void readAll();
    size_t count() const { return _rooms.size(); }
    // The photograph for a page of the engine; null if none is near enough. exact: it is of this very room.
    // Of a room that was painted in several lights it is the one nearest to these 16 colours of the game (red, green, blue).
    const Photo *find(uint64_t hash, const uint8_t *page, bool *exact, const uint8_t (*palette)[3] = nullptr);

private:
    bool load(uint64_t hash);
    struct Area { Moves what; int left, top, right, bottom, x, y; };   // x, y: a pixel of the colour that moves
    std::multimap<uint64_t, Area> _moving;
    std::string _folder;
    std::map<uint64_t, Photo> _rooms;
    std::map<uint64_t, uint64_t> _otherLight;     // a room's hash, and where its second photograph is in _rooms
    std::map<uint64_t, uint64_t> _nearest;   // pages that are no room of their own; 0: like none
};
