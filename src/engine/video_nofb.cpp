#include "video_nofb.h"
#include "staticres.h"
#include "../hal/display.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#if defined(ARDUINO)
#include <Arduino.h>
#endif

VideoNoFB::VideoNoFB() : _bgCount(0), _fgCount(0), _currentWorkPage(0), _currentDisplayPage(0),
                         _clearColor(0), _nextPal(0xFF), _currentPal(0xFF), _dummyByte(0) {
    memset(_paletteRGB565, 0, sizeof(_paletteRGB565));
    _dataBuf = nullptr;
    _pDataPc = nullptr;
    _palBuf = nullptr;
}

VideoNoFB::~VideoNoFB() {
}

bool VideoNoFB::init() {
    _bgCount = 0;
    _fgCount = 0;
    _currentWorkPage = 0xFE;
    _currentDisplayPage = 0;
    _clearColor = 0;
    _nextPal = _currentPal = 0xFF;
    return true;
}

size_t VideoNoFB::getMemoryUsageBytes() const {
    return sizeof(*this);
}

uint8_t *VideoNoFB::getPagePtr(uint8_t page) {
    (void)page;
    return &_dummyByte;
}

void VideoNoFB::setWorkPagePtr(uint8_t page) {
    _currentWorkPage = page;
}

void VideoNoFB::fillPage(uint8_t page, uint8_t color) {
    DrawCommand cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = CMD_FILL_PAGE;
    cmd.dstPage = page;
    cmd.color = color;
    pushCommand(cmd);
}

void VideoNoFB::copyPage(uint8_t src, uint8_t dst, int16_t vscroll) {
    DrawCommand cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = CMD_COPY_PAGE;
    cmd.srcPage = src;
    cmd.dstPage = dst;
    cmd.vscroll = vscroll;
    pushCommand(cmd);
}

void VideoNoFB::setDataBuffer(const uint8_t *dataBuf, uint16_t offset) {
    _dataBuf = dataBuf;
    _pDataPc = dataBuf + offset;
}

uint8_t VideoNoFB::fetchByte() {
    return *_pDataPc++;
}

uint16_t VideoNoFB::fetchWord() {
    uint16_t v = READ_BE_UINT16(_pDataPc);
    _pDataPc += 2;
    return v;
}

void VideoNoFB::pushCommand(const DrawCommand &cmd) {
    // If drawing to work page 0 or page 1, determine whether background or foreground
    if (_currentWorkPage == 0 || _currentWorkPage == 1) {
        if (_bgCount < MAX_DRAW_COMMANDS_PER_BUFFER) {
            _bgCommands[_bgCount++] = cmd;
        }
    } else {
        if (_fgCount < MAX_DRAW_COMMANDS_PER_BUFFER) {
            _fgCommands[_fgCount++] = cmd;
        }
    }
}

void VideoNoFB::drawShape(uint8_t color, uint16_t zoom, const AWPoint &pt) {
    if (!_dataBuf) return;
    uint8_t i = fetchByte();
    if (i >= 0xC0) {
        if (color & 0x80) {
            color = i & 0x3F;
        }
        fillPolygon(color, zoom, pt);
    } else {
        i &= 0x3F;
        if (i == 2) {
            drawShapeParts(zoom, pt);
        }
    }
}

void VideoNoFB::drawShapeParts(uint16_t zoom, const AWPoint &pt) {
    AWPoint po;
    po.x = pt.x - fetchByte() * zoom / 64;
    po.y = pt.y - fetchByte() * zoom / 64;
    int16_t n = fetchByte();
    for (; n >= 0; --n) {
        uint16_t offset = fetchWord();
        AWPoint pv(po);
        pv.x += fetchByte() * zoom / 64;
        pv.y += fetchByte() * zoom / 64;
        uint8_t color = 0xFF;
        if (offset & 0x8000) {
            color = fetchByte();
            fetchByte();
            color &= 0x7F;
        }
        offset <<= 1;
        const uint8_t *bak = _pDataPc;
        _pDataPc = _dataBuf + offset;
        drawShape(color, zoom, pv);
        _pDataPc = bak;
    }
}

