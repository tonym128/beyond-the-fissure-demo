#include "game_data_rom.h"

// In standard SPIFFS distribution mode, assets are loaded dynamically from flash partition.
// This function returns nullptr so the engine reads from SPIFFS data files.
const uint8_t* getRomAsset(uint16_t resId, uint32_t &sizeOut) {
    (void)resId;
    sizeOut = 0;
    return nullptr;
}
