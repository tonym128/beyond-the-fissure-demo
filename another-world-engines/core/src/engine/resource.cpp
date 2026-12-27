#include "resource.h"
#include "game_data_rom.h"
#include "../hal/storage.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#if defined(ARDUINO)
#include <Arduino.h>
#endif


#include "../include/hw_config.h"

Resource::Resource() : _currentPart(0), _isDemoMode(false), _segPalettes(nullptr), _segBytecode(nullptr),
                       _segCinematic(nullptr), _segCommonSound(nullptr), _segPolyAnim(nullptr),
                       _palettePool(nullptr), _bytecodePool(nullptr) {
    memset(_memList, 0, sizeof(_memList));
}

Resource::~Resource() {
    reset();
    if (_palettePool)  { free(_palettePool);  _palettePool  = nullptr; }
    if (_bytecodePool) { free(_bytecodePool); _bytecodePool = nullptr; }
}

bool Resource::init() {
    if (!_palettePool)  _palettePool  = (uint8_t*)malloc(2048);
    if (!_bytecodePool) _bytecodePool = (uint8_t*)malloc(20480);

#if defined(ARDUINO)
    printf("[RES] Pre-allocated static pools: Pal=%p Bytecode=%p [Free Heap: %u]\n",
           _palettePool, _bytecodePool, ESP.getFreeHeap());
#endif

    bool ok = loadMemList();
    if (!ok) return false;

    bool hasBank03 = Storage::exists("bank03") || Storage::exists("/bank03");
#if defined(ACTIVE_GAME_MODE) && ACTIVE_GAME_MODE == GAME_MODE_DEMO
    _isDemoMode = true;
#elif defined(ACTIVE_GAME_MODE) && ACTIVE_GAME_MODE == GAME_MODE_FULL
    _isDemoMode = false;
#else
    // Auto-detect based on presence of full game bank03 (Prison / Level 2)
    _isDemoMode = !hasBank03;
#endif

    printf("[GAME] Running in %s Mode\n", _isDemoMode ? "1991 Shareware DEMO (Auto-Loop)" : "FULL Game (13 Levels)");
    return true;
}

void Resource::reset() {
    invalidateAll();
}

void Resource::invalidateAll() {
    // Clear all loaded resource states without freeing static pool memory or Flash ROM pointers
    for (int i = 0; i < MEMLIST_ENTRY_COUNT; i++) {
        if (_memList[i].bufPtr) {
            uint32_t sz = 0;
            if (_memList[i].bufPtr != _palettePool && _memList[i].bufPtr != _bytecodePool &&
                getRomAsset(i, sz) == nullptr) {
                free(_memList[i].bufPtr);
            }
        }
        _memList[i].bufPtr = nullptr;
        _memList[i].state = RES_STATE_NOT_LOADED;
    }
    _segPalettes = nullptr;
    _segBytecode = nullptr;
    _segCinematic = nullptr;
    _segCommonSound = nullptr;
    _segPolyAnim = nullptr;
    _currentPart = 0;
}





void Resource::invalidateRes() {
    // Mark non-reusable resources (bytecode, polygons, palettes) as stale.
    for (int i = 0; i < MEMLIST_ENTRY_COUNT; i++) {
        MemEntry &me = _memList[i];
        if (me.type <= RES_TYPE_POLY_ANIM || me.type > RES_TYPE_COMMON_SOUND) {
            me.state = RES_STATE_NOT_LOADED;
            if (me.bufPtr) {
                free(me.bufPtr);
                me.bufPtr = nullptr;
            }
        }
    }
    _segPalettes = nullptr;
    _segBytecode = nullptr;
    _segCinematic = nullptr;
    _segPolyAnim = nullptr;
    _currentPart = 0;
}

