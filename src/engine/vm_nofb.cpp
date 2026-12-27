#include "vm_nofb.h"
#include "sound.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#if defined(ARDUINO)
#include <Arduino.h>
#else
#include <time.h>
static uint32_t millis() {
    return (uint32_t)(clock() * 1000 / CLOCKS_PER_SEC);
}
static void delayMillis(uint32_t ms) {
    uint32_t start = millis();
    while (millis() - start < ms) {}
}
#endif

static const int kPaulaFreq = 3546895;

static const uint16_t kPeriodTable[] = {
    0x0000, 0x0DFA, 0x0D2D, 0x0C65, 0x0BA3, 0x0AE8, 0x0A33, 0x0985,
    0x08DD, 0x083B, 0x07DF, 0x0722, 0x06CE, 0x066D, 0x05FD, 0x05B4,
    0x054C, 0x04ED, 0x0494, 0x0446, 0x03F4, 0x03B4, 0x036C, 0x0324,
    0x02F8, 0x02BA, 0x027E, 0x0242, 0x0214, 0x01EE, 0x01B8, 0x0182,
    0x0159, 0x0137, 0x010C, 0x00DE, 0x00C1, 0x00AA, 0x0091, 0x007B
};

VirtualMachineNoFB::VirtualMachineNoFB(VideoNoFB &video, Resource &resource)
    : _video(video), _resource(resource), _sound(nullptr), _halted(false), _breakThread(false),
      _requestedPart(0), _randomSeed(12345), _lastUpdateTime(0), _executedOps(0) {
    reset();
}

VirtualMachineNoFB::~VirtualMachineNoFB() {
}

void VirtualMachineNoFB::reset() {
    memset(_variables, 0, sizeof(_variables));
    memset(_tasks, 0xFF, sizeof(_tasks));
    memset(_states, 0, sizeof(_states));
    _segBytecode = nullptr;
    _pc = 0;
    _stackPtr = 0;
    _breakThread = false;
    _requestedPart = 0;
    _halted = false;
    _randomSeed = 12345;

    _variables[0x54] = 0x81;
    _variables[VAR_RANDOM_SEED] = 12345;
    _variables[0xBC] = 0x10;
    _variables[0xC6] = 0x80;
    _variables[0xF2] = 4000;
    _variables[0xDC] = 33;
    _variables[0xE4] = 20;
}

bool VirtualMachineNoFB::init() {
    reset();
    return true;
}

void VirtualMachineNoFB::setupPart(uint16_t partId) {
    if (!_resource.loadPart(partId)) {
        return;
    }

    _segBytecode = _resource.getBytecode();

    uint8_t *palBuf = _resource.getPalettes();
    if (palBuf) {
        _video.loadPalettes(palBuf);
    }

    memset(_tasks, 0xFF, sizeof(_tasks));
    memset(_states, 0, sizeof(_states));
    _tasks[0][0] = 0;
}

void VirtualMachineNoFB::setupTasks() {
    if (_requestedPart != 0) {
        setupPart(_requestedPart);
        _requestedPart = 0;
    }
    for (int i = 0; i < VM_NUM_THREADS; ++i) {
        _states[0][i] = _states[1][i];
        uint16_t n = _tasks[1][i];
        if (n != VM_INACTIVE_THREAD) {
            _tasks[0][i] = (n == 0xFFFE) ? VM_INACTIVE_THREAD : n;
            _tasks[1][i] = VM_INACTIVE_THREAD;
        }
    }
}

void VirtualMachineNoFB::runTasks() {
    if (!_segBytecode) return;
    uint32_t budget = 250000;
    for (int i = 0; i < VM_NUM_THREADS; ++i) {
        if (_states[0][i] == 0) {
            uint16_t n = _tasks[0][i];
            if (n != VM_INACTIVE_THREAD && n != 0xFFFE) {
                _stackPtr = 0;
                _breakThread = false;
                executeThread(n);
                _tasks[0][i] = _pc;
                if (budget <= _executedOps) {
                    break;
                }
            }
        }
    }
}

void VirtualMachineNoFB::runFrame() {
    if (_halted) return;
    setupTasks();
    runTasks();
}

