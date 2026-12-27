#pragma once

#include "types.h"
#include "hw_config.h"


class Display {
public:
    static bool init();
    static void drawAWFrame(const uint8_t *awIndexedBuffer, const uint16_t *paletteRGB565);
    static void clear(uint16_t color = 0);
    static void setBrightness(uint8_t level);
    static uint16_t color565(uint8_t r, uint8_t g, uint8_t b);


private:
    static void initLUTs();
    static uint16_t _xMap[TFT_WIDTH];
    static uint16_t _yMap[TFT_HEIGHT];
    static bool     _lutInitialized;
};
