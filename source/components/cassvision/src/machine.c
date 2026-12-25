// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      machine.c
//      Purpose :   The Cassette Vision : the CPU's bus, and running a field at a time
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU runs one instruction a cycle, and the raster advances a dot a cycle : 91 a
//      line, about 23900 a field. The console's controls go through its key matrix, wired
//      to the chip as the cartridge's KEYS chunk says (documents/cartformat.md).
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "cassvision_module.h"

static CVMACHINE *machine;                                                          // The one the bus works on

// *******************************************************************************************
//
//                                         The bus
//
// *******************************************************************************************

static void _LineBuffer(uint8_t h) {
    CVVAddSprite(&machine->video,&machine->cpu.ram[(h & 0x1F) << 2]);
}

static bool _Is4HBlank(void) {
    return CVVIs4HBlank(&machine->video);
}

static bool _IsVBlank(void) {
    machine->video.vblankCalled = true;                                             // (A frame is only shown if
    return CVVIsVBlank(&machine->video);                                            // the game waited for this.)
}

static uint8_t _KeyInput(uint8_t stb) {
    return CVMKeyInput(machine,stb);
}

static uint8_t _HorizontalCounter(void) {
    return machine->video.hc;
}

/**
 * @brief      PDn : the dial on the paddle input the cartridge wires to it. As PD777, J PDn
 *             always skips, and the value goes to M.
 */
static bool _Paddle(int n,uint8_t *value) {
    int dial = machine->cart.padl[n & 3];
    *value = (dial >= 1 && dial <= 4) ? machine->controls.dial[dial - 1] : 0;
    return true;
}

/**
 * @brief      J GPL : the gun's latch. M is 2 if the trigger was pulled (0 if not), and it
 *             skips if it was and the gun points at something drawn.
 */
static bool _GunLatch(uint8_t *value) {
    bool fired = machine->gunFired;
    machine->gunFired = false;
    *value = fired ? 0x02 : 0x00;
    if (!fired) return false;
    int x = machine->controls.gunX,y = machine->controls.gunY;
    return x >= 0 && x < CVV_DOTS && y >= 0 && y < CVV_ROWS && machine->video.hit[y][x];
}

static bool _GunSwitch(void) {
    return false;
}

static void _SetMode(uint8_t mode) {
    CVVSetMode(&machine->video,mode);
    CVSSetMode(&machine->sound,mode);
}

static void _SetSound(int channel,uint8_t value) {
    CVSWrite(&machine->sound,channel,value);
}

static const UPDBUS bus = {
    _LineBuffer,_Is4HBlank,_IsVBlank,_KeyInput,_HorizontalCounter,_Paddle,_GunLatch,_GunSwitch,_SetMode,_SetSound
};

// *******************************************************************************************
//
//                                     Loading, running
//
// *******************************************************************************************

/**
 * @brief      Load a cartridge (.cvc) and reset.
 *
 * @return     false (and why, in error) if it can't be loaded.
 */
bool CVMLoad(CVMACHINE *m,const uint8_t *data,int size,char *error,int errorSize) {
    int sampleRate = m->sound.sampleRate;
    memset(m,0,sizeof(*m));
    m->sound.sampleRate = sampleRate;
    if (!CVCartRead(data,size,&m->cart,error,errorSize)) return false;
    for (int i = 0;i < CVC_PROG_WORDS;i++) m->rom[i] = m->cart.prog[i];
    m->rom[0] = 0x000;                                                              // Address 0 is a NOP, as PD777
                                                                                    // has it : Baseball's dump has
                                                                                    // FFF there (JS 3FF, a dead end),
                                                                                    // the others 000.
    m->loaded = true;
    CVMReset(m);
    return true;
}

/**
 * @brief      Reset (the console's reset) : the CPU, the raster and the sound.
 */
void CVMReset(CVMACHINE *m) {
    machine = m;
    UPDReset(&m->cpu,m->rom,&bus,m->cart.quirks);
    CVVReset(&m->video,m->cart.patt,m->cart.bent,m->cart.xrep);
    CVSReset(&m->sound,m->sound.sampleRate);
    m->gunFired = false;
}

/**
 * @brief      One cycle : an instruction (or a skip), and a dot of the raster.
 *
 * @return     The raster's CVV_EVENT_ bits
 */
