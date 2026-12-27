// The game on consoles that have SDL2: PSP, PS Vita, Switch, Wii, GameCube, Wii U, PlayStation 2, Xbox.
// It is the PC version's engine and data, with a controller instead of a keyboard.
//
// With BTF_REPLAY it plays the recorded run in replay_keys.h instead of listening to the
// controller; that is how consoles/check.py plays it from beginning to end.
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "types.h"
#include "engine/video.h"
#include "engine/resource.h"
#include "engine/vm.h"
#include "engine/sound.h"
#include "hal/storage.h"
#if defined(__PSP__)
#include <pspkernel.h>
#include <psppower.h>
#endif
#if defined(__PS2__)
#include <kernel.h>
// SDL gets the disc, USB and hard disk ready before main(), and waits for them: half a minute of black. Everything is in the program, so nothing is needed.
extern "C" { void init_ps2_filesystem_driver() {} void deinit_ps2_filesystem_driver() {} bool waitUntilDeviceIsReady(char *) { return true; } }
#endif
#if defined(NXDK)
#include <hal/audio.h>
#include <hal/video.h>
#include <xboxkrnl/xboxkrnl.h>
#endif
#if defined(BTF_REPLAY)
#include "replay_keys.h" // kReplay[]: {count, keys}, and kReplayRuns
#endif

enum { WIDTH = 320, HEIGHT = 200, TICKS_PER_SECOND = 50 };
enum { RIGHT = 1, LEFT = 2, DOWN = 4, UP = 8, ACTION = 16, RESTART = 32 };

static SDL_GameController *pad;
static SDL_Joystick *stick;

static void openPad() {
    for (int i = 0; i < SDL_NumJoysticks() && !pad && !stick; ++i) {
        if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);
        else stick = SDL_JoystickOpen(i);
    }
}

static int fromStick(int x, int y) {
    const int dead = 12000;
    return (x > dead ? RIGHT : x < -dead ? LEFT : 0) | (y > dead ? DOWN : y < -dead ? UP : 0);
}

static int readPad() {
    int k = 0;
    if (pad) {
        static const struct { SDL_GameControllerButton button; int key; } map[] = {
            {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, RIGHT}, {SDL_CONTROLLER_BUTTON_DPAD_LEFT, LEFT},
            {SDL_CONTROLLER_BUTTON_DPAD_DOWN, DOWN}, {SDL_CONTROLLER_BUTTON_DPAD_UP, UP},
            {SDL_CONTROLLER_BUTTON_A, ACTION}, {SDL_CONTROLLER_BUTTON_X, ACTION}, {SDL_CONTROLLER_BUTTON_START, ACTION},
            {SDL_CONTROLLER_BUTTON_B, UP}, {SDL_CONTROLLER_BUTTON_Y, UP}, {SDL_CONTROLLER_BUTTON_BACK, RESTART}};
        for (size_t i = 0; i < sizeof map / sizeof *map; ++i) if (SDL_GameControllerGetButton(pad, map[i].button)) k |= map[i].key;
        k |= fromStick(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY));
    } else if (stick) {
        if (SDL_JoystickNumHats(stick) > 0) {
            const int h = SDL_JoystickGetHat(stick, 0);
            k |= (h & SDL_HAT_RIGHT ? RIGHT : 0) | (h & SDL_HAT_LEFT ? LEFT : 0) | (h & SDL_HAT_DOWN ? DOWN : 0) | (h & SDL_HAT_UP ? UP : 0);
        }
        if (SDL_JoystickNumAxes(stick) > 1) k |= fromStick(SDL_JoystickGetAxis(stick, 0), SDL_JoystickGetAxis(stick, 1));
        if (SDL_JoystickGetButton(stick, 0)) k |= ACTION;
        if (SDL_JoystickGetButton(stick, 1)) k |= UP;
    }
    if (k & RIGHT) k &= ~LEFT;
    if (k & UP) k &= ~DOWN;
    return k;
}

