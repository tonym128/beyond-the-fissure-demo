#include "video.h"
#include "staticres.h"
#include "../hal/display.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#if defined(ARDUINO)
#include <Arduino.h>
#endif


// Faithful port of rawgl Video + GraphicsSoft (DOS version) to 4bpp pages.
// Copyright (C) 2004-2005 Gregory Montoir.

Video::Video() : _nextPal(0xFF), _currentPal(0xFF) {
    memset(_pages, 0, sizeof(_pages));
    memset(_buffers, 0, sizeof(_buffers));
    memset(_paletteRGB565, 0, sizeof(_paletteRGB565));
    _dataBuf = nullptr;
    _pDataPc = nullptr;
    _palBuf = nullptr;
}

Video::~Video() {
    uint8_t *freed[4] = {nullptr};
    int numFreed = 0;
    for (int i = 0; i < 4; ++i) {
        if (_pages[i]) {
            bool alreadyFreed = false;
            for (int j = 0; j < numFreed; ++j) {
                if (_pages[i] == freed[j]) {
                    alreadyFreed = true;
                    break;
                }
            }
            if (!alreadyFreed) {
                freed[numFreed++] = _pages[i];
                free(_pages[i]);
            }
            _pages[i] = nullptr;
        }
    }
}

bool Video::init() {
    // Allocate 2 high-speed physical framebuffers (Front & Back = 64 KB total)
    // preserving ~160 KB free heap for the 65 KB cinematic polygon stream and audio modules.
    int allocated = 0;
    for (int i = 0; i < 4; ++i) {
        _pages[i] = (uint8_t *)malloc(AW_PAGE_SIZE);
        if (_pages[i]) {
            memset(_pages[i], 0, AW_PAGE_SIZE);
            allocated++;
        } else {
            break;
        }
    }

    if (allocated < 2) {
#if defined(ARDUINO)
        printf("[ERROR] Video::init failed to allocate minimum 2 pages (Free Heap: %u)\n", ESP.getFreeHeap());
#endif
        return false;
    }

    for (int i = allocated; i < 4; ++i) {
        _pages[i] = _pages[i % allocated];
    }

#if defined(ARDUINO)
    printf("[VIDEO] Successfully allocated %d physical framebuffers (%d KB) | Free Heap: %u\n",
           allocated, allocated * 32, ESP.getFreeHeap());
#endif

    _buffers[2] = _pages[1];
    _buffers[1] = _pages[0];
    setWorkPagePtr(0xFE);
    _nextPal = _currentPal = 0xFF;
    return true;
}

uint8_t *Video::getPagePtr(uint8_t page) {
    if (page <= 3) {
        return _pages[page];
    }
    switch (page) {
    case 0xFE:
        return _buffers[1];
    case 0xFF:
        return _buffers[2];
    default:
        printf("[WARN] Video::getPagePtr invalid page 0x%02X\n", page);
        return _pages[0];
    }
}


int Video::pageIndex(const uint8_t *page) const {
    for (int i = 0; i < 3; ++i) if (_pages[i] == page) return i;
    return 3;
}

void Video::setWorkPagePtr(uint8_t page) {
    _buffers[0] = getPagePtr(page);
}

void Video::fillPage(uint8_t page, uint8_t color) {
    uint8_t byteVal = (color & 0x0F) | ((color & 0x0F) << 4);
    memset(getPagePtr(page), byteVal, AW_PAGE_SIZE);
    if (_sink) _sink->fill(pageIndex(getPagePtr(page)), color & 0x0F);
}