int CVMStep(CVMACHINE *m) {
    machine = m;
    if (m->trace != NULL && !m->cpu.skip) m->trace(&m->cpu);
    UPDStep(&m->cpu);
    int events = CVVStep(&m->video);
    if (events & CVV_EVENT_4H) {                                                    // ySUB cleared at 4H (PD777)
        for (int i = 0;i <= 0x18;i++) m->cpu.ram[(i << 2) | 3] &= 0x7E;
    }
    return events;
}

/**
 * @brief      Run until vertical blank next ends (a field, 1/60s).
 *
 * @return     true if a new frame is ready to show.
 */
bool CVMRunField(CVMACHINE *m) {
    if (!m->loaded) return false;
    bool frame = false;
    for (int cycles = 0;cycles < 2 * 264 * CVV_CYCLES_PER_LINE;cycles++) {         // (Two fields at most.)
        int events = CVMStep(m);
        if (events & CVV_EVENT_FRAME) frame = true;
        if (events & CVV_EVENT_FIELD) break;
    }
    return frame;
}

// *******************************************************************************************
//
//                                       The controls
//
// *******************************************************************************************

#define B9  (0x40)
#define B10 (0x20)
#define B11 (0x10)
#define B12 (0x08)
#define B13 (0x04)
#define B14 (0x02)
#define B15 (0x01)

/**
 * @brief      Set the controls : the key matrix, as the console wires it (PD777's order).
 *
 *             A8  : B15 START, B14 L1 left, B13 L1 right, B12 SELECT, B11 AUX
 *             A9  : B14 L2 left, B13 L2 right
 *             A10 : B10 PUSH 4, B9 PUSH 3
 *             A11 : B10 PUSH 2, B9 PUSH 1
 *             A12 : B15-B11 COURSE 1-5
 */
void CVMSetControls(CVMACHINE *m,const CVCONTROLS *c) {
    m->controls = *c;
    memset(m->matrix,0,sizeof(m->matrix));
    if (c->start) m->matrix[0] |= B15;
    if (c->lever[0] < 0) m->matrix[0] |= B14;
    if (c->lever[0] > 0) m->matrix[0] |= B13;
    if (c->select) m->matrix[0] |= B12;
    if (c->aux) m->matrix[0] |= B11;
    if (c->lever[1] < 0) m->matrix[1] |= B14;
    if (c->lever[1] > 0) m->matrix[1] |= B13;
    if (c->push[3]) m->matrix[2] |= B10;
    if (c->push[2]) m->matrix[2] |= B9;
    if (c->push[1]) m->matrix[3] |= B10;
    if (c->push[0]) m->matrix[3] |= B9;
    if (c->slide >= 1 && c->slide <= 5) m->matrix[4] |= B15 << (c->slide - 1);  // 1 = B15 .. 5 = B11
    if (c->trigger && !m->lastTrigger) m->gunFired = true;                         // The latch : a pull
    m->lastTrigger = c->trigger;
}

/**
 * @brief      KIN : for each A port on an active strobe (low in STB), the K inputs its
 *             pressed B keys are wired to.
 */
uint8_t CVMKeyInput(CVMACHINE *m,uint8_t stb) {
    uint8_t value = 0;
    for (int a = 0;a < 5;a++) {
        int s = m->cart.keys[a];
        if (s < 1 || s > 4 || (stb & (1 << (s - 1))) != 0 || m->matrix[a] == 0) continue;
        for (int b = 0;b < 7;b++) {                                                 // B9 + b
            if ((m->matrix[a] & (0x40 >> b)) == 0) continue;
            int k = m->cart.keys[5 + b];
            if (k >= 1 && k <= 7) value |= 1 << (k - 1);
        }
    }
    return value;
}

/**
 * @brief      Where stepping over the instruction at the PC stops : after a JS, the next
 *             address.
 *
 * @return     The address, or $FFFF if it is not a JS.
 */
uint16_t CVMStepOverAddress(CVMACHINE *m) {
    uint16_t code = m->rom[m->cpu.pc & (UPD_ROM_SIZE - 1)];
    return ((code & 0xC00) == 0xC00) ? UPDNextAddress(m->cpu.pc) : 0xFFFF;
}
