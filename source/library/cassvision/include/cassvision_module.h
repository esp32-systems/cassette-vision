// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cassvision_module.h
//      Purpose :   The Cassette Vision : the CPU, video, sound and controls of a cartridge
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine is plain C. Its front end (apps/cassvision) shows the frames, plays the
//      sound and sets the controls ; the PC's tests run it with neither.
//
//      One machine runs at a time : the CPU's bus works on the last one reset or stepped.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "upd777_module.h"
#include "cvvideo_module.h"
#include "cvsound_module.h"
#include "cvcart.h"

#define CVM_DIAL_MAX        (125)                                                   // Paddle values 0-125 (PD777)

//
//      The console's controls (documents/hardware.md §6).
//
typedef struct _CVCONTROLS {
    bool    start,select,aux;
    int8_t  lever[2];                                                               // Levers 1 and 2 : -1 L, 0, +1 R
    bool    push[4];                                                                // PUSH 1-4
    uint8_t slide;                                                                  // COURSE 1-5 (0 : none)
    uint8_t dial[4];                                                                // Dials 1-4 (UL, LL, LR, UR), 0-125
    bool    trigger;                                                                // The gun
    int     gunX,gunY;                                                              // Where it points, in dots
} CVCONTROLS;

typedef void (*CVMTRACEFUNCTION)(const UPD777 *cpu);

typedef struct _CVMACHINE {
    CVCART     cart;
    uint16_t   rom[UPD_ROM_SIZE];
    UPD777     cpu;
    CVVIDEO    video;
    CVSOUND    sound;
    CVCONTROLS controls;
    uint8_t    matrix[5];                                                           // A8-A12 : B9 = $40 .. B15 = $01
    bool       gunFired;                                                            // Trigger pulled, not yet read
    bool       lastTrigger;
    CVMTRACEFUNCTION trace;                                                         // Called before each instruction
    bool       loaded;
} CVMACHINE;

bool CVMLoad(CVMACHINE *m,const uint8_t *data,int size,char *error,int errorSize);  // A .cvc file : reset too
void CVMReset(CVMACHINE *m);
int CVMStep(CVMACHINE *m);                                                          // One cycle : CVV_EVENT_ bits
bool CVMRunField(CVMACHINE *m);                                                     // One field (1/60s) : true if a new frame
void CVMSetControls(CVMACHINE *m,const CVCONTROLS *controls);
uint8_t CVMKeyInput(CVMACHINE *m,uint8_t stb);                                      // KIN for a strobe pattern
uint16_t CVMStepOverAddress(CVMACHINE *m);                                          // After a JS at the PC ($FFFF : not one)

extern uint8_t cvFont5x7[];                                                         // 5 x 7, $20-$7F, a byte a column (bit 0 top)
