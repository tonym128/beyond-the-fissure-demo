// Beyond the Fissure on the CHGame, and on the chgame-esp32 kit (BTF_KIT). See docs/CHGAME.md.
//
// D-pad: move, up jumps. A: action. B: jump. SELECT: start the stage again.
// START held for 3 s goes back to the menu.
#include <CHGame.h>
#include "Engine.h"
#include "Store.h"

#ifndef BTF_KIT
#include <Fat.h>
#endif

#if GFX_H != 80 && !defined(BTF_KIT)
#error "Build with chgame/build.sh: the framebuffer has to be 80 lines high"
#endif

enum { TOP = (128 - SCREEN_H) / 2, TICK_US = 20000 };

SEEN Stats stats;
Pack pack;
static uint32_t due;                    // when the next tick should start
static uint8_t left;                    // pictures left out in a row

#ifdef BTF_STACK
extern "C" uint32_t _end;
#endif

namespace board {

void waitForPicture() { gfx_wait(); }

void show(const uint16_t *palette) {
    gfx_wait();
    if (palette) gfx_setPalette(palette, 16);
    gfx_flushAsync();
    stats.shown++;
}

bool late() {
    if ((int32_t)(micros() - due) > 2 * TICK_US && left < 2) { left++; stats.skipped++; return true; }
    left = 0;
    return false;
}

// Effects are steps for the buzzer, music a score with one voice: both lie in the
// part's sound blocks, which stay where they are while it is played.
static audio::Effect effects[4];
static uint8_t musicChannel = 0xFF, musicNow;

void sound(uint8_t n, uint8_t volume, uint8_t channel) {
    if (!volume) {
        if (channel == musicChannel) { audio::stopMusic(); musicChannel = 0xFF; }
        return;
    }
    const uint8_t *table = store::block(pack.sounds), *e = table + 1;
    for (int i = table[0]; i; i--, e += 5) {
        if (e[0] != n) continue;
        const uint16_t at = (uint16_t)(e[3] | e[4] << 8);
        const uint8_t priority = e[1], steps = e[2];
        const uint8_t *data = store::block((uint8_t)(pack.sounds + at / BLOCK)) + at % BLOCK;
        if (steps) {
            static uint8_t turn;
            turn = (turn + 1) & 3;      // the one before may still be sounding
            effects[turn].steps = (const audio::Step *)data;
            effects[turn].n = steps;
            effects[turn].flags = priority;
            audio::sfx(turn);
        } else if (musicChannel != channel || musicNow != n || !audio::musicPlaying()) {
            audio::music(data, priority);   // a loop goes on by itself: the script starts it again every 8 s
            musicChannel = channel;
            musicNow = n;
        }
        return;
    }
    if (channel == musicChannel) { audio::stopMusic(); musicChannel = 0xFF; }   // wind: too soft for a buzzer
}

static void quiet() { audio::stopMusic(); audio::setOn(false); audio::setOn(true); musicChannel = 0xFF; }

#ifndef BTF_KIT
static void message(const char *a, const char *b) {
    gfx_wait();
    static const uint16_t two[2] = { 0x0000, 0xFFFF };
    gfx_setPalette(two, 2);
    gfx_clear(0);
    text35(64 - text35Width(a) / 2, 32, a, 1);
    text35(64 - text35Width(b) / 2, 42, b, 1);
    gfx_flush();
}

void cardGone() {
    message("NO SD CARD, OR NO", "BTF.DAT ON IT");
    for (;;) {                          // START still leads to the menu
        if (!chgame.nextFrame()) continue;
        chgame.pollButtons();
        if (chgame.justPressed(A_BUTTON)) NVIC_SystemReset();
    }
}
#else
[[noreturn]] void cardGone() { chgame.exitToMenu(); }       // cannot happen: the file is built in
#endif

}  // namespace board

#ifdef BTF_REPLAY
static uint16_t keyAt;
static uint8_t keyLeft, keyNow;
static uint8_t readKeys() {
    if (!keyLeft) {
        const uint8_t *p = store::block((uint8_t)(pack.keys + keyAt / BLOCK)) + keyAt % BLOCK;
        keyNow = p[0]; keyLeft = p[1];
        if (keyLeft) keyAt += 2; else { keyNow = 0; keyLeft = 1; }
    }
    keyLeft--;
    return keyNow;
}
#endif

#ifndef BTF_REPLAY
// The stage reached, kept in flash, so the game can go on from there.
struct Progress { uint8_t part; };
static const uint32_t MAGIC = save::magic("BTFS");

static void start(uint8_t part);

static void remember(uint8_t part) {
    if (store::demo()) return;          // one stage: nothing to go on from
    Progress p = { 0 };
    save::load(MAGIC, 1, p);
    const uint8_t now = part == 7 ? 0 : part;   // seen the ending: from the beginning next time
    if (p.part == now || (part < 2)) return;
    p.part = now;
    gfx_wait();
    save::store(MAGIC, 1, p);
}

// At power-on, if there is a stage to go on from.
static uint8_t reached;                 // that stage; 0: no menu, the game is on
static bool whole;                      // played from the beginning, so its time counts (for the kit)

