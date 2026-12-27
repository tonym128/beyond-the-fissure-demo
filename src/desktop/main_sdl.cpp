#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "types.h"
#include "engine/video.h"
#include "engine/resource.h"
#include "engine/vm.h"
#include "engine/sound.h"
#include "hal/storage.h"

static const int NATIVE_WIDTH = 320;
static const int NATIVE_HEIGHT = 200;

static void audioCallback(void *user, Uint8 *stream, int len) {
    // Mono: the engine's Amiga-style stereo pans channels hard left and right.
    ((Sound *)user)->mixAudio((int16_t *)stream, len / sizeof(int16_t));
}

int main(int argc, char **argv) {
    int scale = 3;
    uint16_t partId = 16001; // the prologue, which leads into Stage 1
    bool fullscreen = false;
    int targetFps = 50; // 50 Hz native Another World timing

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--part") == 0 && i + 1 < argc) {
            partId = (uint16_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            scale = atoi(argv[++i]);
            if (scale < 1) scale = 1;
            if (scale > 6) scale = 6;
        } else if (strcmp(argv[i], "--fps") == 0 && i + 1 < argc) {
            targetFps = atoi(argv[++i]);
            if (targetFps < 1) targetFps = 50;
        } else if (strcmp(argv[i], "--fullscreen") == 0 || strcmp(argv[i], "-f") == 0) {
            fullscreen = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("Beyond the Fissure — Desktop Launcher\n");
            printf("Usage: %s [options]\n", argv[0]);
            printf("  --part <id>       Start at resource part ID (16001 prologue, 16002 Stage 1, 16003 Stage 2; default: 16001)\n");
            printf("  --scale <factor>  Window scale factor (1 to 6, default: 3)\n");
            printf("  --fps <rate>      Target framerate in Hz (default: 50)\n");
            printf("  --fullscreen, -f  Launch in fullscreen mode\n");
            printf("  --help, -h        Display this help message\n\n");
            printf("Controls:\n");
            printf("  Arrows / WASD     Move / Duck / Jump\n");
            printf("  Space / Enter / Z Action / Pulse Gun / Skip\n");
            printf("  F11 / F           Toggle Fullscreen\n");
            printf("  R                 Reset Scene\n");
            printf("  Esc               Quit\n");
            return 0;
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "Failed to initialize SDL: %s\n", SDL_GetError());
        return 1;
    }

    uint32_t windowFlags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
    if (fullscreen) {
        windowFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    SDL_Window *window = SDL_CreateWindow(
        "Beyond the Fissure (1991 VM Engine)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        NATIVE_WIDTH * scale, NATIVE_HEIGHT * scale,
        windowFlags
    );

    if (!window) {
        fprintf(stderr, "Failed to create SDL window: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer *renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        // Fallback to software renderer if accelerated is unavailable
        renderer = SDL_CreateRenderer(window, -1, 0);
    }

    if (!renderer) {
        fprintf(stderr, "Failed to create SDL renderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Preserve 320x200 16:10 aspect ratio with letterboxing in all display modes
    SDL_RenderSetLogicalSize(renderer, NATIVE_WIDTH, NATIVE_HEIGHT);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

    SDL_Texture *texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        NATIVE_WIDTH, NATIVE_HEIGHT
    );

    if (!texture) {
        fprintf(stderr, "Failed to create framebuffer texture: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    Storage::init();

    Video video;
    if (!video.init()) {
        fprintf(stderr, "Failed to initialize Video subsystem.\n");
        return 1;
    }

    Resource resource;
    if (!resource.init()) {
        fprintf(stderr, "Failed to initialize Resource subsystem (check data/memlist.bin).\n");
        return 1;
    }

    VirtualMachine vm(video, resource);
    if (!vm.init()) {
        fprintf(stderr, "Failed to initialize Virtual Machine.\n");
        return 1;
    }

    Sound sound(resource);
    sound.init();
    vm.attachSound(&sound);

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = 44100; // rate assumed by Sound::playSound
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audioCallback;
    want.userdata = &sound;
    SDL_AudioDeviceID audio = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (audio) {
        SDL_PauseAudioDevice(audio, 0);
    } else {
        fprintf(stderr, "[WARN] No audio device, continuing in silence: %s\n", SDL_GetError());
    }

    printf("========================================================\n");
    printf("  Beyond the Fissure — Native Desktop VM Player         \n");
    printf("  Resolution: 320x200 (Scale: %dx) | Rate: %d Hz        \n", scale, targetFps);
    printf("  Part ID: %u | Keyboard: Arrows/WASD, Space/Enter/Z     \n", partId);
    printf("========================================================\n");

    vm.setupPart(partId);

    uint32_t frameDelayMs = 1000 / targetFps;
    bool running = true;
    uint32_t pixels[NATIVE_WIDTH * NATIVE_HEIGHT];

    bool keyLeft = false;
    bool keyRight = false;
    bool keyUp = false;
    bool keyDown = false;
    bool keyAction = false;

    while (running && !vm.isHalted()) {
        uint32_t frameStart = SDL_GetTicks();

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_KEYDOWN) {
                switch (ev.key.keysym.sym) {
                case SDLK_ESCAPE:
#if !defined(__EMSCRIPTEN__) // in a browser Esc only leaves fullscreen
                    running = false;
#endif
                    break;
                case SDLK_LEFT:
                case SDLK_a:
                    keyLeft = true;
                    break;
                case SDLK_RIGHT:
                case SDLK_d:
                    keyRight = true;
                    break;
                case SDLK_UP:
                case SDLK_w:
                    keyUp = true;
                    break;
                case SDLK_DOWN:
                case SDLK_s:
                    keyDown = true;
                    break;
                case SDLK_SPACE:
                case SDLK_RETURN:
                case SDLK_z:
                    keyAction = true;
                    break;
                case SDLK_r:
                    printf("[INFO] Resetting Part %u...\n", partId);
                    if (audio) SDL_LockAudioDevice(audio);
                    vm.setupPart(partId);
                    if (audio) SDL_UnlockAudioDevice(audio);
                    break;
                case SDLK_F11:
                case SDLK_f:
                    fullscreen = !fullscreen;
                    SDL_SetWindowFullscreen(
                        window,
                        fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0
                    );
                    break;
                default:
                    break;
                }
            } else if (ev.type == SDL_KEYUP) {
                switch (ev.key.keysym.sym) {
                case SDLK_LEFT:
                case SDLK_a:
                    keyLeft = false;
                    break;
                case SDLK_RIGHT:
                case SDLK_d:
                    keyRight = false;
                    break;
                case SDLK_UP:
                case SDLK_w:
                    keyUp = false;
                    break;
                case SDLK_DOWN:
                case SDLK_s:
                    keyDown = false;
                    break;
                case SDLK_SPACE:
                case SDLK_RETURN:
                case SDLK_z:
                    keyAction = false;
                    break;
                default:
                    break;
                }
            }
        }

        // Calculate input state
        int16_t lr = 0;
        if (keyLeft && !keyRight) lr = -1;
        else if (keyRight && !keyLeft) lr = 1;

        int16_t ud = 0;
        if (keyUp && !keyDown) ud = -1;
        else if (keyDown && !keyUp) ud = 1;

        vm.updateInput(lr, ud, keyAction);

        // Run one 50 Hz frame of the VM. It may start sounds or free samples,
        // so the mixer has to wait.
        if (audio) SDL_LockAudioDevice(audio);
        vm.runFrame();
        if (audio) SDL_UnlockAudioDevice(audio);

        // Convert 4-bpp indexed display page (0xFE) to ARGB8888
        const uint8_t *fb = video.getPagePtr(0xFE);
        const uint16_t *pal = video.getPaletteRGB565();

        // Precompute 32-bit ARGB palette
        uint32_t argbPalette[16];
        for (int p = 0; p < 16; ++p) {
            uint16_t be = pal[p];
            uint16_t c565 = ((be >> 8) & 0xFF) | ((be & 0xFF) << 8);
            uint32_t r = ((c565 >> 11) & 0x1F) * 255 / 31;
            uint32_t g = ((c565 >> 5) & 0x3F) * 255 / 63;
            uint32_t b = (c565 & 0x1F) * 255 / 31;
            argbPalette[p] = (0xFF << 24) | (r << 16) | (g << 8) | b;
        }

        for (int i = 0; i < AW_PAGE_BUFFER_SIZE; ++i) {
            uint8_t byteVal = fb[i];
            pixels[i * 2]     = argbPalette[(byteVal >> 4) & 0x0F];
            pixels[i * 2 + 1] = argbPalette[byteVal & 0x0F];
        }

        // Update texture and render
        SDL_UpdateTexture(texture, nullptr, pixels, NATIVE_WIDTH * sizeof(uint32_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);

        // Frame timing limiter
        uint32_t frameElapsed = SDL_GetTicks() - frameStart;
        if (frameElapsed < frameDelayMs) {
            SDL_Delay(frameDelayMs - frameElapsed);
        }
    }

    if (audio) SDL_CloseAudioDevice(audio);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    printf("[INFO] Game finished cleanly.\n");
    return 0;
}
