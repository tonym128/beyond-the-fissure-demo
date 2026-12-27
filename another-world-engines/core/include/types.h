#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint8_t  uint8;
typedef int8_t   int8;
typedef uint16_t uint16;
typedef int16_t  int16;
typedef uint32_t uint32;
typedef int32_t  int32;

// Original Another World native internal resolution
#define AW_SCREEN_WIDTH   320
#define AW_SCREEN_HEIGHT  200
#define AW_SCREEN_SIZE    (AW_SCREEN_WIDTH * AW_SCREEN_HEIGHT)
#define AW_PAGE_BUFFER_SIZE ((AW_SCREEN_WIDTH * AW_SCREEN_HEIGHT) / 2) // 4-bit per pixel indexed = 32,000 bytes

// Target Screen Resolution for TTGO T-Display (1.14" ST7789 135x240 / Landscape 240x135)
#define TFT_WIDTH   240
#define TFT_HEIGHT  135

// Letterbox rendering bounds on 240x135
// 320x200 scaled to fit 135 height: (135 * 320 / 200) = 216 x 135 (centered with 12px left/right borders)
// Or scaled to fit 240 width: 240 x 135 full screen
#define LETTERBOX_WIDTH   216
#define LETTERBOX_HEIGHT  135
#define LETTERBOX_X_OFFSET ((TFT_WIDTH - LETTERBOX_WIDTH) / 2) // 12 pixels left and right
#define LETTERBOX_Y_OFFSET 0


// Number of polygon vertices buffer
#define MAX_VERTICES 50

struct Point2D {
    int16_t x;
    int16_t y;
};

struct ColorRGB565 {
    uint16_t value;
};

// Big-Endian read helpers for Another World bytecode and data chunks
static inline uint16_t READ_BE_UINT16(const uint8_t *ptr) {
    return ((uint16_t)ptr[0] << 8) | (uint16_t)ptr[1];
}

static inline int16_t READ_BE_INT16(const uint8_t *ptr) {
    return (int16_t)READ_BE_UINT16(ptr);
}

static inline uint32_t READ_BE_UINT32(const uint8_t *ptr) {
    return ((uint32_t)ptr[0] << 24) | ((uint32_t)ptr[1] << 16) |
           ((uint32_t)ptr[2] << 8)  | (uint32_t)ptr[3];
}