bool Resource::loadMemList() {
    uint8_t buffer[MEMLIST_ENTRY_COUNT * 20];
    if (!Storage::readFile("memlist.bin", buffer, sizeof(buffer))) {
        printf("Resource::loadMemList failed to open memlist.bin\n");
        return false;
    }

    const uint8_t *ptr = buffer;
    for (int i = 0; i < MEMLIST_ENTRY_COUNT; i++) {
        _memList[i].state = ptr[0];
        _memList[i].type = ptr[1];
        _memList[i].bufPtr = nullptr;
        _memList[i].rankNum = ptr[6];
        _memList[i].bankId = ptr[7];
        _memList[i].bankOffset = READ_BE_UINT32(ptr + 8);
        _memList[i].packedSize = READ_BE_UINT16(ptr + 14);
        _memList[i].unpackedSize = READ_BE_UINT16(ptr + 18);
        ptr += 20;

        if (_memList[i].state == 0xFF || _memList[i].bankId == 0xFF) {
            break;
        }
    }
    return true;
}




struct UnpackCtx {
    int size;
    uint32_t crc;
    uint32_t bits;
    uint8_t *dst;
    const uint8_t *src;
};

static bool nextBit(UnpackCtx *uc) {
    bool carry = (uc->bits & 1) != 0;
    uc->bits >>= 1;
    if (uc->bits == 0) {
        uc->bits = READ_BE_UINT32(uc->src); uc->src -= 4;
        uc->crc ^= uc->bits;
        carry = (uc->bits & 1) != 0;
        uc->bits = (1U << 31) | (uc->bits >> 1);
    }
    return carry;
}

static int getBits(UnpackCtx *uc, int count) {
    int bits = 0;
    for (int i = 0; i < count; ++i) {
        bits <<= 1;
        if (nextBit(uc)) {
            bits |= 1;
        }
    }
    return bits;
}

static void copyLiteral(UnpackCtx *uc, int bitsCount, int len) {
    int count = getBits(uc, bitsCount) + len + 1;
    uc->size -= count;
    if (uc->size < 0) {
        count += uc->size;
        uc->size = 0;
    }
    for (int i = 0; i < count; ++i) {
        *(uc->dst - i) = (uint8_t)getBits(uc, 8);
    }
    uc->dst -= count;
}

static void copyReference(UnpackCtx *uc, int bitsCount, int count) {
    uc->size -= count;
    if (uc->size < 0) {
        count += uc->size;
        uc->size = 0;
    }
    const int offset = getBits(uc, bitsCount);
    for (int i = 0; i < count; ++i) {
        *(uc->dst - i) = *(uc->dst - i + offset);
    }
    uc->dst -= count;
}

// ByteKiller 1.3 decompressor (Another World / Delphine Software)
bool Resource::unpackByteKiller(const uint8_t *src, uint8_t *dst,
                                 uint32_t packedSize, uint32_t unpackedSize) {
    UnpackCtx uc;
    uc.src = src + packedSize - 4;
    uc.size = READ_BE_UINT32(uc.src); uc.src -= 4;
    if ((uint32_t)uc.size > unpackedSize) {
        printf("[WARN] Unexpected unpack size %d > %d\n", uc.size, unpackedSize);
    }
    uc.dst = dst + uc.size - 1;
    uc.crc = READ_BE_UINT32(uc.src); uc.src -= 4;
    uc.bits = READ_BE_UINT32(uc.src); uc.src -= 4;
    uc.crc ^= uc.bits;
    do {
        if (!nextBit(&uc)) {
            if (!nextBit(&uc)) {
                copyLiteral(&uc, 3, 0);
            } else {
                copyReference(&uc, 8, 2);
            }
        } else {
            const int code = getBits(&uc, 2);
            switch (code) {
            case 3:
                copyLiteral(&uc, 8, 8);
                break;
            case 2:
                copyReference(&uc, 12, getBits(&uc, 8) + 1);
                break;
            case 1:
                copyReference(&uc, 10, 4);
                break;
            case 0:
                copyReference(&uc, 9, 3);
                break;
            }
        }
    } while (uc.size > 0);
    return uc.crc == 0;
}




bool Resource::readBank(uint8_t bankId, uint32_t offset, uint8_t *dst, uint32_t size) {
    char filename[32];
    snprintf(filename, sizeof(filename), "bank%02x", bankId);
    return Storage::readBankChunk(filename, offset, dst, size);
}