void Video::copyPage(uint8_t srcPage, uint8_t dstPage, int16_t vscroll) {
    if (srcPage >= 0xFE || (((srcPage &= ~0x40) & 0x80) == 0)) { // no vscroll
        memcpy(getPagePtr(dstPage), getPagePtr(srcPage), AW_PAGE_SIZE);
        if (_sink) _sink->copy(pageIndex(getPagePtr(srcPage)), pageIndex(getPagePtr(dstPage)), 0);
    } else {
        uint8_t *sl = getPagePtr(srcPage & 3);
        uint8_t *dl = getPagePtr(dstPage);
        if (sl != dl && vscroll >= -199 && vscroll <= 199) {
            const int32_t rowSize = AW_SCREEN_WIDTH / 2; // signed: dy may be negative
            int32_t dy = ((int32_t)vscroll * AW_SCREEN_HEIGHT) / 200; // yScale
            if (dy < 0) {
                memmove(dl, sl - dy * rowSize, (AW_SCREEN_HEIGHT + dy) * rowSize);
            } else {
                memmove(dl + dy * rowSize, sl, (AW_SCREEN_HEIGHT - dy) * rowSize);
            }
            if (_sink) _sink->copy(pageIndex(sl), pageIndex(dl), dy);
        }
    }
}

void Video::setDataBuffer(const uint8_t *dataBuf, uint16_t offset) {
    _dataBuf = dataBuf;
    _pDataPc = dataBuf + offset;
}

uint8_t Video::fetchByte() {
    return *_pDataPc++;
}

uint16_t Video::fetchWord() {
    uint16_t v = READ_BE_UINT16(_pDataPc);
    _pDataPc += 2;
    return v;
}

void Video::drawShape(uint8_t color, uint16_t zoom, const AWPoint &pt) {
    if (!_dataBuf) return;
    const bool whole = _sink && !_inShape;      // not a part of another
    if (whole) {
        _inShape = true;
        _sink->shape(pageIndex(_buffers[0]), _dataBuf, uint32_t(_pDataPc - _dataBuf), pt.x, pt.y, zoom, _mirror);
    }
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
    if (whole) {
        _inShape = false;
        _sink->shapeEnd();
    }
}

void Video::drawShapeParts(uint16_t zoom, const AWPoint &pt) {
    AWPoint po;
    const int side = _mirror ? -1 : 1;
    po.x = pt.x - side * (fetchByte() * zoom / 64);
    po.y = pt.y - fetchByte() * zoom / 64;
    int16_t n = fetchByte();
    for (; n >= 0; --n) {
        uint16_t offset = fetchWord();
        AWPoint pv(po);
        pv.x += side * (fetchByte() * zoom / 64);
        pv.y += fetchByte() * zoom / 64;
        uint8_t color = 0xFF;
        if (offset & 0x8000) {
            color = fetchByte();
            /* sprite index byte: heads/anniversary only - skipped */
            fetchByte();
            color &= 0x7F;
        }
        offset = (offset & 0x7FFF) << 1;
        const uint8_t *bak = _pDataPc;
        _pDataPc = _dataBuf + offset;
        drawShape(color, zoom, pv);
        _pDataPc = bak;
    }
}

void Video::fillPolygon(uint8_t color, uint16_t zoom, const AWPoint &pt) {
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
    if ((numVertices & 1) != 0) {
        printf("[WARN] fillPolygon odd vertex count %d\n", numVertices);
        return;
    }
    if (numVertices > AW_MAX_VERTICES) {
        numVertices = AW_MAX_VERTICES;
    }

    for (int i = 0; i < numVertices; ++i) {
        AWPoint *v = &vertices[i];
        const int dx = (*p++) * zoom / 64;
        v->x = _mirror ? x2 - dx : x1 + dx;
        v->y = y1 + (*p++) * zoom / 64;
    }

    if (_sink) {
        const bool blended = color == AW_COL_SHADE || color == AW_COL_TINT;
        _sink->polygon(pageIndex(_buffers[0]), color, blended ? blendTable(color) : nullptr, vertices, numVertices);
    }

    if (numVertices == 4 && bbw == 0 && bbh <= 1) {
        drawPoint(pt.x, pt.y, color);
    } else {
        drawQuadStrip(color, vertices, numVertices);
    }
}

