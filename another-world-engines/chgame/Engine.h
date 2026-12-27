// Another World's engine, as far as this game needs it, in 128x80 and on 20 KB
// of RAM. Engine.cpp and Raster.cpp also build on a PC (tests/chgame).
#pragma once
#include <stdint.h>

#if defined(CHGAME_HOST) || defined(ESP32)
#define BTF_KIT                         // the chgame-esp32 kit: PC, web, Android and ESP32
#endif

#ifdef BTF_HOST
#define RAMFUNC(name)
#define GFX_H SCREEN_H
#else
#include <chgame/RamFunc.h>
#endif

enum { SCREEN_W = 128, SCREEN_H = 80, STRIDE = SCREEN_W / 2, PAGE_BYTES = STRIDE * SCREEN_H, BLOCK = 512 };
enum { KEEP_TICKS = 250 };              // how long a page put away is kept unseen

// Blocks of the file on the card (see tools/port_to_chgame.py).
enum { KEEP_PAGES = 1 };
struct Pack { uint8_t code, shapes, palettes, sounds, keys, flags; };
extern Pack pack;

// Where blocks come from: flash filled from the card, or a file on a PC.
namespace store {
extern uint16_t loads;                  // goes up whenever a block may have moved
const uint8_t *block(uint8_t n);        // good until the next call
void keep(const uint8_t *pixels);       // puts a page away
const uint8_t *kept(int row);           // a row of it, or null if there is none
}

// What the engine asks of the board.
namespace board {
void waitForPicture();                  // the last one has left the framebuffer
void show(const uint16_t *palette);     // null: the colours stay
bool late();                            // too slow to draw the coming picture
void sound(uint8_t number, uint8_t volume, uint8_t channel);   // volume 0: stop that channel
}

namespace raster {
extern uint8_t *target;                 // null: nothing is drawn
extern bool mirror;
extern const uint8_t *shades;           // 16 darker, then 16 lighter colours
extern bool onPage0;                    // drawing on the page that colour 0x11 shows
extern uint8_t page0;                   // its colour while nothing is drawn on it; 0xFF: it is kept
void copy(uint8_t *to, const uint8_t *from, int bytes);
void fill(uint8_t *page, uint8_t colour);
void shape(uint32_t at, int zoom, int x, int y, uint8_t colour = 0xFF);
}

namespace engine {
enum { VARS = 256, TASKS = 64, NOTHING = 0xFF };
extern int16_t vars[VARS];
extern uint8_t background[PAGE_BYTES];
extern uint8_t wanted;                  // the part to go to: call start(), then go on
void reset();
void start(uint8_t part);               // 0: the prologue
void input(int lr, int ud, bool action);
void tick();
enum { STATE = 517 };
void save(uint8_t *to);                 // what one part leaves for the next, for tests
void restore(const uint8_t *from);
uint32_t sum(uint32_t before);          // of all variables, for tests
}
