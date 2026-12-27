#include "game.h"
#include "../hal/input.h"
#include "../hal/audio.h"
#include "../hal/bt_audio.h"
#include <stdio.h>


#if defined(ARDUINO)
#include <Arduino.h>
#else
#include <time.h>
static uint32_t millis() {
    return (uint32_t)(clock() * 1000 / CLOCKS_PER_SEC);
}
static void delay(uint32_t ms) {
    uint32_t start = millis();
    while (millis() - start < ms) {}
}
#endif

Game::Game() : _vm(_video, _resource), _sound(_resource), _lastFrameTime(0), _frameDelayMs(20) {
}

Game::~Game() {
}

bool Game::init() {
    if (!_resource.init()) {
        printf("Game::init resource init failed\n");
        return false;
    }
    if (!_sound.init()) {
        printf("Game::init sound init failed\n");
        return false;
    }

#if defined(BT_AUDIO_ENABLED) && BT_AUDIO_ENABLED
    // Initialize Bluetooth A2DP Audio Streaming first so BT stack allocates its fixed memory upfront
    BTAudio::init(&_sound);
#elif defined(ACTIVE_AUDIO_MODE) && ACTIVE_AUDIO_MODE != AUDIO_MODE_DISABLED
    // Initialize Hardware Audio Driver (Internal ESP32 8-bit DAC via DMA)
    AudioDriver::init(&_sound);
#endif

    if (!_video.init()) {
        printf("Game::init video init failed\n");
        return false;
    }
    if (!_vm.init()) {
        printf("Game::init vm init failed\n");
        return false;
    }
    _vm.attachSound(&_sound);

    // Start at Intro cinematic (press Action button at any time to skip to Level 1)
    startPart(GAME_PART_INTRO);

    return true;
}

void Game::reset() {
    _video.init();
    _resource.reset();
    _vm.reset();
    _sound.reset();
}

void Game::startPart(uint16_t partId) {
    _vm.setupPart(partId);
}

void Game::tick() {
    // Read input (physical GPIO buttons + Bluetooth gamepad) and map to VM hero variables
    InputState state = Input::poll();
    int16_t lr = 0;
    int16_t ud = 0;
    bool act = state.action;

    if ((state.action || state.jump || state.start) && _vm.getCurrentPart() == GAME_PART_INTRO) {
        printf("[GAME] Action/Jump/Start touched: Skipping Intro to Level 1 (Water Tank Part 16002)...\n");
        startPart(GAME_PART_WATER);
        return;
    }

    // Directional control mapping
    if (state.left)  lr -= 1;
    if (state.right) lr += 1;
    if (state.up || state.jump) ud -= 1;
    if (state.down)  ud += 1;

    // Special fallback for 2-button onboard mode (when only Left + Action are pressed together)
    if (state.left && state.action && !state.right && !state.up && !state.down && !state.jump) {
        // Both buttons pressed simultaneously: UP / JUMP / Swim to surface
        ud = -1;
        lr = 0;
        act = false;
    }

    _vm.updateInput(lr, ud, act);

    // Run one full VM frame (thread scheduling + execution + display update)
    _vm.runFrame();

    if (_vm.isHalted()) {
        if (_resource.isDemoMode()) {
            printf("[DEMO] VM halted at end of demo. Restarting Intro...\n");
            startPart(GAME_PART_INTRO);
        }
    }

    // Frame-rate timing control (~50 Hz / 20ms per frame)
    uint32_t now = millis();
    uint32_t elapsed = now - _lastFrameTime;
    if (elapsed < _frameDelayMs) {
        delay(_frameDelayMs - elapsed);
    }
    _lastFrameTime = millis();
}