void Video::drawQuadStrip(uint8_t color, const AWPoint *qsVerts, uint8_t numVertices) {
    if (numVertices < 3) return;

    int16_t minY = qsVerts[0].y;
    int16_t maxY = qsVerts[0].y;
    for (int v = 1; v < numVertices; ++v) {
        if (qsVerts[v].y < minY) minY = qsVerts[v].y;
        if (qsVerts[v].y > maxY) maxY = qsVerts[v].y;
    }

    if (minY < 0) minY = 0;
    if (maxY >= AW_SCREEN_HEIGHT) maxY = AW_SCREEN_HEIGHT - 1;
    if (minY > maxY) return;

    for (int16_t y = minY; y <= maxY; ++y) {
        int16_t minX = AW_SCREEN_WIDTH;
        int16_t maxX = -1;

        for (int v = 0; v < numVertices; ++v) {
            int nextV = (v + 1 == numVertices) ? 0 : v + 1;
            const AWPoint &p1 = qsVerts[v];
            const AWPoint &p2 = qsVerts[nextV];

            if (p1.y == p2.y) {
                if (p1.y == y) {
                    int16_t xLo = (p1.x < p2.x) ? p1.x : p2.x;
                    int16_t xHi = (p1.x > p2.x) ? p1.x : p2.x;
                    if (xLo < minX) minX = xLo;
                    if (xHi > maxX) maxX = xHi;
                }
                continue;
            }

            int16_t yLo = (p1.y < p2.y) ? p1.y : p2.y;
            int16_t yHi = (p1.y > p2.y) ? p1.y : p2.y;

            if (y >= yLo && y <= yHi) {
                int32_t x = (int32_t)p1.x + (int32_t)(y - p1.y) * (p2.x - p1.x) / (p2.y - p1.y);
                if (x < minX) minX = (int16_t)x;
                if (x > maxX) maxX = (int16_t)x;
            }
        }

        if (minX <= maxX) {
            if (minX < 0) minX = 0;
            if (maxX >= AW_SCREEN_WIDTH) maxX = AW_SCREEN_WIDTH - 1;
            if (minX <= maxX) {
                if (color == AW_COL_ALPHA) {
                    drawLineT(minX, maxX, y, color);
                } else if (color == AW_COL_PAGE) {
                    drawLineP(minX, maxX, y, color);
                } else if (color == AW_COL_SHADE || color == AW_COL_TINT) {
                    drawLineB(minX, maxX, y, blendTable(color));
                } else {
                    drawLineN(minX, maxX, y, color);
                }
            }
        }
    }
}

void Video::drawPoint(int16_t x, int16_t y, uint8_t color) {
    if (x < 0 || x >= AW_SCREEN_WIDTH || y < 0 || y >= AW_SCREEN_HEIGHT) return;
    uint8_t *page = _buffers[0];
    if (!page) return;
    if (color == AW_COL_ALPHA) {
        uint32_t offset = ((uint32_t)y * AW_SCREEN_WIDTH + x) >> 1;
        if (x & 1) {
            page[offset] |= 0x08;
        } else {
            page[offset] |= 0x80;
        }
    } else if (color == AW_COL_PAGE) {
        setNibble(page, x, y, (_pages[0][((uint32_t)y * AW_SCREEN_WIDTH + x) >> 1] >> ((x & 1) ? 0 : 4)) & 0x0F);
    } else if (color == AW_COL_SHADE || color == AW_COL_TINT) {
        drawLineB(x, x, y, blendTable(color));
    } else {
        setNibble(page, x, y, color);
    }
}

