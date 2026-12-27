#pragma once

#include "types.h"
#include "video.h"
#include "resource.h"
#include "vm.h"
#include "sound.h"

// Another World Game Part IDs (cf. memListParts table)
#define GAME_PART_FIRST       16000
#define GAME_PART_PROTECTION  0x3E80 // 16000 - Protection screen
#define GAME_PART_INTRO       0x3E81 // 16001 - Introduction cinematic (Car, Lab, Lightning)
#define GAME_PART_WATER       0x3E82 // 16002 - Water tank / Alien Arrival
#define GAME_PART_PRISON      0x3E83 // 16003 - Cages & Prison
#define GAME_PART_CITY        0x3E84 // 16004 - City & Arena
#define GAME_PART_BATTLECHAR  0x3E85 // 16005 - Battlechar cinematic
#define GAME_PART_BATHS       0x3E86 // 16006 - Baths & Caves
#define GAME_PART_FORTRESS    0x3E87 // 16007 - Fortress / ending
#define GAME_PART_LAST        0x3E89 // 16009 - Password screen


class Game {
public:
    Game();
    ~Game();

    bool init();
    void reset();
    void startPart(uint16_t partId);

    void tick();

    Video&           getVideo()           { return _video; }
    Resource&        getResource()        { return _resource; }
    VirtualMachine&  getVirtualMachine()  { return _vm; }
    Sound&           getSound()           { return _sound; }

private:
    Video           _video;
    Resource        _resource;
    VirtualMachine  _vm;
    Sound           _sound;

    uint32_t        _lastFrameTime;
    uint32_t        _frameDelayMs;
};