uint8_t* Resource::loadEntry(uint16_t resourceId) {
    if (resourceId >= MEMLIST_ENTRY_COUNT) return nullptr;
    MemEntry &entry = _memList[resourceId];
    if (entry.bankId == 0 || entry.packedSize == 0) return nullptr;

    // Fast-path: Assets mapped directly to Flash ROM (0 bytes SRAM!)
    uint32_t romSize = 0;
    const uint8_t *romData = getRomAsset(resourceId, romSize);
    if (romData) {
        entry.bufPtr = (uint8_t*)romData;
        entry.unpackedSize = romSize;
        entry.state = RES_STATE_LOADED;
        return entry.bufPtr;
    }

    char bankName[32];
    snprintf(bankName, sizeof(bankName), "bank%02x", entry.bankId);

    // Route to dedicated static pools to avoid runtime dynamic allocations
    uint8_t *targetBuf = nullptr;
    if (entry.type == RES_TYPE_PALETTE && entry.unpackedSize <= 2048) {
        targetBuf = _palettePool;
    } else if (entry.type == RES_TYPE_BYTECODE && entry.unpackedSize <= 20480) {
        targetBuf = _bytecodePool;
    }

    uint32_t allocSize = entry.unpackedSize ? entry.unpackedSize : entry.packedSize;
    if (allocSize < entry.packedSize) allocSize = entry.packedSize;

    if (!targetBuf) {
        targetBuf = (uint8_t*)malloc(allocSize + 16);
        if (!targetBuf) {
            printf("[WARN] Failed to alloc %d bytes for res %d\n", allocSize, resourceId);
            return nullptr;
        }
    }
    entry.bufPtr = targetBuf;

    // In Another World, ByteKiller compression is only used for Types 2..5 (Anim, Palette, Bytecode, Cinematic).
    // Types 0 (Sound), 1 (Music), and 6 (Common Sound / Actors) are raw bank chunks.
    bool isByteKiller = (entry.type >= RES_TYPE_POLY_ANIM &&
                         entry.type <= RES_TYPE_POLY_CINEMATIC &&
                         entry.packedSize != entry.unpackedSize);

    if (isByteKiller) {
        uint8_t *packedBuf = (uint8_t*)malloc(entry.packedSize);
        if (!packedBuf) {
            printf("[WARN] Failed to alloc %d bytes for packedBuf res %d\n", entry.packedSize, resourceId);
            if (entry.bufPtr != _palettePool && entry.bufPtr != _bytecodePool) {
                free(entry.bufPtr);
            }
            entry.bufPtr = nullptr;
            return nullptr;
        }
        if (!Storage::readBankChunk(bankName, entry.bankOffset, packedBuf, entry.packedSize)) {
            printf("[WARN] Failed to read bank %s for res %d\n", bankName, resourceId);
            free(packedBuf);
            if (entry.bufPtr != _palettePool && entry.bufPtr != _bytecodePool) {
                free(entry.bufPtr);
            }
            entry.bufPtr = nullptr;
            return nullptr;
        }
        unpackByteKiller(packedBuf, entry.bufPtr, entry.packedSize, entry.unpackedSize);
        free(packedBuf);
    } else {
        // Uncompressed: read directly
        if (!Storage::readBankChunk(bankName, entry.bankOffset, entry.bufPtr, entry.packedSize)) {
            printf("[WARN] Failed to read bank %s for res %d\n", bankName, resourceId);
            if (entry.bufPtr != _palettePool && entry.bufPtr != _bytecodePool) {
                free(entry.bufPtr);
            }
            entry.bufPtr = nullptr;
            return nullptr;
        }
    }

    entry.state = RES_STATE_LOADED;
    printf("[RES] Loaded res %d (type %d): bank=%02x packed=%d unpacked=%d ptr=%p\n",
           resourceId, entry.type, entry.bankId, entry.packedSize, entry.unpackedSize, entry.bufPtr);
    return entry.bufPtr;
}

