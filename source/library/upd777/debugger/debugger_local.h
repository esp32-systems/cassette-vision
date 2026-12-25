// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger_local.h
//      Purpose :   µPD777 debugger internals
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "cpu_debugger.h"

typedef struct _DebuggerState {
    bool running;                                                                   // Running, not stopped
    bool showing;                                                                   // The debugger screen is shown
    uint16_t codeAddress;                                                           // Top of the disassembly
    uint8_t dataAddress;                                                            // First RAM row shown
    int breakpoint;                                                                 // The breakpoint (F9), -1 none
    int stepBreakpoint;                                                             // Where step over stops, -1 none
    CVMACHINE *machine;
} DEBUGGERSTATE;

extern DEBUGGERSTATE dbg;

//
//      The screen : a grid of characters, drawn by debugger_screen.c, shown by debugger_platform.c.
//
#define GRID_WIDTH      (42)                                                        // 40, and a blank column each side.
#define GRID_HEIGHT     (27)                                                        // 25, and a blank row above and below.
#define CELL_WIDTH      (6)                                                         // Character cell, in font pixels (5 x 7 font)
#define CELL_HEIGHT     (8)

#define DBG_BACKGROUND  (0)                                                         // Colours (indices into dbgColours[])
#define DBG_ADDRESS     (1)
#define DBG_DATA        (2)
#define DBG_HIGHLIGHT   (3)
#define DBG_BREAKPOINT  (4)

typedef struct _DebuggerCell {
    uint8_t character;                                                              // $20-$7F
    uint8_t colours;                                                                // Foreground << 4 | background
} DBGCELL;

extern DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];
extern const uint16_t dbgColours[5];                                                // 0xRGB, 4 bits each.
extern uint8_t cvFont5x7[];                                                      // 5 x 7, $20-$7F

void DBGDrawScreen(void);                                                           // Fill the grid.

void DBGPlatformStart(void);                                                        // First call of DBGRunField()
void DBGPlatformSound(bool on);                                                     // Sound on or off (stopped)
void DBGPlatformShow(void);                                                         // Show the grid, or take it off.
