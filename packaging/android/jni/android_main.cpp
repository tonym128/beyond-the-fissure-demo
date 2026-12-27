// The engine for the Android app: the PC version's, with its data inside. Java has the window, the
// buttons and the sound output (src/.../Game.java), and calls these.
//
// With BTF_REPLAY it plays the recorded run in replay_keys.h instead of listening to the buttons.
#include <jni.h>
#include <string.h>
#include <mutex>

#include "types.h"
#include "engine/video.h"
#include "engine/resource.h"
#include "engine/vm.h"
#include "engine/sound.h"
#include "hal/storage.h"
#if defined(BTF_REPLAY)
#include "replay_keys.h"
#endif

enum { WIDTH = 320, HEIGHT = 200 };
enum { RIGHT = 1, LEFT = 2, DOWN = 4, UP = 8, ACTION = 16 };

struct Machine {
    Video video;
    Resource resource;
    VirtualMachine vm;
    Sound sound;
    Machine() : vm(video, resource), sound(resource) {}
};
static Machine *game;
static std::mutex lock; // the VM may start sounds and free samples while the sound thread mixes
#if defined(BTF_REPLAY)
static size_t run, used;
#endif

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_beyondthefissure_game_Game_start(JNIEnv *, jclass, jint part) {
    std::lock_guard<std::mutex> hold(lock);
    delete game;
    game = new Machine;
    if (!Storage::init() || !game->video.init() || !game->resource.init()) { delete game; game = nullptr; return false; }
    game->vm.init(); game->sound.init(); game->vm.attachSound(&game->sound);
    game->vm.setupPart((uint16_t)part);
#if defined(BTF_REPLAY)
    run = used = 0;
#endif
    return true;
}

// Plays `ticks` fiftieths of a second and gives the picture. Returns the part being played, or 0 at the end.
JNIEXPORT jint JNICALL Java_com_beyondthefissure_game_Game_play(JNIEnv *env, jclass, jint ticks, jint keys, jintArray picture) {
    std::lock_guard<std::mutex> hold(lock);
    if (!game) return 0;
    while (ticks-- > 0 && !game->vm.isHalted()) {
#if defined(BTF_REPLAY)
        while (run < kReplayRuns && used == kReplay[run].count) { ++run; used = 0; }
        keys = run < kReplayRuns ? (++used, kReplay[run].keys) : 0;
#endif
        game->vm.updateInput((keys & RIGHT) ? 1 : (keys & LEFT) ? -1 : 0, (keys & UP) ? -1 : (keys & DOWN) ? 1 : 0, (keys & ACTION) != 0);
        game->vm.runFrame();
    }
    const uint8_t *page = game->video.getPagePtr(0xFE);
    const uint16_t *palette = game->video.getPaletteRGB565(); // high and low byte swapped
    jint colours[16];
    for (int i = 0; i < 16; ++i) {
        const uint16_t c = (uint16_t)(palette[i] >> 8 | palette[i] << 8);
        colours[i] = (jint)(0xFF000000u | (uint32_t)((c >> 11) * 255 / 31) << 16 | (uint32_t)((c >> 5 & 63) * 255 / 63) << 8 | (uint32_t)((c & 31) * 255 / 31));
    }
    static jint pixels[WIDTH * HEIGHT];
    for (int i = 0; i < WIDTH * HEIGHT / 2; ++i) { pixels[i * 2] = colours[page[i] >> 4]; pixels[i * 2 + 1] = colours[page[i] & 15]; }
    env->SetIntArrayRegion(picture, 0, WIDTH * HEIGHT, pixels);
    return game->vm.isHalted() ? 0 : game->vm.getCurrentPart();
}

// The next samples of the sound: 16 bits, one channel, 44100 a second.
JNIEXPORT void JNICALL Java_com_beyondthefissure_game_Game_mix(JNIEnv *env, jclass, jshortArray out) {
    static jshort buffer[4096];
    int n = env->GetArrayLength(out);
    if (n > 4096) n = 4096;
    {
        std::lock_guard<std::mutex> hold(lock);
        if (game) game->sound.mixAudio(buffer, n); else memset(buffer, 0, sizeof buffer);
    }
    env->SetShortArrayRegion(out, 0, n, buffer);
}

}