void VirtualMachineNoFB::executeThread(uint16_t pcOffset) {
    _pc = pcOffset;
    while (!_breakThread && !_halted) {
        if (!_segBytecode || _pc >= 0xFFF0) break;
        if (++_executedOps > 250000) {
            _halted = true;
            break;
        }
        uint8_t opcode = _segBytecode[_pc++];
        if (opcode & 0x80) {
            uint16_t off = ((opcode << 8) | fetchOpcodeByte()) << 1;
            int16_t x = fetchOpcodeByte();
            int16_t y = fetchOpcodeByte();
            int16_t h = y - 199;
            if (h > 0) {
                y = 199;
                x += h;
            }
            _video.setDataBuffer(_resource.getCinematicPoly(), off);
            AWPoint pt = { x, y };
            _video.drawShape(0xFF, 64, pt);
        } else if (opcode & 0x40) {
            uint16_t off = fetchOpcodeWord() << 1;
            int16_t x = fetchOpcodeByte();
            bool useSegVideo2 = false;
            if (!(opcode & 0x20)) {
                if (!(opcode & 0x10)) {
                    x = (x << 8) | fetchOpcodeByte();
                } else {
                    x = _variables[x];
                }
            } else {
                if (opcode & 0x10) {
                    x += 0x100;
                }
            }
            int16_t y = fetchOpcodeByte();
            if (!(opcode & 0x08)) {
                if (!(opcode & 0x04)) {
                    y = (y << 8) | fetchOpcodeByte();
                } else {
                    y = _variables[y];
                }
            }
            uint16_t zoom = 64;
            if (!(opcode & 0x02)) {
                if (opcode & 0x01) {
                    zoom = _variables[fetchOpcodeByte()];
                }
            } else {
                if (opcode & 0x01) {
                    useSegVideo2 = true;
                } else {
                    zoom = fetchOpcodeByte();
                }
            }
            const uint8_t *polyBuf = useSegVideo2 ? _resource.getPolyAnim()
                                                  : _resource.getCinematicPoly();
            _video.setDataBuffer(polyBuf, off);
            AWPoint pt = { x, y };
            _video.drawShape(0xFF, zoom, pt);
        } else {
            handleOpcode(opcode);
        }
    }
}

void VirtualMachineNoFB::handleOpcode(uint8_t opcode) {
    if (opcode > 0x1A) {
        _halted = true;
        return;
    }
    switch (opcode) {
    case 0x00: op_movConst(); break;
    case 0x01: op_mov(); break;
    case 0x02: op_add(); break;
    case 0x03: op_addConst(); break;
    case 0x04: op_call(); break;
    case 0x05: op_ret(); break;
    case 0x06: op_yieldTask(); break;
    case 0x07: op_jmp(); break;
    case 0x08: op_installTask(); break;
    case 0x09: op_jmpIfVar(); break;
    case 0x0A: op_condJmp(); break;
    case 0x0B: op_setPalette(); break;
    case 0x0C: op_changeTasksState(); break;
    case 0x0D: op_selectPage(); break;
    case 0x0E: op_fillPage(); break;
    case 0x0F: op_copyPage(); break;
    case 0x10: op_updateDisplay(); break;
    case 0x11: op_removeTask(); break;
    case 0x12: op_drawString(); break;
    case 0x13: op_sub(); break;
    case 0x14: op_and(); break;
    case 0x15: op_or(); break;
    case 0x16: op_shl(); break;
    case 0x17: op_shr(); break;
    case 0x18: op_playSound(); break;
    case 0x19: op_updateResources(); break;
    case 0x1A: op_playMusic(); break;
    default:
        break;
    }
}

void VirtualMachineNoFB::op_movConst() {
    uint8_t i = fetchOpcodeByte();
    int16_t n = READ_BE_INT16(_segBytecode + _pc); _pc += 2;
    _variables[i] = n;
}

void VirtualMachineNoFB::op_mov() {
    uint8_t i = fetchOpcodeByte();
    uint8_t j = fetchOpcodeByte();
    _variables[i] = _variables[j];
}

void VirtualMachineNoFB::op_add() {
    uint8_t i = fetchOpcodeByte();
    uint8_t j = fetchOpcodeByte();
    _variables[i] += _variables[j];
}

