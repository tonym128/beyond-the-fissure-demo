// The Nintendo 3DS, with libctru: the game on the upper screen, pixel for pixel
#include "console.h"
#include <3ds.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCKS = 4, BLOCK = 1024, LEFT_EDGE = (400 - WIDTH) / 2, LOWER_EDGE = (240 - HEIGHT) / 2 };
static void (*mixer)(int16_t *, int);
static int16_t *samples;
static ndspWaveBuf blocks[BLOCKS];
static bool sounding;

void consoleInit() {
    osSetSpeedupEnable(true); // on a New 3DS
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
    for (int i = 0; i < 2; ++i) {
        u16 w, h;
        u8 *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &w, &h); memset(fb, 0, w * h * 2);
        fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &w, &h); memset(fb, 0, w * h * 2);
        gfxFlushBuffers(); gfxSwapBuffers(); gspWaitForVBlank();
    }
}

void consoleSound(void (*mix)(int16_t *, int)) {
    mixer = mix;
    if (R_FAILED(ndspInit())) return; // the console's sound program is missing from the card: silent
    samples = (int16_t *)linearAlloc(BLOCKS * BLOCK * 2);
    if (!samples) return;
    memset(samples, 0, BLOCKS * BLOCK * 2);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, SOUND_RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
    float volume[12] = {1, 1};
    ndspChnSetMix(0, volume);
    for (int i = 0; i < BLOCKS; ++i) { blocks[i].data_vaddr = samples + i * BLOCK; blocks[i].nsamples = BLOCK; blocks[i].status = NDSP_WBUF_DONE; }
    sounding = true;
}

bool consoleWork() {
    static int next;
    if (!aptMainLoop()) return false;
    while (sounding && blocks[next].status == NDSP_WBUF_DONE) {
        mixer(blocks[next].data_pcm16, BLOCK);
        DSP_FlushDataCache(blocks[next].data_vaddr, BLOCK * 2);
        ndspChnWaveBufAdd(0, &blocks[next]);
        next = (next + 1) % BLOCKS;
    }
    svcSleepThread(1000000);
    return true;
}

int consoleKeys() {
    hidScanInput();
    const u32 k = hidKeysHeld();
    return (k & KEY_RIGHT ? RIGHT : 0) | (k & KEY_LEFT ? LEFT : 0) | (k & KEY_DOWN ? DOWN : 0) | (k & (KEY_UP | KEY_B | KEY_X) ? UP : 0)
         | (k & (KEY_A | KEY_Y | KEY_START) ? ACTION : 0) | (k & KEY_SELECT ? RESTART : 0);
}

uint32_t consoleMilliseconds() { return (uint32_t)osGetTime(); }

void consoleShow(const uint8_t *page, const uint16_t *colours) {
    // the screen lies on its side: a column at a time, from its lower end up
    u16 *fb = (u16 *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    for (int x = 0; x < WIDTH; ++x) {
        const uint8_t *from = page + (HEIGHT - 1) * (WIDTH / 2) + (x >> 1);
        u16 *to = fb + (LEFT_EDGE + x) * 240 + LOWER_EDGE;
        if (x & 1) for (int y = 0; y < HEIGHT; ++y, from -= WIDTH / 2) *to++ = colours[*from & 15];
        else for (int y = 0; y < HEIGHT; ++y, from -= WIDTH / 2) *to++ = colours[*from >> 4];
    }
    gfxFlushBuffers();
    gfxSwapBuffers(); // shown from the next picture of the display on
}

void consoleExit() {
    if (sounding) ndspExit();
    gfxExit();
}
