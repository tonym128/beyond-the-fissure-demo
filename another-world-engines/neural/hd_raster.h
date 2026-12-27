#pragma once

#include "engine/video.h"
#include <stdint.h>
#include <vector>

// A figure repainted as a photograph. Its place on the game's screen is counted from the point the figure is drawn at, at zoom 64.
struct Sprite {
    int width = 0, height = 0;
    float left = 0, top = 0, scale = 1;        // of its first pixel; its pixels to one of the game's
    std::vector<uint8_t> cover;                // 0: not there, else 16 + the game's own colour at that place
    std::vector<uint32_t> colours;             // 0xAABBGGRR
    bool under = false;                        // a shadow: what it falls on is still to be seen
};

// Knows figures when the engine draws them
class Figures {
public:
    virtual ~Figures() {}
    // A number for this figure in this place, or 0 if it is of no interest. sprite: what to draw in its stead, or null.
    // inUse: tells which numbers are still to be seen, for when they have run out.
    virtual uint16_t figure(const uint8_t *data, uint32_t at, int x, int y, int zoom, bool mirror, const Sprite **sprite) = 0;
    virtual void inUse(const std::vector<bool> &) {}
    virtual bool full() const { return false; }
};

// The game's four pages again, at any size: every polygon the engine draws is drawn here from the same
// corners, so its edges are sharp instead of 320x200 steps. One byte a pixel: the palette index and the flags below.
class HdRaster : public VideoSink {
public:
    static const uint8_t TEXT = 0x10;      // part of a letter
    static const uint8_t DRAWN = 0x20;     // drawn since the background was copied here
    static const uint8_t DARKER = 0x40;    // the game has laid shade, or light, over it
    static const uint8_t LIGHTER = 0x80;

    HdRaster(int width, int height) { resize(width, height); }

    // Takes the pictures along, enlarged or shrunk
    void resize(int width, int height);
    int width() const { return _w; }
    int height() const { return _h; }
    int pictures() const { return _pictures; }       // shown so far
    const uint8_t *shown() const { return _pages[_shown].data(); }
    const uint8_t *page(int n) const { return _pages[n].data(); }
    // For each pixel shown, the number that Figures gave to what was drawn there last, or 0
    const uint16_t *owners() const { return _owner[_shown].data(); }
    // Which numbers those may be
    const std::vector<uint16_t> &numbers() const { return _numbers[_shown]; }
    void setFigures(Figures *figures) { _figures = figures; }
    // The engine whose pages these are, to know backgrounds by. Without it there are none.
    void setVideo(Video *video) { _video = video; }
    // A background of a page: the engine's page as it was copied, and where. While the picture slides from
    // one place to the next there are two, one above the other.
    struct Room {
        uint64_t hash = 0;
        std::vector<uint8_t> page;
        int dy = 0;                  // rows of the 200-line screen it is moved down by
        int top = 0, bottom = 200;   // the rows of the screen it covers
    };
    const std::vector<Room> &rooms() const { return _rooms[_shown]; }

    void fill(int page, uint8_t color) override;
    void copy(int src, int dst, int dy) override;
    void polygon(int page, uint8_t color, const uint8_t *blend, const AWPoint *v, int n) override;
    void glyph(int page, const uint8_t *rows, int x, int y, uint8_t color) override;
    void display(int page) override;
    void shape(int page, const uint8_t *data, uint32_t at, int x, int y, int zoom, bool mirror) override;
    void shapeEnd() override { _now = 0; _instead = false; }

private:
    void span(int page, int y, int x1, int x2, uint8_t color, const uint8_t *blend);

    void findScenery(int page);
    const uint16_t *near(int page);
    std::vector<uint16_t> _near[4];
    std::vector<uint16_t> _column;     // which of the game's columns each of ours is in
    Video *_video = nullptr;
    std::vector<Room> _rooms[4];
    std::vector<uint8_t> _pages[4];
    void stamp(int page, const Sprite &sprite, float x, float y, float zoom, bool mirror);
    std::vector<uint16_t> _owner[4], _numbers[4];
    void note(int page, uint16_t number);
    Figures *_figures = nullptr;
    uint16_t _now = 0;             // the figure being drawn
    bool _instead = false;         // a sprite has been drawn in place of its polygons
    int _w = 0, _h = 0, _shown = 0, _pictures = 0;
};
