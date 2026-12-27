#include "display.h"
#include <string.h>
#include <stdio.h>

#if defined(ARDUINO)
#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX_TTGO_TDisplay : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789  _panel_instance;
    lgfx::Bus_SPI       _bus_instance;

public:
    LGFX_TTGO_TDisplay() {
        {
            auto cfg = _bus_instance.config();
            cfg.spi_host = HSPI_HOST;
            cfg.spi_mode = 0;
            cfg.freq_write = 40000000;
            cfg.freq_read  = 14000000;
            cfg.spi_3wire = true;
            cfg.use_lock = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk = TFT_PIN_SCLK;
            cfg.pin_mosi = TFT_PIN_MOSI;
            cfg.pin_miso = -1;
            cfg.pin_dc   = TFT_PIN_DC;
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();
            cfg.pin_cs           = TFT_PIN_CS;
            cfg.pin_rst          = TFT_PIN_RST;
            cfg.pin_busy         = -1;
            cfg.panel_width      = 135;
            cfg.panel_height     = 240;
            cfg.offset_x         = 52;  // TTGO T-Display 135x240 ST7789 offset
            cfg.offset_y         = 40;  // TTGO T-Display 135x240 ST7789 offset
            cfg.offset_rotation  = 0;   // Rotation is applied via tft.setRotation(1)
            cfg.dummy_read_pixel = 16;
            cfg.dummy_read_bits  = 1;
            cfg.readable         = false;
            cfg.invert           = true;  // Invert colors for TTGO T-Display IPS panel
            cfg.rgb_order        = false; // TTGO T-Display ST7789 panel configuration
            cfg.dlen_16bit       = false;
            cfg.bus_shared       = false;
            _panel_instance.config(cfg);
        }
        setPanel(&_panel_instance);
    }
};

static LGFX_TTGO_TDisplay tft;
static uint16_t lineBuffer[TFT_WIDTH];

#endif

uint16_t Display::_xMap[TFT_WIDTH];
uint16_t Display::_yMap[TFT_HEIGHT];
bool     Display::_lutInitialized = false;

void Display::initLUTs() {
    if (_lutInitialized) return;

#if ACTIVE_SCALING_MODE == SCALING_MODE_LETTERBOX
    // X Mapping for Letterbox: 216 active width mapped across 320 AW native width
    for (int x = 0; x < LETTERBOX_WIDTH; x++) {
        _xMap[x] = (x * AW_SCREEN_WIDTH) / LETTERBOX_WIDTH;
    }
    // Y Mapping for Letterbox: 135 active lines mapped across 200 AW native height
    for (int y = 0; y < LETTERBOX_HEIGHT; y++) {
        _yMap[y] = (y * AW_SCREEN_HEIGHT) / LETTERBOX_HEIGHT;
    }
#else
    // X Mapping for Stretched: 240 full width mapped across 320 AW native width
    for (int x = 0; x < TFT_WIDTH; x++) {
        _xMap[x] = (x * AW_SCREEN_WIDTH) / TFT_WIDTH;
    }
    // Y Mapping for Stretched: 135 full height mapped across 200 AW native height
    for (int y = 0; y < TFT_HEIGHT; y++) {
        _yMap[y] = (y * AW_SCREEN_HEIGHT) / TFT_HEIGHT;
    }
#endif

    _lutInitialized = true;
}

bool Display::init() {
#if defined(ARDUINO)
#if defined(TFT_PIN_PWR_EN) && TFT_PIN_PWR_EN >= 0
    // TTGO T-Display requires GPIO 14 set HIGH to enable power to the screen
    pinMode(TFT_PIN_PWR_EN, OUTPUT);
    digitalWrite(TFT_PIN_PWR_EN, HIGH);
    delay(50);
#endif
#if defined(TFT_PIN_BL) && TFT_PIN_BL >= 0
    pinMode(TFT_PIN_BL, OUTPUT);
    digitalWrite(TFT_PIN_BL, HIGH);
#endif
    initLUTs();
    tft.init();
    tft.setRotation(TFT_ROTATION);
#if defined(TFT_PIN_BL) && TFT_PIN_BL >= 0
    pinMode(TFT_PIN_BL, OUTPUT);
    digitalWrite(TFT_PIN_BL, HIGH);
#endif
    tft.fillScreen(0xF800); // Bright RED splash to confirm display init
    delay(300);
    clear(0x0000);
#else
    initLUTs();
    printf("Display::init initialized (Host Simulator Mode)\n");
#endif
    return true;
}

uint16_t Display::color565(uint8_t r, uint8_t g, uint8_t b) {
#if defined(ARDUINO)
    return tft.color565(r, g, b);
#else
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
#endif
}


void Display::clear(uint16_t color) {
#if defined(ARDUINO)
    tft.fillScreen(color);
#endif
}

void Display::setBrightness(uint8_t level) {
#if defined(ARDUINO)
    tft.setBrightness(level);
#else
    (void)level;
#endif
}

void Display::drawAWFrame(const uint8_t *awIndexedBuffer, const uint16_t *paletteRGB565) {
    if (!awIndexedBuffer || !paletteRGB565) return;
    initLUTs();

#if defined(ARDUINO)
    tft.startWrite();
#if ACTIVE_SCALING_MODE == SCALING_MODE_LETTERBOX
    for (int dy = 0; dy < LETTERBOX_HEIGHT; dy++) {
        uint16_t srcY = _yMap[dy];
        const uint8_t *srcRow = awIndexedBuffer + (srcY * AW_SCREEN_WIDTH) / 2;

        for (int dx = 0; dx < LETTERBOX_WIDTH; dx++) {
            uint16_t srcX = _xMap[dx];
            uint8_t byteVal = srcRow[srcX / 2];
            uint8_t colorIndex = (srcX & 1) ? (byteVal & 0x0F) : (byteVal >> 4);
            lineBuffer[dx] = paletteRGB565[colorIndex];
        }

        tft.pushImage(LETTERBOX_X_OFFSET, dy, LETTERBOX_WIDTH, 1, lineBuffer);
    }
#else
    for (int dy = 0; dy < TFT_HEIGHT; dy++) {
        uint16_t srcY = _yMap[dy];
        const uint8_t *srcRow = awIndexedBuffer + (srcY * AW_SCREEN_WIDTH) / 2;

        for (int dx = 0; dx < TFT_WIDTH; dx++) {
            uint16_t srcX = _xMap[dx];
            uint8_t byteVal = srcRow[srcX / 2];
            uint8_t colorIndex = (srcX & 1) ? (byteVal & 0x0F) : (byteVal >> 4);
            lineBuffer[dx] = paletteRGB565[colorIndex];
        }

        tft.pushImage(0, dy, TFT_WIDTH, 1, lineBuffer);
    }
#endif
    tft.endWrite();
#endif
}




