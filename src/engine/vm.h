#pragma once

#include "types.h"
#include "video.h"
#include "resource.h"
#include "sound.h"

#define VM_NUM_THREADS 64
#define VM_NUM_VARIABLES 256

// Script variable indices (DOS/Amiga layout, cf. rawgl script.h)
#define VAR_RANDOM_SEED          0x3C
#define VAR_SCREEN_NUM           0x67
#define VAR_LAST_KEYCHAR         0xDA
#define VAR_HERO_POS_UP_DOWN     0xE5
#define VAR_MUSIC_SYNC           0xF4
#define VAR_SCROLL_Y             0xF9
#define VAR_HERO_ACTION          0xFA
#define VAR_HERO_POS_JUMP_DOWN   0xFB
#define VAR_HERO_POS_LEFT_RIGHT  0xFC
#define VAR_HERO_POS_MASK        0xFD
#define VAR_HERO_ACTION_POS_MASK 0xFE
#define VAR_PAUSE_SLICES         0xFF

#define VM_NO_SETVEC_REQUESTED 0xFFFF
#define VM_INACTIVE_THREAD     0xFFFF

class VirtualMachine {
public:
    VirtualMachine(Video &video, Resource &resource);
    ~VirtualMachine();

    bool init();
    void reset();
    void setupPart(uint16_t partId);

    // One engine frame: apply thread requests, run all active threads.
    void runFrame();

    bool isHalted() const { return _halted; }
    uint16_t getCurrentPart() const { return _resource.getCurrentPart(); }

    int16_t getVariable(uint8_t index) const { return _variables[index]; }

    void setVariable(uint8_t index, int16_t value) { _variables[index] = value; }

    void updateInput(int16_t lr, int16_t ud, bool action);
    void attachSound(Sound *sound) { _sound = sound; }

    // Test & Debug helper: Execute custom bytecode stream directly
    void executeCustomBytecode(const uint8_t *bytecode, uint16_t startPc = 0) {
        _segBytecode = bytecode;
        _stackPtr = 0;
        _breakThread = false;
        _halted = false;
        _executedOps = 0;
        executeThread(startPc);
        _tasks[0][0] = _pc;
    }

private:
    void setupTasks();
    void runTasks();
    void executeThread(uint16_t pcOffset);
    void handleOpcode(uint8_t opcode);

    inline uint8_t fetchOpcodeByte() { return _segBytecode[_pc++]; }
    inline uint16_t fetchOpcodeWord() {
        uint16_t v = READ_BE_UINT16(_segBytecode + _pc);
        _pc += 2;
        return v;
    }

    void op_movConst();
    void op_mov();
    void op_add();
    void op_addConst();
    void op_call();
    void op_ret();
    void op_yieldTask();
    void op_jmp();
    void op_installTask();
    void op_jmpIfVar();
    void op_condJmp();
    void op_setPalette();
    void op_changeTasksState();
    void op_selectPage();
    void op_fillPage();
    void op_copyPage();
    void op_updateDisplay();
    void op_removeTask();
    void op_drawString();
    void op_sub();
    void op_and();
    void op_or();
    void op_shl();
    void op_shr();
    void op_playSound();
    void op_updateResources();
    void op_playMusic();

    Video    &_video;
    Resource &_resource;
    Sound    *_sound;

    int16_t  _variables[VM_NUM_VARIABLES];

    // Double-buffered task/state tables ([0]=current frame, [1]=next frame)
    uint16_t _tasks[2][VM_NUM_THREADS];
    uint8_t  _states[2][VM_NUM_THREADS];   // 0 = run, != 0 = paused

    uint16_t _callStack[VM_NUM_THREADS];
    uint8_t  _stackPtr;

    const uint8_t *_segBytecode;
    uint16_t _pc;            // offset into _segBytecode for current thread

    bool     _breakThread;
    uint32_t _randomSeed;
    uint16_t _requestedPart;
    bool     _halted;
    uint32_t _lastUpdateTime;
    uint32_t _executedOps;
};
