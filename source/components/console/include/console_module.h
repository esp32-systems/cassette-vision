// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      console_module.h
//      Purpose :   The Cassette Vision, running on the display, interface.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"
#include "cassvision_module.h"

#define CON_MAX_SPEED       (16)                                                    // Times real speed ; 0 is flat out

//
//      The console (console_machine.c). File names are on the storage (the SD card) ; in the runtime, a
//      file on the PC is used if there is one of that name.
//
bool CONInitialise(void);                                                           // The display, sound and storage must be started
CVMACHINE *CONGetMachine(void);
bool CONInsertCartridge(const char *name);                                          // NULL : none. Resets
const char *CONGetCartridge(void);                                                  // Its file, or NULL
bool CONReadCartridge(const char *name,CVCART *cart);                               // Only read one
void CONReset(void);
void CONRunFrame(bool draw);                                                        // One field, a 60th of a second
uint32_t CONGetFrameCount(void);                                                    // Fields run since it started
//
//      The display (console_display.c)
//
void CONClearDisplay(void);                                                         // And draw it all next time
void CONDrawPicture(void);                                                          // The lines that have changed
//
//      The controls (console_controls.c)
//
enum { CONHOLD_START = 1,CONHOLD_SELECT = 2,CONHOLD_AUX = 4,CONHOLD_LEVER1 = 8,CONHOLD_LEVER2 = 0x20, // (A lever : left, then right)
       CONHOLD_PUSH = 0x80,CONHOLD_TRIGGER = 0x800 };
void CONReadControls(void);                                                         // Keyboard, gamepads, mouse
void CONWaitControls(void);                                                         // Ignore what is down now, until it is let go
void CONHoldControls(uint32_t controls,int frames);                                 // control.py ; 0 frames : until changed
void CONHoldDial(int dial,int value);                                               // 1-4, 0-125 ; -1 lets go
void CONHoldAim(int x,int y);                                                       // The gun, in dots ; -1 lets go
void CONSetCourse(int course);                                                      // The slide switch, 1-5
int CONGetCourse(void);
void CONSetRandom(uint32_t seed);                                                   // Press them at random (testing)
//
//      Running it at the right speed (console_run.c)
//
bool CONUpdate(void);                                                               // Run a field if it is time : true if it did
void CONSetSpeed(int times);                                                        // 1-16 ; 0 flat out
int CONGetSpeed(void);
uint32_t CONFrameMicroseconds(void);                                                // How long a field takes, at the speed
void CONPause(bool on);
bool CONIsPaused(void);
void CONRunFrames(uint32_t frames);                                                 // Run them, then pause
uint32_t CONFramesLeft(void);
uint32_t CONGetFramesDrawn(void);                                                   // Ever
void CONDrawNextFrame(void);                                                        // Whatever the speed (a screenshot)
const char *CONBuildCommit(void);
//
//      Where the main loop's time goes, in CONCycleCount() units (totals, for PROFILE).
//
uint32_t CONCycleCount(void);                                                       // (console_profile.c)
uint32_t CONCycleRate(void);                                                        // A second
//
enum { PROF_MACHINE,PROF_VIDEO,PROF_FRAME,PROF_CONTROL,PROF_MENU,PROF_UPDATE,PROF_COUNT };
extern uint64_t conProfile[PROF_COUNT];
#define PROFILE_START()     uint32_t _profileTime = CONCycleCount()
#define PROFILE_NEXT(n)     { uint32_t _t = CONCycleCount();conProfile[n] += _t - _profileTime;_profileTime = _t; }
extern uint64_t conBusyMicroseconds;                                                // Time in CONRunFrame
