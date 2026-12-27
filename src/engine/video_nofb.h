#pragma once

#include "types.h"
#include "video.h"
#include <stdint.h>

// Command types recorded into the background and foreground draw list
enum DrawCmdType : uint8_t {
    CMD_FILL_PAGE = 0,
    CMD_COPY_PAGE,
    CMD_DRAW_POLYGON,
    CMD_DRAW_POINT,
    CMD_DRAW_STRING
};

#pragma pack(push, 1)
struct DrawCommand {
    DrawCmdType type;
    uint8_t color;
    uint8_t srcPage;
    uint8_t dstPage;
    int16_t vscroll;
    uint16_t x, y;
    uint16_t strId;
    uint8_t numVertices;
    AWPoint vertices[16]; // Most Another World polygons are 4-10 vertices (max 16)
};
#pragma pack(pop)

#define MAX_DRAW_COMMANDS_PER_BUFFER 64

class VideoNoFB {
public:
    VideoNoFB();
    ~VideoNoFB();

    bool init();

    // Page management
    uint8_t *getPagePtr(uint8_t page);
    void setWorkPagePtr(uint8_t page);
    void fillPage(uint8_t page, uint8_t color);
    void copyPage(uint8_t src, uint8_t dst, int16_t vscroll);

    // Polygon data buffer (segment + offset selected by the VM)
    void setDataBuffer(const uint8_t *dataBuf, uint16_t offset);
    void drawShape(uint8_t color, uint16_t zoom, const AWPoint &pt);

    // Palette handling
    void loadPalettes(const uint8_t *palBuf);
    void changePal(uint8_t palNum);
    void requestPal(uint8_t palNum) { _nextPal = palNum; }
    const uint16_t *getPaletteRGB565() const { return _paletteRGB565; }

    // Text
    void drawString(uint8_t color, uint16_t x, uint16_t y, uint16_t strId);

    // Display update
    void updateDisplay(uint8_t page);

    // Direct render all background + foreground commands to the physical screen
    void renderToScreen();

    // Stats
    size_t getBgCommandCount() const { return _bgCount; }
    size_t getFgCommandCount() const { return _fgCount; }
    size_t getMemoryUsageBytes() const;

private:
    uint8_t fetchByte();
    uint16_t fetchWord();

    void drawShapeParts(uint16_t zoom, const AWPoint &pt);
    void fillPolygon(uint8_t color, uint16_t zoom, const AWPoint &pt);
    void recordQuadStrip(uint8_t color, const AWPoint *vertices, uint8_t numVertices);
    void recordPoint(int16_t x, int16_t y, uint8_t color);

    void pushCommand(const DrawCommand &cmd);

    // Active command buffers for Background and Foreground
    DrawCommand _bgCommands[MAX_DRAW_COMMANDS_PER_BUFFER];
    DrawCommand _fgCommands[MAX_DRAW_COMMANDS_PER_BUFFER];
    uint16_t    _bgCount;
    uint16_t    _fgCount;

    uint8_t  _currentWorkPage;
    uint8_t  _currentDisplayPage;
    uint8_t  _clearColor;

    const uint8_t *_dataBuf;
    const uint8_t *_pDataPc;
    const uint8_t *_palBuf;
    uint8_t _nextPal;
    uint8_t _currentPal;
    uint16_t _paletteRGB565[16];

    // Dummy mini-buffer for compatibility queries (0 bytes framebuffers)
    uint8_t _dummyByte;
};