#if !defined(NXDK)
static void audioCallback(void *user, Uint8 *stream, int len) {
    ((Sound *)user)->mixAudio((int16_t *)stream, len / (int)sizeof(int16_t));
}
#endif

#if defined(NXDK)
// SDL's sound here waits to be told that a buffer was played, by both outputs, analogue and digital. xemu never plays the
// digital one, so it is never told. Instead this looks at which buffer the sound chip is playing, and keeps some ahead.
enum { SOUND_BUFFERS = 32, SOUND_FRAMES = 512, SOUND_AHEAD = 7 }; // as many as the chip has; 7 of them are 75 ms
static int16_t *soundBuffers;
static unsigned soundNext;

static void feedSound(Sound &sound) {
    if (!soundBuffers) return;
    static uint32_t at = 1 << 16; // between two of the game's samples, 16.16: it mixes for 44100 Hz, the chip plays 48000
    static int16_t from, to;
    const unsigned playing = *(volatile uint8_t *)0xFEC00114;
    while ((soundNext - playing) % SOUND_BUFFERS < SOUND_AHEAD) {
        int16_t *out = soundBuffers + soundNext * SOUND_FRAMES * 2;
        for (int i = 0; i < SOUND_FRAMES; ++i) {
            for (; at >= 1 << 16; at -= 1 << 16) { from = to; sound.mixAudio(&to, 1); }
            const int16_t v = (int16_t)(from + ((to - from) * (int32_t)(at >> 2) >> 14));
            *out++ = v; *out++ = v;
            at += (uint32_t)((44100ull << 16) / 48000);
        }
        XAudioProvideSamples((unsigned char *)(soundBuffers + soundNext * SOUND_FRAMES * 2), SOUND_FRAMES * 4, FALSE);
        soundNext = (soundNext + 1) % SOUND_BUFFERS;
    }
}

static void openSound(Sound &sound) {
    XAudioInit(16, 2, NULL, NULL);
    soundBuffers = (int16_t *)MmAllocateContiguousMemoryEx(SOUND_BUFFERS * SOUND_FRAMES * 4, 0, 0x03FFAFFF, 0, PAGE_READWRITE | PAGE_WRITECOMBINE);
    feedSound(sound);
    if (soundBuffers) XAudioPlay();
}
#endif

static void fail(const char *what) {
    SDL_Log("%s: %s", what, SDL_GetError());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Beyond the Fissure", what, NULL);
    exit(1);
}