void Resource::unloadEntry(uint16_t resourceId) {
    if (resourceId >= MEMLIST_ENTRY_COUNT) return;
    MemEntry &entry = _memList[resourceId];
    if (entry.state == RES_STATE_LOADED && entry.bufPtr) {
        uint32_t sz = 0;
        if (entry.bufPtr != _palettePool && entry.bufPtr != _bytecodePool &&
            getRomAsset(resourceId, sz) == nullptr) {
            free(entry.bufPtr);
        }
        entry.bufPtr = nullptr;
        entry.state = RES_STATE_NOT_LOADED;
    }
}






// Resource ids for each game part (cf. rawgl/fabien memListParts table):
// [part][0]=palette, [1]=bytecode, [2]=cinematic polygons, [3]=player/enemy polys
#define MEMLIST_PART_NONE 0
static const uint16_t kMemListParts[10][4] = {
    { 0x14, 0x15, 0x16, MEMLIST_PART_NONE }, // 16000 protection screens
    { 0x17, 0x18, 0x19, MEMLIST_PART_NONE }, // 16001 intro / prologue
    { 0x1A, 0x1B, 0x1C, 0x11 },              // 16002 water tank
    { 0x1D, 0x1E, 0x1F, 0x11 },              // 16003 cages & prison
    { 0x20, 0x21, 0x22, 0x11 },              // 16004 city & arena
    { 0x23, 0x24, 0x25, MEMLIST_PART_NONE }, // 16005 battlechar cinematic
    { 0x26, 0x27, 0x28, 0x11 },              // 16006 baths & caves
    { 0x29, 0x2A, 0x2B, 0x11 },              // 16007 fortress / finale
    { 0x7D, 0x7E, 0x7F, MEMLIST_PART_NONE }, // 16008 ending
    { 0x7D, 0x7E, 0x7F, MEMLIST_PART_NONE }  // 16009 password screen
};

bool Resource::loadPart(uint16_t partId) {
    if (partId < 16000 || partId > 16009) {
        printf("[WARN] loadPart invalid part id %d\n", partId);
        return false;
    }
#if defined(ARDUINO)
    printf("Loading Game Part %d [Free Heap: %u bytes]\n", partId, ESP.getFreeHeap());
#else
    printf("Loading Game Part %d\n", partId);
#endif

    _currentPart = partId;

    // Unload everything from the previous part
    invalidateAll();
    _currentPart = partId;

    const uint16_t *ids = kMemListParts[partId - 16000];

    _segPalettes   = loadEntry(ids[0]);
    _segBytecode   = loadEntry(ids[1]);
    _segCinematic  = loadEntry(ids[2]);
    if (ids[3] != MEMLIST_PART_NONE) {
        _segPolyAnim = loadEntry(ids[3]);
        if (!_segPolyAnim) {
            // Missing bank (e.g. demo data): gameplay parts will not render actors,
            // but cinematics still work. Continue gracefully.
            printf("[WARN] Part %d: player/enemy polygon bank unavailable\n", partId);
        }
    }

#if defined(ARDUINO)
    printf("Part %d loaded: Pal=%p Bytecode=%p Cin=%p Anim=%p [Free Heap: %u]\n",
           partId, (void*)_segPalettes, (void*)_segBytecode, (void*)_segCinematic,
           (void*)_segPolyAnim, ESP.getFreeHeap());
#else
    printf("Part %d loaded: Pal=%p Bytecode=%p Cin=%p Anim=%p\n",
           partId, (void*)_segPalettes, (void*)_segBytecode, (void*)_segCinematic, (void*)_segPolyAnim);
#endif

    return _segBytecode != nullptr;
}




uint8_t* Resource::getResourceBuffer(uint16_t resourceId) {
    if (resourceId >= MEMLIST_ENTRY_COUNT) return nullptr;
    return _memList[resourceId].bufPtr;
}

uint16_t Resource::getResourceSize(uint16_t resourceId) {
    if (resourceId >= MEMLIST_ENTRY_COUNT) return 0;
    return _memList[resourceId].unpackedSize;
}

MemEntry* Resource::getEntry(uint16_t resourceId) {
    if (resourceId >= MEMLIST_ENTRY_COUNT) return nullptr;
    return &_memList[resourceId];
}
