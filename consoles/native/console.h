// What a console without SDL2 has to do for the game: main.cpp is the same for all of them.
#pragma once
#include <stdint.h>

enum { WIDTH = 320, HEIGHT = 200, SOUND_RATE = 44100 };
enum { RIGHT = 1, LEFT = 2, DOWN = 4, UP = 8, ACTION = 16, RESTART = 32 };

void consoleInit();
// Calls mix() for more sound whenever it is needed: mono, signed 16 bits. Only from inside consoleWork().
void consoleSound(void (*mix)(int16_t *to, int samples));
bool consoleWork();                                              // often; false: the player wants to leave
int consoleKeys();
uint32_t consoleMilliseconds();
void consoleShow(const uint8_t *page, const uint16_t *rgb565);   // 4 bits a pixel, the left one in the high half
void consoleExit();
