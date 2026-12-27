#pragma once

#include "types.h"
#include "resource.h"

#define NUM_SOUND_CHANNELS 4

struct SoundChannel {
    const uint8_t *sampleData;
    uint32_t length;
    uint32_t posFrac; // 16.16 fixed-point phase accumulator
    uint32_t step;    // 16.16 step size for 44.1kHz resampling
    uint16_t freq;
    uint8_t  volume;
    bool     active;
    bool     loop;
};


class Sound {
public:
    Sound(Resource &resource);
    ~Sound();

    bool init();
    void reset();

    void playSound(uint16_t resId, uint8_t freq, uint8_t vol, uint8_t channel, int sampleRate = 0);
    void playMusic(uint16_t resId, uint16_t delay, uint8_t pos);
    void stopSound(uint8_t channel);
    void stopAll();

    void mixAudio(int16_t *outputBuffer, size_t numSamples);
    void mixAudioStereo(int16_t *interleavedStereo, size_t numFrames);

private:

    Resource &_resource;
    SoundChannel _channels[NUM_SOUND_CHANNELS];
};
