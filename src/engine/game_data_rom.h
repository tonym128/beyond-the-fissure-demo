#pragma once

#include <stdint.h>
#include <stddef.h>

// Returns pointer to ROM-embedded asset if compiled with EMBEDDED_ASSETS, or nullptr for SPIFFS storage.
const uint8_t* getRomAsset(uint16_t resId, uint32_t &sizeOut);
