#pragma once

#include "types.h"

#define MEMLIST_PART_COUNT 10
#define MEMLIST_ENTRY_COUNT 150

enum ResourceType {
    RES_TYPE_SOUND   = 0,
    RES_TYPE_MUSIC   = 1,
    RES_TYPE_POLY_ANIM = 2,
    RES_TYPE_PALETTE = 3,
    RES_TYPE_BYTECODE = 4,
    RES_TYPE_POLY_CINEMATIC = 5,
    RES_TYPE_COMMON_SOUND = 6
};

enum ResourceState {
    RES_STATE_NOT_LOADED = 0,
    RES_STATE_LOADING    = 1,
    RES_STATE_LOADED     = 2
};

struct MemEntry {
    uint8_t  state;
    uint8_t  type;
    uint8_t *bufPtr;
    uint16_t unused;
    uint8_t  rankNum;
    uint8_t  bankId;
    uint32_t bankOffset;
    uint16_t packedSize;
    uint16_t unpackedSize;
};

class Resource {
public:
    Resource();
    ~Resource();

    bool init();
    void reset();

    bool loadMemList();
    bool loadPart(uint16_t partId);
    void invalidateAll();
    void invalidateRes();
    bool unpackByteKiller(const uint8_t *src, uint8_t *dst, uint32_t packedSize, uint32_t unpackedSize);
    uint8_t* loadEntry(uint16_t resourceId);
    void unloadEntry(uint16_t resourceId);


    uint8_t* getResourceBuffer(uint16_t resourceId);
    uint16_t getResourceSize(uint16_t resourceId);
    MemEntry* getEntry(uint16_t resourceId);

    uint8_t* getBytecode() const { return _segBytecode; }
    uint8_t* getCinematicPoly() const { return _segCinematic; }
    uint8_t* getPolyAnim() const { return _segPolyAnim; }
    uint8_t* getCommonSound() const { return _segCommonSound; }
    uint8_t* getPalettes() const { return _segPalettes; }

    uint16_t getCurrentPart() const { return _currentPart; }
    bool isDemoMode() const { return _isDemoMode; }

private:
    bool readBank(uint8_t bankId, uint32_t offset, uint8_t *dst, uint32_t size);

    MemEntry _memList[MEMLIST_ENTRY_COUNT];
    uint16_t _currentPart;
    bool _isDemoMode;
    uint8_t* _segPalettes;
    uint8_t* _segBytecode;
    uint8_t* _segCinematic;
    uint8_t* _segCommonSound;
    uint8_t* _segPolyAnim;

    // Pre-allocated static heap pools (allocated at boot to prevent fragmentation)
    uint8_t* _palettePool;
    uint8_t* _bytecodePool;
};