void VirtualMachineNoFB::op_addConst() {
    uint8_t i = fetchOpcodeByte();
    int16_t n = READ_BE_INT16(_segBytecode + _pc); _pc += 2;
    _variables[i] += n;
}

void VirtualMachineNoFB::op_call() {
    uint16_t off = fetchOpcodeWord();
    if (_stackPtr == VM_NUM_THREADS) {
        _halted = true;
        return;
    }
    _callStack[_stackPtr++] = _pc;
    _pc = off;
}

void VirtualMachineNoFB::op_ret() {
    if (_stackPtr == 0) {
        _halted = true;
        return;
    }
    _pc = _callStack[--_stackPtr];
}

void VirtualMachineNoFB::op_yieldTask() {
    _breakThread = true;
}

void VirtualMachineNoFB::op_jmp() {
    uint16_t off = fetchOpcodeWord();
    _pc = off;
}

void VirtualMachineNoFB::op_installTask() {
    uint8_t i = fetchOpcodeByte();
    uint16_t n = fetchOpcodeWord();
    if (i < VM_NUM_THREADS) {
        _tasks[1][i] = n;
    }
}

void VirtualMachineNoFB::op_jmpIfVar() {
    uint8_t i = fetchOpcodeByte();
    --_variables[i];
    if (_variables[i] != 0) {
        op_jmp();
    } else {
        _pc += 2;
    }
}

void VirtualMachineNoFB::op_condJmp() {
    uint8_t op = fetchOpcodeByte();
    const uint8_t var = fetchOpcodeByte();
    int16_t b = _variables[var];
    int16_t a;
    if (op & 0x80) {
        a = _variables[fetchOpcodeByte()];
    } else if (op & 0x40) {
        a = READ_BE_INT16(_segBytecode + _pc); _pc += 2;
    } else {
        a = fetchOpcodeByte();
    }
    bool expr = false;
    switch (op & 7) {
    case 0: expr = (b == a); break;
    case 1: expr = (b != a); break;
    case 2: expr = (b > a);  break;
    case 3: expr = (b >= a); break;
    case 4: expr = (b < a);  break;
    case 5: expr = (b <= a); break;
    default:
        break;
    }
    if ((op & 7) == 0 && (op & 0x80) != 0 && var == 0x29 &&
        _resource.getCurrentPart() == 16000) {
        _variables[0x29] = _variables[0x1E];
        _variables[0x2A] = _variables[0x1F];
        _variables[0x2B] = _variables[0x20];
        _variables[0x2C] = _variables[0x21];
        _variables[0x32] = 6;
        _variables[0x64] = 20;
        expr = true;
    }
    if (expr) {
        uint16_t off = fetchOpcodeWord();
        _pc = off;
        if (var == VAR_SCREEN_NUM && _resource.getCurrentPart() != 0) {
            int pal = -1;
            switch (_resource.getCurrentPart()) {
            case 16004:
                if (_variables[VAR_SCREEN_NUM] == 0x47) pal = 8;
                break;
            case 16006:
                if (_variables[VAR_SCREEN_NUM] == 0x4A) pal = 1;
                break;
            }
            if (pal != -1) {
                _video.requestPal((uint8_t)pal);
            }
        }
    } else {
        _pc += 2;
    }
}

void VirtualMachineNoFB::op_setPalette() {
    uint16_t i = fetchOpcodeWord();
    _video.requestPal(i >> 8);
}

void VirtualMachineNoFB::op_changeTasksState() {
    uint8_t start = fetchOpcodeByte();
    uint8_t end = fetchOpcodeByte() & (VM_NUM_THREADS - 1);
    if (end < start) {
        return;
    }
    uint8_t state = fetchOpcodeByte();

    if (state == 2) {
        for (; start <= end; ++start) {
            _tasks[1][start] = 0xFFFE;
        }
    } else if (state < 2) {
        for (; start <= end; ++start) {
            _states[1][start] = state;
        }
    }
}

void VirtualMachineNoFB::op_selectPage() {
    uint8_t page = fetchOpcodeByte();
    _video.setWorkPagePtr(page);
}

void VirtualMachineNoFB::op_fillPage() {
    uint8_t page = fetchOpcodeByte();
    uint8_t color = fetchOpcodeByte();
    _video.fillPage(page, color);
}

