// The game on consoles for which we talk to the console ourselves: Dreamcast and Nintendo 3DS.
// It is the PC version's engine and data, like sdl/main_console.cpp.
//
// With BTF_REPLAY it plays the recorded run in replay_keys.h instead of listening to the
// controller; that is how consoles/check.py plays it from beginning to end.
#include "console.h"
#include "types.h"
#include "engine/video.h"
#include "engine/resource.h"
#include "engine/vm.h"
#include "engine/sound.h"
#include "hal/storage.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h" // kReplay[]: {count, keys}, and kReplayRuns
#endif

enum { TICKS_PER_SECOND = 50 };

static Video video;
static Resource resource;
static Sound sound(resource);

static void mix(int16_t *to, int samples) { sound.mixAudio(to, samples); }

int main(int, char **) {
    consoleInit();
    if (!Storage::init() || !video.init() || !resource.init()) { consoleExit(); return 1; }
    static VirtualMachine vm(video, resource);
    vm.init(); sound.init(); vm.attachSound(&sound);
    vm.setupPart(16001);
    consoleSound(mix);

    int before = 0;
    const uint32_t start = consoleMilliseconds();
    uint64_t ticks = 0;
#if defined(BTF_REPLAY)
    unsigned long run = 0, used = 0;
#endif
    while (consoleWork() && !vm.isHalted()) {
        // The game runs at 50 ticks a second, whatever the display does.
        int due = (int)((uint64_t)(consoleMilliseconds() - start) * TICKS_PER_SECOND / 1000 - ticks);
        if (due < 1) continue;
        if (due > 5) { ticks += due - 5; due = 5; } // it was held up: do not race to catch up
        ticks += due;
        int keys = consoleKeys();
        while (due-- > 0 && !vm.isHalted()) {
#if defined(BTF_REPLAY)
            while (run < kReplayRuns && used == kReplay[run].count) { ++run; used = 0; }
            keys = run < kReplayRuns ? (++used, kReplay[run].keys) : 0;
#endif
            if (keys & RIGHT) keys &= ~LEFT;
            if (keys & UP) keys &= ~DOWN;
            if ((keys & RESTART) && !(before & RESTART)) vm.setupPart(vm.getCurrentPart());
            before = keys;
            vm.updateInput((keys & RIGHT) ? 1 : (keys & LEFT) ? -1 : 0, (keys & UP) ? -1 : (keys & DOWN) ? 1 : 0, (keys & ACTION) != 0);
            vm.runFrame();
        }
        const uint16_t *palette = video.getPaletteRGB565(); // high and low byte swapped, whatever the processor
        uint16_t colours[16];
        for (int i = 0; i < 16; ++i) colours[i] = (uint16_t)(palette[i] >> 8 | palette[i] << 8);
        consoleShow(video.getPagePtr(0xFE), colours);
    }
    consoleExit();
    return 0;
}
