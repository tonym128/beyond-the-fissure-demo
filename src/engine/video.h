#pragma once

#include "types.h"
#include "video_sink.h"
#include <stdint.h>

// Another World native resolution is 320x200, 4 bits per pixel.
#define AW_PAGE_SIZE ((AW_SCREEN_WIDTH * AW_SCREEN_HEIGHT) / 2)

// Special color codes (rawgl graphics.h)
#define AW_COL_ALPHA 0x10 // OR bit3 into destination nibble
#define AW_COL_PAGE  0x11 // copy pixel from background page 0
#define AW_COL_SHADE 0x12 // Beyond the Fissure: blend half way to black, to the nearest palette colours
#define AW_COL_TINT  0x13 // the same, half way to white

#define AW_MAX_VERTICES 64

struct AWPoint {
    int16_t x, y;
};

class Resource;

class Video {
public:
    Video();
    ~Video();

    bool init();

    // Page management (rawgl model)
    uint8_t *getPagePtr(uint8_t page);
    void setWorkPagePtr(uint8_t page);
    void fillPage(uint8_t page, uint8_t color);
    void copyPage(uint8_t src, uint8_t dst, int16_t vscroll);

    // Polygon data buffer (segment + offset selected by the VM)
    void setDataBuffer(const uint8_t *dataBuf, uint16_t offset);

    void drawShape(uint8_t color, uint16_t zoom, const AWPoint &pt);
    // Beyond the Fissure: draw shapes left for right about their anchor (VM variable 0xF1).
    void setMirror(bool on) { _mirror = on; }

    // Palette handling
    void loadPalettes(const uint8_t *palBuf); // 32 palettes x 32 bytes RGB444
    void changePal(uint8_t palNum);
    void requestPal(uint8_t palNum) { _nextPal = palNum; }
    const uint16_t *getPaletteRGB565() const { return _paletteRGB565; }

    // Text
    void drawString(uint8_t color, uint16_t x, uint16_t y, uint16_t strId);

    // Display update (page: 0..3, 0xFE keep, 0xFF swap)
    void updateDisplay(uint8_t page);

    // Push the current display buffer to the physical screen
    void renderToScreen();

    // Tell `sink` about everything drawn from now on (null: nobody)
    void setSink(VideoSink *sink) { _sink = sink; }

private:
    uint8_t fetchByte();
    uint16_t fetchWord();
    int pageIndex(const uint8_t *page) const;

    void drawShapeParts(uint16_t zoom, const AWPoint &pt);
    void fillPolygon(uint8_t color, uint16_t zoom, const AWPoint &pt);
    void drawQuadStrip(uint8_t color, const AWPoint *vertices, uint8_t numVertices);

    void drawPoint(int16_t x, int16_t y, uint8_t color);
    void drawLineN(int16_t x1, int16_t x2, int16_t y, uint8_t color);
    void drawLineT(int16_t x1, int16_t x2, int16_t y, uint8_t color);
    void drawLineP(int16_t x1, int16_t x2, int16_t y, uint8_t color);
    void drawLineB(int16_t x1, int16_t x2, int16_t y, const uint8_t *blend);
    const uint8_t *blendTable(uint8_t color);
    void drawStringChar(char c, uint16_t px, uint16_t py, uint8_t color);

    inline void setNibble(uint8_t *page, int16_t x, int16_t y, uint8_t color) {
        uint32_t offset = ((uint32_t)y * AW_SCREEN_WIDTH + x) >> 1;
        if (x & 1) {
            page[offset] = (page[offset] & 0xF0) | (color & 0x0F);
        } else {
            page[offset] = (page[offset] & 0x0F) | ((color & 0x0F) << 4);
        }
    }

    uint8_t *_pages[4];      // physical buffers for page ids 0..3
    uint8_t *_buffers[3];    // [0]=work page, [1]=display page, [2]=display back
    const uint8_t *_dataBuf;
    const uint8_t *_pDataPc;
    const uint8_t *_palBuf;  // 32 palettes x 32 bytes RGB444 (part resource)
    uint8_t _nextPal;        // 0xFF == none pending
    uint8_t _currentPal;
    uint16_t _paletteRGB565[16];
    uint8_t _blend[2][16];   // for each colour, the nearest one to it blended
    bool _mirror = false;
    VideoSink *_sink = nullptr;
    bool _inShape = false;
    uint8_t _blendPal;       // the palette _blend was worked out for
};
