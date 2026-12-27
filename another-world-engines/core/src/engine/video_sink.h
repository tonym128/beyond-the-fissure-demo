#pragma once

#include <stdint.h>

struct AWPoint;

// Is told everything the engine draws, as it draws it, so that the same picture can be drawn again
// at another size (src/neural/hd_raster.h). Pages are the physical ones, 0 to 3.
class VideoSink {
public:
    virtual ~VideoSink() {}
    virtual void fill(int page, uint8_t color) = 0;
    // dy: rows of the 200-line screen the picture moves down by
    virtual void copy(int src, int dst, int dy) = 0;
    // blend: for AW_COL_SHADE and AW_COL_TINT the colour each colour turns into, otherwise null
    virtual void polygon(int page, uint8_t color, const uint8_t *blend, const AWPoint *v, int n) = 0;
    virtual void glyph(int page, const uint8_t *rows, int x, int y, uint8_t color) = 0;
    virtual void display(int page) = 0;
    // Around the polygons of a whole figure: its data, and where, how large (64: as it is) and which way round it is drawn
    virtual void shape(int, const uint8_t *, uint32_t, int, int, int, bool) {}
    virtual void shapeEnd() {}
};