int main(int, char **) {
#if defined(__PSP__)
    scePowerSetClockFrequency(333, 333, 166);
#endif
#if defined(__PS2__)
    ChangeThreadPriority(GetThreadId(), 64); // below the sound's thread: the most urgent one runs until it waits, and this one hardly does
#endif
#if defined(NXDK)
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
#endif
#if defined(NXDK)
    const Uint32 withSound = 0; // its own, above
#else
    const Uint32 withSound = SDL_INIT_AUDIO;
#endif
    if (SDL_Init(SDL_INIT_VIDEO | withSound | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0) fail("SDL_Init");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_DisplayMode mode;
    if (SDL_GetDesktopDisplayMode(0, &mode) != 0) { mode.w = 640; mode.h = 480; }
    SDL_Window *window = SDL_CreateWindow("Beyond the Fissure", 0, 0, mode.w, mode.h, SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN);
    if (!window) fail("SDL_CreateWindow");
    SDL_ShowCursor(SDL_DISABLE); // the Wii has one
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
    if (!renderer) fail("SDL_CreateRenderer");
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
    if (!texture) fail("SDL_CreateTexture");
#if defined(__PS2__)
    SDL_SetTextureColorMod(texture, 128, 128, 128); // its graphics chip counts 128 as 1, and SDL gives it 255: twice as bright
#endif
    // As large as fits. Not SDL_RenderSetLogicalSize: some of these SDL ports get its offsets wrong.
    int w = mode.w, h = mode.h;
    SDL_GetRendererOutputSize(renderer, &w, &h);
#if defined(__PS2__)
    h = 448; // SDL says 480, and shows 448
#endif
    SDL_Rect where = {0, 0, w, w * HEIGHT / WIDTH};
    if (where.h > h) { where.h = h; where.w = h * WIDTH / HEIGHT; }
    where.x = (w - where.w) / 2; where.y = (h - where.h) / 2;

    static Video video;
    static Resource resource;
    if (!Storage::init() || !video.init() || !resource.init()) fail("the game's data");
    static VirtualMachine vm(video, resource);
    static Sound sound(resource);
    vm.init(); sound.init(); vm.attachSound(&sound);

#if defined(NXDK)
    const SDL_AudioDeviceID audio = 0;
    openSound(sound);
#else
    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = 44100; // what Sound mixes for
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audioCallback;
    want.userdata = &sound;
    const SDL_AudioDeviceID audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);
#endif

    vm.setupPart(16001);
    openPad();
    static uint32_t pixels[WIDTH * HEIGHT];
    int before = 0;
    uint32_t start = SDL_GetTicks();
    uint64_t ticks = 0;
#if defined(BTF_REPLAY)
    size_t run = 0, used = 0;
#endif
    for (bool running = true; running && !vm.isHalted();) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            if (ev.type == SDL_JOYDEVICEADDED) openPad();
            if (ev.type == SDL_CONTROLLERDEVICEREMOVED && pad) { SDL_GameControllerClose(pad); pad = NULL; openPad(); }
            if (ev.type == SDL_JOYDEVICEREMOVED && stick) { SDL_JoystickClose(stick); stick = NULL; openPad(); }
        }
        int keys = readPad();
#if defined(NXDK)
        feedSound(sound);
#endif
        // The game runs at 50 ticks a second, whatever the display does.
        int due = (int)((uint64_t)(SDL_GetTicks() - start) * TICKS_PER_SECOND / 1000 - ticks);
        if (due < 1) { SDL_Delay(1); continue; }
        if (due > 5) { ticks += due - 5; due = 5; } // it was held up: do not race to catch up
        ticks += due;
        if (audio) SDL_LockAudioDevice(audio); // the VM may start sounds and free samples
        while (due-- > 0 && !vm.isHalted()) {
#if defined(BTF_REPLAY)
            while (run < kReplayRuns && used == kReplay[run].count) { ++run; used = 0; }
            keys = run < kReplayRuns ? (++used, kReplay[run].keys) : 0;
#endif
            if ((keys & RESTART) && !(before & RESTART)) vm.setupPart(vm.getCurrentPart());
            before = keys;
            vm.updateInput((keys & RIGHT) ? 1 : (keys & LEFT) ? -1 : 0, (keys & UP) ? -1 : (keys & DOWN) ? 1 : 0, (keys & ACTION) != 0);
            vm.runFrame();
        }
        if (audio) SDL_UnlockAudioDevice(audio);

        const uint8_t *page = video.getPagePtr(0xFE);
        const uint16_t *palette = video.getPaletteRGB565(); // high and low byte swapped, whatever the processor
        uint32_t colours[16];
        for (int i = 0; i < 16; ++i) {
            const uint16_t c = (uint16_t)(palette[i] >> 8 | palette[i] << 8);
            colours[i] = 0xFF000000u | (uint32_t)((c >> 11) * 255 / 31) << 16 | (uint32_t)((c >> 5 & 63) * 255 / 63) << 8 | (uint32_t)((c & 31) * 255 / 31);
        }
        for (int i = 0; i < WIDTH * HEIGHT / 2; ++i) { pixels[i * 2] = colours[page[i] >> 4]; pixels[i * 2 + 1] = colours[page[i] & 15]; }
        SDL_UpdateTexture(texture, NULL, pixels, WIDTH * 4);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, &where);
        SDL_RenderPresent(renderer);
    }
    if (audio) SDL_CloseAudioDevice(audio);
    SDL_Quit();
#if defined(__PSP__)
    sceKernelExitGame();
#endif
    return 0;
}
