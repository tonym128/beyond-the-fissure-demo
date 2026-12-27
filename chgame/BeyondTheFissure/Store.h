#pragma once
#include "Engine.h"
namespace store {
bool begin();               // false: no card, or not our file on it
bool part(uint8_t n);
void tick();
#ifdef BTF_KIT
bool demo();                // the file has the prologue and Stage 1 only
#else
inline bool demo() { return false; }
#endif
}
namespace board { [[noreturn]] void cardGone(); }

// For tools/play_chgame.py, which reads it out of the emulator.
#ifdef BTF_KIT
#define SEEN                    // nobody looks from outside
#else
#define SEEN volatile
#endif
struct Stats {
    uint32_t magic, ticks, shown, skipped, reads, writes, slots, worstTick, busy, stack, behind, part, done, sum;
    uint32_t partTime[8], partTicks[8], partShown[8], partReads[8], partBehind[8];
};
extern SEEN Stats stats;
