// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   µPD777 debugger, on the board and in the runtime
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined (CPU_DEBUGGER = 1 in the application's
//      Makefile). The application runs the machine with DBGRunField() in place of
//      CVMRunField(). It starts off : the function keys do nothing until it is turned on,
//      by the Windows key or CTRL SHIFT ALT held together. Then :
//
//          F1  reset               F5  run                 F6  stop
//          F7  step                F8  step over a JS      F9  breakpoint at the code address
//          F2  code address = PC   0-9 A-F  code address (SHIFT : the RAM address)
//          TAB (held) the game's display
//
//      The CPU is stepped a cycle at a time when the debugger is on, so a breakpoint is
//      just an address compared with the PC. The runtime's -debug option starts it stopped.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "cassvision_module.h"

void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
void DBGEnable(void);                                                               // Turn it on : the function keys work.
bool DBGRunField(CVMACHINE *m);                                                     // CVMRunField(), under the debugger
bool DBGIsShowing(void);                                                            // Its screen is on the display.
