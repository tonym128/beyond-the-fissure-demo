#pragma once

#include "types.h"
#include "video_nofb.h"
#include "resource.h"
#include "sound.h"
#include "vm.h"

class VirtualMachineNoFB {
public:
    VirtualMachineNoFB(VideoNoFB &video, Resource &resource);
    ~VirtualMachineNoFB();

    bool init();
    void reset();
    void setupPart(uint16_t partId);

    void runFrame();

    bool isHalted() const { return _halted; }
    uint16_t getCurrentPart() const { return _resource.getCurrentPart(); }

    int16_t getVariable(uint8_t index) const { return _variables[index]; }
    void setVariable(uint8_t index, int16_t value) { _variables[index] = value; }

    void updateInput(int16_t lr, int16_t ud, bool action);
    void attachSound(Sound *sound) { _sound = sound; }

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

    VideoNoFB &_video;
    Resource  &_resource;
    Sound     *_sound;

    int16_t  _variables[VM_NUM_VARIABLES];
    uint16_t _tasks[2][VM_NUM_THREADS];
    uint8_t  _states[2][VM_NUM_THREADS];

    uint16_t _callStack[VM_NUM_THREADS];
    uint8_t  _stackPtr;

    const uint8_t *_segBytecode;
    uint16_t _pc;

    bool     _breakThread;
    uint32_t _randomSeed;
    uint16_t _requestedPart;
    bool     _halted;
    uint32_t _lastUpdateTime;
    uint32_t _executedOps;
};
