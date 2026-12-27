#pragma once

#include "types.h"
#include <stdint.h>

// A background is known by its pixels on the engine's own 320x200 page (FNV-1a)
inline uint64_t roomHash(const uint8_t *page) {
    uint64_t h = 14695981039346656037ull;
    for (int i = 0; i < AW_PAGE_BUFFER_SIZE; ++i) h = (h ^ page[i]) * 1099511628211ull;
    return h;
}
