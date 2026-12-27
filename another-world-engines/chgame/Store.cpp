// The blocks of the part being played: read from the card once, then used from
// flash, in whatever flash the program leaves free. The least recently used goes.
#include "Engine.h"
#ifdef BTF_KIT
// On the chgame-esp32 kit the file is part of the program, and there is RAM for
// a page put away.
#include <string.h>
#include "Store.h"

extern const uint8_t BTF_DAT[];         // from tools/gen_multigame.py: "files" in games.json

namespace store {

uint16_t loads;
static const uint8_t *blocks;
static uint8_t page[PAGE_BYTES] __attribute__((aligned(4)));
static uint16_t pageAge = 0xFFFF;       // as below

bool begin() { return !memcmp(BTF_DAT, "BTFP\2", 5); }
bool demo() { return BTF_DAT[5] != 0; }

bool part(uint8_t n) {
    const uint8_t *head = BTF_DAT + 8 + n * 8;
    blocks = BTF_DAT + (uint32_t)(head[0] | head[1] << 8) * BLOCK;
    memcpy(&pack, head + 2, sizeof pack);
    pageAge = 0xFFFF;
    loads++;
    return true;
}

void tick() {
    if (pageAge != 0xFFFF && !(pack.flags & KEEP_PAGES) && ++pageAge > KEEP_TICKS) pageAge = 0xFFFF;
}

const uint8_t *block(uint8_t n) { return blocks + n * (uint32_t)BLOCK; }

void keep(const uint8_t *pixels) {
    memcpy(page, pixels, sizeof page);
    pageAge = 0;
}

const uint8_t *kept(int row) {
    if (pageAge == 0xFFFF) return nullptr;
    pageAge = 0;
    return page + row * STRIDE;
}

}  // namespace store

#elif !defined(BTF_HOST)
#include <CHGame.h>
#include <Fat.h>
#include <string.h>
#include "Store.h"

extern "C" uint32_t _data_lma, _data_vma, _edata;