static void menu() {
    static bool fresh, drawn;
    if (!chgame.nextFrame()) return;
    chgame.pollButtons();
    if (chgame.justPressed(A_BUTTON) || chgame.justPressed(START_BUTTON)) {
        const uint8_t part = fresh ? 0 : reached;
        reached = 0;
        start(part);
        return;
    }
    if (chgame.justPressed(UP_BUTTON) || chgame.justPressed(DOWN_BUTTON)) { fresh = !fresh; drawn = false; }
    if (drawn) return;
    drawn = true;
    static const uint16_t colours[4] = { 0x0000, 0x4228, 0xFFFF, 0xE8E8 };
    enum { Y = (GFX_H - SCREEN_H) / 2 };
    char go[] = "CONTINUE STAGE 0";
    go[15] = (char)('0' + reached);
    gfx_wait();
    gfx_setPalette(colours, 4);
    gfx_clear(0);
    text35(64 - text35Width("BEYOND THE FISSURE") / 2, Y + 16, "BEYOND THE FISSURE", 3);
    text35(64 - text35Width(go) / 2, Y + 40, go, fresh ? 1 : 2);
    text35(64 - text35Width("NEW GAME") / 2, Y + 52, "NEW GAME", fresh ? 2 : 1);
    gfx_flushAsync();
}

// Pressed and let go, and no other button with it: START and SELECT together are the kit's menu.
static bool tapped(uint8_t button) {
    static uint8_t armed;
    if (chgame.justPressed(button)) armed |= button;
    if (chgame.anyPressed((uint8_t)~button)) armed &= (uint8_t)~button;
    if (!(armed & button) || chgame.pressed(button)) return false;
    armed &= (uint8_t)~button;
    return true;
}
#endif

static void start(uint8_t part) {
    board::quiet();                     // before the blocks it plays from are gone
    if (part != stats.part || !stats.ticks) {
        if (!store::part(part)) board::cardGone();
        stats.part = part;
#ifndef BTF_REPLAY
        if (part < 2) whole = true;
        remember(part);
#else
        keyAt = 1024; keyLeft = 0;
        if (!stats.ticks) {             // as the run before this part left it
            static uint8_t state[engine::STATE];
            memcpy(state, store::block(pack.keys), 512);
            memcpy(state + 512, store::block((uint8_t)(pack.keys + 1)), sizeof state - 512);
            engine::restore(state);
        }
#endif
    }
    engine::start(part);
    due = micros();
}

void setup() {
    chgame.boot();
    gfx_begin(GFX_DIV2, GFX_12BPP);
#ifdef BTF_KIT
    gfx_setBars(TOP);
#else
    gfx_directFillRect(0, 0, 128, 128, 0);
    gfx_setPanelOffsets(0xC8, 2, 3 + TOP);
#endif
    audio::begin(board::effects, 4);
    audio::setMusic(audio::LEAD);
    chgame.setFrameRate(50);
    stats.magic = 0x42544653;
    if (!store::begin()) board::cardGone();
    engine::reset();
#if defined(BTF_REPLAY) || BTF_PART
    start(BTF_PART);
#else
    Progress p = { 0 };
    if (!store::demo() && save::load(MAGIC, 1, p) && p.part >= 2 && p.part <= 6) reached = p.part;
    else start(0);
#endif
#ifdef BTF_STACK
    uint32_t sp;                        // not the frame's address: this is all one frame with main()
    __asm volatile("mv %0, sp" : "=r"(sp));
    noInterrupts();
    for (uint32_t p = (uint32_t)&_end; p < sp; p += 4) *(volatile uint32_t *)p = 0x5AFE5AFE;
    interrupts();
#endif
}

void loop() {
#ifdef BTF_ONE_PART
    if (stats.done) return;
#endif
#ifndef BTF_REPLAY
    if (reached) { menu(); return; }
#endif
    const uint32_t begun = micros();
#ifdef BTF_KIT
    audio::update();                    // no timer plays the notes there
#endif
    if ((int32_t)(begun - due) < 0) return;
    if (begun - due > 5 * TICK_US) { stats.behind += begun - due - 5 * TICK_US; due = begun - 5 * TICK_US; }   // slower, rather than ever later
    due += TICK_US;

    chgame.pollButtons();
    int lr, ud;
    bool action;
#ifdef BTF_REPLAY
    const uint8_t k = readKeys();
    lr = k & 1 ? 1 : k & 2 ? -1 : 0; ud = k & 4 ? 1 : k & 8 ? -1 : 0; action = k & 16;
#else
    lr = chgame.pressed(RIGHT_BUTTON) - chgame.pressed(LEFT_BUTTON);
    ud = chgame.anyPressed(UP_BUTTON | B_BUTTON) ? -1 : chgame.pressed(DOWN_BUTTON);
    static bool released;               // the press that chose NEW GAME does not also skip the prologue
    released |= !chgame.pressed(A_BUTTON);
    action = released && chgame.pressed(A_BUTTON);
    if (tapped(SELECT_BUTTON)) engine::wanted = (uint8_t)stats.part;
#endif
    // the prologue's script lets A skip it; START does too
#ifndef BTF_REPLAY
    if (!stats.part && tapped(START_BUTTON)) { start(1); return; }
#endif
    store::tick();
    engine::input(lr, ud, action);
    const uint32_t shown = stats.shown, reads = stats.reads;
    engine::tick();
    audio::update();

    const uint8_t p = (uint8_t)stats.part;
    const uint32_t took = micros() - begun;
    stats.ticks++;
    stats.busy += took;
    if (took > stats.worstTick) stats.worstTick = took;
    stats.partTime[p] += took; stats.partTicks[p]++;
#ifdef BTF_REPLAY
    stats.sum = engine::sum(stats.sum);
#endif
    stats.partShown[p] += stats.shown - shown; stats.partReads[p] += stats.reads - reads;

    if (engine::wanted != engine::NOTHING) {
#ifdef BTF_ONE_PART
        if (engine::wanted != stats.part) { stats.done = 1; return; }
#endif
        start(engine::wanted);
    }
}