const uint8_t *Video::blendTable(uint8_t color) {
    if (_blendPal != _currentPal) {
        int rgb[16][3];
        for (int i = 0; i < 16; ++i) {
            uint16_t v = (uint16_t)((_paletteRGB565[i] >> 8) | (_paletteRGB565[i] << 8));
            rgb[i][0] = (v >> 11) * 255 / 31; rgb[i][1] = ((v >> 5) & 63) * 255 / 63; rgb[i][2] = (v & 31) * 255 / 31;
        }
        for (int t = 0; t < 2; ++t) for (int i = 0; i < 16; ++i) {
            int32_t best = 0x7FFFFFFF;
            for (int k = 0; k < 16; ++k) {
                int dr = rgb[k][0] - (rgb[i][0] + t * 255) / 2, dg = rgb[k][1] - (rgb[i][1] + t * 255) / 2, db = rgb[k][2] - (rgb[i][2] + t * 255) / 2;
                int32_t d = 3 * dr * dr + 5 * dg * dg + 2 * db * db;
                if (d < best) { best = d; _blend[t][i] = (uint8_t)k; }
            }
        }
        _blendPal = _currentPal;
    }
    return _blend[color == AW_COL_TINT];
}

void Video::drawLineB(int16_t x1, int16_t x2, int16_t y, const uint8_t *blend) {
    uint8_t *page = _buffers[0];
    for (int16_t x = x1; x <= x2; ++x) {
        uint32_t offset = ((uint32_t)y * AW_SCREEN_WIDTH + x) >> 1;
        setNibble(page, x, y, blend[(page[offset] >> ((x & 1) ? 0 : 4)) & 0x0F]);
    }
}

void Video::drawLineN(int16_t x1, int16_t x2, int16_t y, uint8_t color) {
    if (x1 > x2) { int16_t t = x1; x1 = x2; x2 = t; }
    if (y < 0 || y >= AW_SCREEN_HEIGHT) return;
    if (x1 < 0) x1 = 0;
    if (x2 >= AW_SCREEN_WIDTH) x2 = AW_SCREEN_WIDTH - 1;
    if (x1 > x2) return;
    uint8_t *page = _buffers[0];
    for (int16_t x = x1; x <= x2; ++x) {
        setNibble(page, x, y, color);
    }
}

void Video::drawLineT(int16_t x1, int16_t x2, int16_t y, uint8_t color) {
    (void)color;
    if (x1 > x2) { int16_t t = x1; x1 = x2; x2 = t; }
    if (y < 0 || y >= AW_SCREEN_HEIGHT) return;
    if (x1 < 0) x1 = 0;
    if (x2 >= AW_SCREEN_WIDTH) x2 = AW_SCREEN_WIDTH - 1;
    if (x1 > x2) return;
    uint8_t *page = _buffers[0];
    for (int16_t x = x1; x <= x2; ++x) {
        uint32_t offset = ((uint32_t)y * AW_SCREEN_WIDTH + x) >> 1;
        if (x & 1) {
            page[offset] |= 0x08;
        } else {
            page[offset] |= 0x80;
        }
    }
}

void Video::drawLineP(int16_t x1, int16_t x2, int16_t y, uint8_t color) {
    (void)color;
    if (_buffers[0] == _pages[0]) {
        return;
    }
    if (x1 > x2) { int16_t t = x1; x1 = x2; x2 = t; }
    if (y < 0 || y >= AW_SCREEN_HEIGHT) return;
    if (x1 < 0) x1 = 0;
    if (x2 >= AW_SCREEN_WIDTH) x2 = AW_SCREEN_WIDTH - 1;
    if (x1 > x2) return;
    uint8_t *dst = _buffers[0];
    const uint8_t *src = _pages[0];
    for (int16_t x = x1; x <= x2; ++x) {
        uint32_t offset = ((uint32_t)y * AW_SCREEN_WIDTH + x) >> 1;
        uint8_t c = (x & 1) ? (src[offset] & 0x0F) : (src[offset] >> 4);
        if (x & 1) {
            dst[offset] = (dst[offset] & 0xF0) | c;
        } else {
            dst[offset] = (dst[offset] & 0x0F) | (c << 4);
        }
    }
}

