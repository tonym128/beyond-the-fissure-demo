// Plays the recorded run on our own engine and writes down what it looks and sounds like:
// every second tick, the part, the loudness of the two ticks, and the picture as 80x50 RGB.
#include <math.h>
#include <stdio.h>
#include "types.h"
#include "engine/video.h"
#include "engine/resource.h"
#include "engine/vm.h"
#include "engine/sound.h"
#include "hal/storage.h"
#include "replay_keys.h"

int main(int argc, char **argv) {
    FILE *out = argc == 2 ? fopen(argv[1], "wb") : 0;
    if (!out) return 2;
    static Video video; static Resource res;
    if (!Storage::init() || !video.init() || !res.init()) return 1;
    static VirtualMachine vm(video, res); static Sound sound(res);
    vm.init(); sound.init(); vm.attachSound(&sound);
    vm.setupPart(16001);
    long tick = 0; double sum = 0;
    for (unsigned long r = 0; r < kReplayRuns; ++r) for (int n = kReplay[r].count; n--; ++tick) {
        const int k = kReplay[r].keys;
        vm.updateInput((k & 1) ? 1 : (k & 2) ? -1 : 0, (k & 8) ? -1 : (k & 4) ? 1 : 0, (k & 16) != 0);
        vm.runFrame();
        int16_t buf[882];
        sound.mixAudio(buf, 882);
        for (int i = 0; i < 882; ++i) sum += (double)buf[i] * buf[i];
        if (!(tick & 1)) continue;
        const float rms = (float)sqrt(sum / 1764); sum = 0;
        const uint8_t *page = video.getPagePtr(0xFE); const uint16_t *pal = video.getPaletteRGB565();
        int rgb[16][3];
        for (int i = 0; i < 16; ++i) { const int c = (pal[i] >> 8 | pal[i] << 8) & 0xFFFF; rgb[i][0] = (c >> 11) * 255 / 31; rgb[i][1] = (c >> 5 & 63) * 255 / 63; rgb[i][2] = (c & 31) * 255 / 31; }
        static uint8_t small[50][80][3];
        for (int y = 0; y < 50; ++y) for (int x = 0; x < 80; ++x) {
            int s[3] = {0, 0, 0};
            for (int j = 0; j < 4; ++j) for (int i = 0; i < 2; ++i) { const uint8_t b = page[(y * 4 + j) * 160 + x * 2 + i]; for (int c = 0; c < 3; ++c) s[c] += rgb[b >> 4][c] + rgb[b & 15][c]; }
            for (int c = 0; c < 3; ++c) small[y][x][c] = (uint8_t)(s[c] / 16);
        }
        const float part = (float)(vm.getCurrentPart() - 16000);
        fwrite(&part, 4, 1, out); fwrite(&rms, 4, 1, out); fwrite(small, 1, sizeof small, out);
    }
    fclose(out);
    return 0;
}