void VirtualMachineNoFB::op_copyPage() {
    uint8_t src = fetchOpcodeByte();
    uint8_t dst = fetchOpcodeByte();
    _video.copyPage(src, dst, _variables[VAR_SCROLL_Y]);
}

void VirtualMachineNoFB::op_updateDisplay() {
    uint8_t page = fetchOpcodeByte();
    _variables[0xF7] = 0;
    _video.updateDisplay(page);
}

void VirtualMachineNoFB::op_removeTask() {
    _pc = VM_INACTIVE_THREAD;
    _breakThread = true;
}

void VirtualMachineNoFB::op_drawString() {
    uint16_t strId = fetchOpcodeWord();
    uint16_t x = fetchOpcodeByte();
    uint16_t y = fetchOpcodeByte();
    uint8_t color = fetchOpcodeByte();
    _video.drawString(color, x, y, strId);
}

void VirtualMachineNoFB::op_sub() {
    uint8_t i = fetchOpcodeByte();
    uint8_t j = fetchOpcodeByte();
    _variables[i] -= _variables[j];
}

void VirtualMachineNoFB::op_and() {
    uint8_t i = fetchOpcodeByte();
    uint16_t n = fetchOpcodeWord();
    _variables[i] = (uint16_t)_variables[i] & n;
}

void VirtualMachineNoFB::op_or() {
    uint8_t i = fetchOpcodeByte();
    uint16_t n = fetchOpcodeWord();
    _variables[i] = (uint16_t)_variables[i] | n;
}

void VirtualMachineNoFB::op_shl() {
    uint8_t i = fetchOpcodeByte();
    uint16_t n = fetchOpcodeWord();
    _variables[i] = (uint16_t)_variables[i] << n;
}

void VirtualMachineNoFB::op_shr() {
    uint8_t i = fetchOpcodeByte();
    uint16_t n = fetchOpcodeWord();
    _variables[i] = (uint16_t)_variables[i] >> n;
}

static int getSoundFreqNoFB(uint8_t period) {
    if (period == 0 || period >= 40) return 22050;
    uint16_t val = kPeriodTable[period];
    if (val == 0) return 22050;
    return kPaulaFreq / (val * 2);
}

void VirtualMachineNoFB::op_playSound() {
    uint16_t resNum = fetchOpcodeWord();
    uint8_t freq = fetchOpcodeByte();
    uint8_t vol = fetchOpcodeByte();
    uint8_t channel = fetchOpcodeByte();
    if (_sound) {
        _sound->playSound(resNum, freq, vol, channel & 3, getSoundFreqNoFB(freq));
    }
}

void VirtualMachineNoFB::op_updateResources() {
    uint16_t num = fetchOpcodeWord();
    if (num == 0) {
        if (_sound) {
            _sound->stopAll();
        }
        _resource.invalidateRes();
        return;
    }
    if (num > 16000) {
        _requestedPart = num;
        return;
    }
    _resource.loadEntry(num);
}

void VirtualMachineNoFB::op_playMusic() {
    uint16_t resNum = fetchOpcodeWord();
    uint16_t delay_ = fetchOpcodeWord();
    uint8_t pos = fetchOpcodeByte();
    if (_sound) {
        _sound->playMusic(resNum, delay_, pos);
    }
}

void VirtualMachineNoFB::updateInput(int16_t lr, int16_t ud, bool action) {
    int16_t m = 0;
    if (lr > 0) { m |= 1; }
    else if (lr < 0) { m |= 2; }
    if (ud > 0) { m |= 4; }

    _variables[VAR_HERO_POS_UP_DOWN] = ud;

    if (ud < 0) { ud = -1; m |= 8; }

    _variables[VAR_HERO_POS_JUMP_DOWN] = ud;
    _variables[VAR_HERO_POS_LEFT_RIGHT] = lr;
    _variables[VAR_HERO_POS_MASK] = m;

    int16_t button = action ? 1 : 0;
    if (button) {
        m |= 0x80;
    }

    _variables[VAR_HERO_ACTION] = button;
    _variables[VAR_HERO_ACTION_POS_MASK] = m;

    _randomSeed = _randomSeed * 1103515245 + 12345;
    _variables[VAR_RANDOM_SEED] = (int16_t)(_randomSeed >> 16);
}
