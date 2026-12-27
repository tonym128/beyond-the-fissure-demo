// The Dreamcast, with KallistiOS
#include "console.h"
#include <kos.h>
#include <dc/sound/stream.h>

KOS_INIT_FLAGS(INIT_DEFAULT);

static void (*mixer)(int16_t *, int);
static snd_stream_hnd_t stream = SND_STREAM_INVALID;
alignas(32) static int16_t samples[SND_STREAM_BUFFER_MAX / 2];
alignas(32) static uint16_t line[WIDTH];
enum { TOP = (240 - HEIGHT) / 2 };

void consoleInit() {
    vid_set_mode(DM_320x240 | DM_MULTIBUFFER, PM_RGB565);
    vid_empty();
    vid_flip(-1);
}

static void *more(snd_stream_hnd_t, int bytes, int *got) {
    if (bytes > (int)sizeof samples) bytes = sizeof samples;
    mixer(samples, bytes / 2);
    *got = bytes;
    return samples;
}

void consoleSound(void (*mix)(int16_t *, int)) {
    mixer = mix;
    if (snd_stream_init() < 0) return;
    stream = snd_stream_alloc(more, 8192);
    if (stream != SND_STREAM_INVALID) snd_stream_start(stream, SOUND_RATE, 0);
}

bool consoleWork() {
    if (stream != SND_STREAM_INVALID) snd_stream_poll(stream);
    thd_sleep(1);
    return true;
}

int consoleKeys() {
    int k = 0;
    maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    const cont_state_t *s = pad ? (const cont_state_t *)maple_dev_status(pad) : NULL;
    if (!s) return 0;
    const uint32_t b = s->buttons;
    if ((b & CONT_DPAD_RIGHT) || s->joyx > 40) k |= RIGHT;
    if ((b & CONT_DPAD_LEFT) || s->joyx < -40) k |= LEFT;
    if ((b & CONT_DPAD_DOWN) || s->joyy > 40) k |= DOWN;
    if ((b & (CONT_DPAD_UP | CONT_B | CONT_Y)) || s->joyy < -40) k |= UP;
    if (b & (CONT_A | CONT_X)) k |= ACTION;
    if ((b & CONT_START) && s->ltrig > 128) k |= RESTART; // left trigger and Start
    else if (b & CONT_START) k |= ACTION;
    return k;
}

uint32_t consoleMilliseconds() { return (uint32_t)timer_ms_gettime64(); }

void consoleShow(const uint8_t *page, const uint16_t *colours) {
    uint32_t two[256]; // the left pixel comes first in memory
    for (int i = 0; i < 256; ++i) two[i] = (uint32_t)colours[i >> 4] | (uint32_t)colours[i & 15] << 16;
    for (int y = 0; y < HEIGHT; ++y) {
        uint32_t *to = (uint32_t *)line;
        for (int x = 0; x < WIDTH / 2; ++x) *to++ = two[*page++];
        sq_cpy(vram_s + (y + TOP) * WIDTH, line, sizeof line);
    }
    vid_flip(-1); // shown from the next picture of the display on
}

void consoleExit() { arch_exit(); }