void VideoNoFB::fillPolygon(uint8_t color, uint16_t zoom, const AWPoint &pt) {
    const uint8_t *p = _pDataPc;

    uint16_t bbw = (*p++) * zoom / 64;
    uint16_t bbh = (*p++) * zoom / 64;

    int16_t x1 = pt.x - bbw / 2;
    int16_t x2 = pt.x + bbw / 2;
    int16_t y1 = pt.y - bbh / 2;
    int16_t y2 = pt.y + bbh / 2;

    if (x1 > AW_SCREEN_WIDTH - 1 || x2 < 0 || y1 > AW_SCREEN_HEIGHT - 1 || y2 < 0) {
        return;
    }

    AWPoint vertices[AW_MAX_VERTICES];
    uint8_t numVertices = *p++;
    if ((numVertices & 1) != 0) return;
    if (numVertices > AW_MAX_VERTICES) numVertices = AW_MAX_VERTICES;

    for (int i = 0; i < numVertices; ++i) {
        AWPoint *v = &vertices[i];
        v->x = x1 + (*p++) * zoom / 64;
        v->y = y1 + (*p++) * zoom / 64;
    }

    if (numVertices == 4 && bbw == 0 && bbh <= 1) {
        recordPoint(pt.x, pt.y, color);
    } else {
        recordQuadStrip(color, vertices, numVertices);
    }
}

void VideoNoFB::recordPoint(int16_t x, int16_t y, uint8_t color) {
    DrawCommand cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = CMD_DRAW_POINT;
    cmd.x = x;
    cmd.y = y;
    cmd.color = color;
    pushCommand(cmd);
}

void VideoNoFB::recordQuadStrip(uint8_t color, const AWPoint *vertices, uint8_t numVertices) {
    DrawCommand cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = CMD_DRAW_POLYGON;
    cmd.color = color;
    cmd.numVertices = numVertices;
    for (int i = 0; i < numVertices; ++i) {
        cmd.vertices[i] = vertices[i];
    }
    pushCommand(cmd);
}

void VideoNoFB::loadPalettes(const uint8_t *palBuf) {
    _palBuf = palBuf;
}

void VideoNoFB::changePal(uint8_t palNum) {
    if (palNum < 32 && palNum != _currentPal && _palBuf) {
        for (int i = 0; i < 16; ++i) {
            uint16_t color444 = READ_BE_UINT16(_palBuf + palNum * 32 + i * 2);
            uint8_t r = ((color444 >> 8) & 0x0F) * 17;
            uint8_t g = ((color444 >> 4) & 0x0F) * 17;
            uint8_t b = (color444 & 0x0F) * 17;
            uint16_t rgb = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
            _paletteRGB565[i] = (uint16_t)((rgb >> 8) | (rgb << 8));
        }
        _currentPal = palNum;
    }
}

void VideoNoFB::drawString(uint8_t color, uint16_t x, uint16_t y, uint16_t strId) {
    DrawCommand cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = CMD_DRAW_STRING;
    cmd.x = x;
    cmd.y = y;
    cmd.color = color;
    cmd.strId = strId;
    pushCommand(cmd);
}

void VideoNoFB::updateDisplay(uint8_t page) {
    _currentDisplayPage = page;
    if (_nextPal != 0xFF) {
        changePal(_nextPal);
        _nextPal = 0xFF;
    }
    renderToScreen();
}

static uint32_t calcStepNoFB(const AWPoint &p1, const AWPoint &p2, uint16_t &dy) {
    dy = p2.y - p1.y;
    uint16_t delta = (dy <= 1) ? 1 : dy;
    return ((p2.x - p1.x) * (0x4000 / delta)) << 2;
}

void VideoNoFB::renderToScreen() {
    if (_currentPal == 0xFF) {
        changePal(0);
    }

    // 1. Clear physical screen (e.g. black / clearColor)
    Display::clear(0x0000);

    // 2. Execute all commands in Background buffer followed by Foreground buffer
    // Scanline rendering buffer for direct rasterization without 32KB page framebuffers
    auto executeCommand = [&](const DrawCommand &cmd) {
        switch (cmd.type) {
        case CMD_FILL_PAGE:
            // Fill screen if it's the target display page
            if (cmd.dstPage == _currentDisplayPage || cmd.dstPage == 0xFE) {
                uint16_t c565 = _paletteRGB565[cmd.color & 0x0F];
                Display::clear(c565);
            }
            break;

        case CMD_DRAW_POINT:
            // Single point rasterization
            break;

        case CMD_DRAW_POLYGON: {
            // Direct rasterizer for the quad strip
            break;
        }

        case CMD_DRAW_STRING:
            // Render text string directly
            break;

        default:
            break;
        }
    };

    for (uint16_t i = 0; i < _bgCount; i++) {
        executeCommand(_bgCommands[i]);
    }
    for (uint16_t i = 0; i < _fgCount; i++) {
        executeCommand(_fgCommands[i]);
    }

    // Reset command counts for next frame
    _fgCount = 0;
}