void Video::loadPalettes(const uint8_t *palBuf) {
    _blendPal = 0xFE; // no palette
    // Palettes are converted on demand by changePal(); keep the source handy.
    _palBuf = palBuf;
}

void Video::changePal(uint8_t palNum) {
    if (palNum < 32 && palNum != _currentPal && _palBuf) {
        for (int i = 0; i < 16; ++i) {
            uint16_t color444 = READ_BE_UINT16(_palBuf + palNum * 32 + i * 2);
            uint8_t r = ((color444 >> 8) & 0x0F) * 17;
            uint8_t g = ((color444 >> 4) & 0x0F) * 17;
            uint8_t b = (color444 & 0x0F) * 17;
            uint16_t rgb = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
            // Byte-swap for Big-Endian SPI transmission to ST7789 display controller
            _paletteRGB565[i] = (uint16_t)((rgb >> 8) | (rgb << 8));
        }
        _currentPal = palNum;
    }
}








const AWStrEntry *findString(const AWStrEntry *table, uint16_t id) {
    for (const AWStrEntry *se = table; se->id != 0xFFFF; ++se) {
        if (se->id == id) {
            return se;
        }
    }
    return 0;
}

void Video::drawString(uint8_t color, uint16_t x, uint16_t y, uint16_t strId) {
    const AWStrEntry *se = findString(AW_STRINGS_ENG, strId);
    if (!se) {
        se = findString(AW_STRINGS_DEMO, strId);
    }
    if (!se) {
        printf("[WARN] Unknown string id 0x%03X\n", strId);
        return;
    }
    const char *str = se->str;
    uint16_t xx = x;
    for (int i = 0; str[i]; ++i) {
        char c = str[i];
        if (c == '\n' || c == '\r') {
            y += 8;
            x = xx;
        } else {
            drawStringChar(c, x * 8, y, color);
            ++x;
        }
    }
}

void Video::drawStringChar(char c, uint16_t px, uint16_t py, uint8_t color) {
    if (px > AW_SCREEN_WIDTH - 8 || py > AW_SCREEN_HEIGHT - 8) {
        return;
    }
    const uint8_t *ft = AW_FONT_8X8 + (c - 0x20) * 8;
    uint8_t *page = _buffers[0];
    if (!page) return;
    if (_sink) _sink->glyph(pageIndex(page), ft, px, py, color & 0x0F);
    for (int j = 0; j < 8; ++j) {
        uint8_t ch = ft[j];
        if (!ch) continue;
        uint32_t rowOffset = ((uint32_t)(py + j) * AW_SCREEN_WIDTH) >> 1;
        for (int i = 0; i < 8; ++i) {
            if (ch & (1 << (7 - i))) {
                int16_t x = px + i;
                uint32_t offset = rowOffset + (x >> 1);
                uint8_t col = color & 0x0F;
                if (x & 1) {
                    page[offset] = (page[offset] & 0xF0) | col;
                } else {
                    page[offset] = (page[offset] & 0x0F) | (col << 4);
                }
            }
        }
    }
}

void Video::updateDisplay(uint8_t page) {
    if (page != 0xFE) {
        if (page == 0xFF) {
            uint8_t *tmp = _buffers[1];
            _buffers[1] = _buffers[2];
            _buffers[2] = tmp;
        } else {
            _buffers[1] = getPagePtr(page);
        }
    }
    if (_sink) _sink->display(pageIndex(_buffers[1]));
    if (_nextPal != 0xFF) {
        changePal(_nextPal);
        _nextPal = 0xFF;
    }
    renderToScreen();
    static uint32_t frameCount = 0;
    if (++frameCount % 50 == 0) {
        printf("[DISPLAY] 50 frames rendered! (curPal=%d)\n", _currentPal);
    }
}


void Video::renderToScreen() {
    if (_currentPal == 0xFF) {
        changePal(0);
    }
    Display::drawAWFrame(_buffers[1], _paletteRGB565);
}