namespace store {

enum : uint32_t { END = 0xF500 };       // the save pages and the bootloader's own follow
enum { SLOTS = 72, NONE = 0xFF, PAGE_SLOTS = PAGE_BYTES / BLOCK };

uint16_t loads;
uint8_t slots;
static uint8_t slotOf[256], blockIn[SLOTS];
static uint16_t used[SLOTS], clock_;
static uint8_t turn;
static uint32_t base;
static uint16_t partStart;
static fat::Run runs[8];
static uint8_t runCount;
static uint8_t pageSlot[PAGE_SLOTS];    // where the page put away is
static uint16_t pageAge;                // ticks since it was looked at; 0xFFFF: there is none
static uint8_t soundSlots;              // the part's sounds are always held

// One 256-byte page, by the sequence of the CHGame library's saving code. From
// SRAM with interrupts off, because nothing can be fetched from flash meanwhile.
RAMFUNC(btf_flash) __attribute__((noinline)) static void writePage(uint32_t addr, const uint32_t *w) {
    enum : uint32_t { STRT = 0x40, FLOCK = 0x8000, PG = 0x10000, ER = 0x20000, LOAD = 0x40000, RST = 0x80000, BUSY = 1 };
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __asm volatile("csrw 0x800, %0" : : "r"(irq & ~0x88u));
    FLASH->KEYR = 0x45670123u; FLASH->KEYR = 0xCDEF89ABu;
    FLASH->MODEKEYR = 0x45670123u; FLASH->MODEKEYR = 0xCDEF89ABu;
    FLASH->CTLR |= ER;
    FLASH->ADDR = addr + 0x08000000u;
    FLASH->CTLR |= STRT;
    while (FLASH->STATR & BUSY) {}
    FLASH->CTLR &= ~ER;
    FLASH->CTLR |= PG;
    FLASH->CTLR |= RST;
    while (FLASH->STATR & BUSY) {}
    FLASH->CTLR &= ~PG;
    for (uint32_t i = 0; i < 64; i++) {
        FLASH->CTLR |= PG;
        *(volatile uint32_t *)(addr + 0x08000000u + i * 4) = w[i];
        FLASH->CTLR |= LOAD;
        while (FLASH->STATR & BUSY) {}
        FLASH->CTLR &= ~PG;
    }
    FLASH->CTLR |= PG;
    FLASH->ADDR = addr + 0x08000000u;
    FLASH->CTLR |= STRT;
    while (FLASH->STATR & BUSY) {}
    FLASH->CTLR &= ~PG;
    FLASH->CTLR |= FLOCK;
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
}

static bool read(uint16_t n, uint8_t *to) {
    gfx_wait();                         // the card is on the display's bus
    for (int tries = 0; tries < 3; tries++) {
        if (runCount && fat::read(runs, runCount, n, to)) { stats.reads++; return true; }
        runCount = fat::open("BTF     DAT", runs, 8, gfx_chunkScratch());
    }
    return false;
}

static void write(uint8_t slot, const uint8_t *from) {
    const uint32_t at = base + slot * (uint32_t)BLOCK;
    for (uint32_t h = 0; h < BLOCK; h += 256)
        if (memcmp((const void *)(at + h), from + h, 256)) {        // spare the flash what it already holds
            writePage(at + h, (const uint32_t *)(from + h));
            stats.writes++;
        }
}

static bool held(uint8_t s) {
    if (pageAge != 0xFFFF) for (uint8_t p : pageSlot) if (p == s) return true;
    for (int i = 0; i < soundSlots; i++) if (slotOf[pack.sounds + i] == s) return true;
    return false;
}

// The slot unused for longest, emptied.
static uint8_t freeSlot() {
    uint32_t oldest = 0;
    uint8_t s = 0;
    for (int i = 0; i < slots; i++) {
        uint32_t age = (uint16_t)(clock_ - used[i]);
        if (age > oldest) { oldest = age; s = (uint8_t)i; }
    }
    if (!oldest) {                      // all of them are in use this very tick
        do s = (uint8_t)(++turn % slots); while (held(s));
    }
    if (slotOf[blockIn[s]] == s) slotOf[blockIn[s]] = NONE;
    return s;
}

bool begin() {
    const uint32_t end = (uint32_t)&_data_lma + ((uint32_t)&_edata - (uint32_t)&_data_vma);
    base = (end + BLOCK - 1) & ~(uint32_t)(BLOCK - 1);
    uint32_t n = (END - base) / BLOCK;
    slots = (uint8_t)(n > SLOTS ? SLOTS : n);
    stats.slots = slots;
    return read(0, gfx_chunkScratch()) && !memcmp(gfx_chunkScratch(), "BTFP\2", 5);
}

bool part(uint8_t n) {                  // 0: the prologue
    uint8_t *head = gfx_chunkScratch();
    if (!read(0, head)) return false;
    memcpy(&partStart, head + 8 + n * 8, 2);
    memcpy(&pack, head + 10 + n * 8, sizeof pack);
    memset(slotOf, NONE, sizeof slotOf);
    memset(blockIn, NONE, sizeof blockIn);
    memset(used, 0, sizeof used);
    clock_ = 1;
    pageAge = 0xFFFF;
    loads++;
    soundSlots = (uint8_t)(pack.keys - pack.sounds);
    for (int i = 0; i < soundSlots; i++) block((uint8_t)(pack.sounds + i));
    return true;
}

void tick() {
    if (!++clock_) {
        memset(used, 0, sizeof used);
        clock_ = 1;
    }
    for (int i = 0; i < soundSlots; i++) used[slotOf[pack.sounds + i]] = clock_;
    if (pageAge == 0xFFFF) return;
    if (!(pack.flags & KEEP_PAGES) && ++pageAge > KEEP_TICKS) { pageAge = 0xFFFF; return; }
    for (uint8_t s : pageSlot) used[s] = clock_;
}

const uint8_t *block(uint8_t n) {
    uint8_t s = slotOf[n];
    if (s == NONE) {
        uint8_t *buf = gfx_chunkScratch();
        if (!read((uint16_t)(partStart + n), buf)) board::cardGone();
        s = freeSlot();
        write(s, buf);
        blockIn[s] = n;
        slotOf[n] = s;
        loads++;
    }
    used[s] = clock_;
    return (const uint8_t *)(base + s * (uint32_t)BLOCK);
}

void keep(const uint8_t *pixels) {
    if (pageAge == 0xFFFF) for (int i = 0; i < PAGE_SLOTS; i++) {
        pageSlot[i] = freeSlot();
        used[pageSlot[i]] = clock_;
        blockIn[pageSlot[i]] = NONE;    // no part has that many blocks
    }
    pageAge = 0;
    for (int i = 0; i < PAGE_SLOTS; i++) write(pageSlot[i], pixels + i * BLOCK);
    loads++;
}

const uint8_t *kept(int row) {
    if (pageAge == 0xFFFF) return nullptr;
    pageAge = 0;
    return (const uint8_t *)(base + pageSlot[row / 8] * (uint32_t)BLOCK) + row % 8 * STRIDE;
}

}  // namespace store
#endif
