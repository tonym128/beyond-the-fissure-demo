#include "sound.h"
#include <string.h>

Sound::Sound(Resource &resource) : _resource(resource) {
    reset();
}

Sound::~Sound() {
    stopAll();
}

bool Sound::init() {
    reset();
    return true;
}

void Sound::reset() {
    memset(_channels, 0, sizeof(_channels));
}

void Sound::playSound(uint16_t resId, uint8_t freq, uint8_t vol, uint8_t channel, int sampleRate) {
    if (channel >= NUM_SOUND_CHANNELS) return;

    if (vol == 0) {
        _channels[channel].active = false;
        return;
    }

    uint8_t *buf = _resource.getResourceBuffer(resId);
    uint16_t size = _resource.getResourceSize(resId);

    if (!buf || size == 0) return;

    SoundChannel &ch = _channels[channel];
    ch.sampleData = buf;
    ch.length = size;
    ch.posFrac = 0;
    ch.freq = sampleRate > 0 ? sampleRate : 8000;
    // Calculate 16.16 fractional step for 44.1kHz A2DP Bluetooth audio
    ch.step = ((uint32_t)ch.freq << 16) / 44100;
    if (ch.step == 0) ch.step = 1 << 16;
    ch.volume = vol > 63 ? 63 : vol;
    ch.active = true;
    ch.loop = false;
}

void Sound::playMusic(uint16_t resId, uint16_t delay, uint8_t pos) {
    // Music track playback
    (void)resId; (void)delay; (void)pos;
}

void Sound::stopSound(uint8_t channel) {
    if (channel < NUM_SOUND_CHANNELS) {
        _channels[channel].active = false;
    }
}

void Sound::stopAll() {
    for (int i = 0; i < NUM_SOUND_CHANNELS; i++) {
        _channels[i].active = false;
    }
}

void Sound::mixAudio(int16_t *outputBuffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; i++) {
        int32_t sampleMix = 0;
        for (int ch = 0; ch < NUM_SOUND_CHANNELS; ch++) {
            SoundChannel &c = _channels[ch];
            if (c.active && c.sampleData) {
                uint32_t idx = c.posFrac >> 16;
                if (idx < c.length) {
                    int8_t s = (int8_t)c.sampleData[idx];
                    sampleMix += ((int32_t)s * c.volume) * 4; // Scale 8-bit to 16-bit
                    c.posFrac += c.step;
                } else {
                    if (c.loop) {
                        c.posFrac = 0;
                    } else {
                        c.active = false;
                    }
                }
            }
        }
        // Clamp 16-bit PCM output
        if (sampleMix > 32767) sampleMix = 32767;
        if (sampleMix < -32768) sampleMix = -32768;
        outputBuffer[i] = (int16_t)sampleMix;
    }
}

void Sound::mixAudioStereo(int16_t *interleavedStereo, size_t numFrames) {
    if (!interleavedStereo || numFrames == 0) return;

    for (size_t i = 0; i < numFrames; i++) {
        int32_t leftMix = 0;
        int32_t rightMix = 0;

        for (int ch = 0; ch < NUM_SOUND_CHANNELS; ch++) {
            SoundChannel &c = _channels[ch];
            if (c.active && c.sampleData) {
                uint32_t idx = c.posFrac >> 16;
                if (idx < c.length) {
                    int8_t s = (int8_t)c.sampleData[idx];
                    int32_t val = ((int32_t)s * c.volume) * 4; // 8-bit to 16-bit scaled

                    // Amiga stereo panning: CH 0 & 3 Left, CH 1 & 2 Right
                    if (ch == 0 || ch == 3) {
                        leftMix += val;
                    } else {
                        rightMix += val;
                    }

                    c.posFrac += c.step;
                } else {
                    if (c.loop) {
                        c.posFrac = 0;
                    } else {
                        c.active = false;
                    }
                }
            }
        }

        // Clamp Left Channel
        if (leftMix > 32767) leftMix = 32767;
        if (leftMix < -32768) leftMix = -32768;

        // Clamp Right Channel
        if (rightMix > 32767) rightMix = 32767;
        if (rightMix < -32768) rightMix = -32768;

        // Ultra-quiet 1-LSB dither keeps modern Bluetooth speaker DAC/DSP amplifiers awake
        // to prevent auto-mute clipping and popping between sound effects
        static uint16_t dither = 0x5A5A;
        dither = (dither * 32719 + 3) & 0xFFFF;
        int16_t noise = (dither & 1) ? 2 : -2;

        interleavedStereo[i * 2]     = (int16_t)(leftMix + noise);
        interleavedStereo[i * 2 + 1] = (int16_t)(rightMix + noise);
    }
}


