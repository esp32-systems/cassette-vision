// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   µPD777 debugger, interface.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined. The console runs a field with DBGRunField(), which is
//      CVMRunField() at full speed unless there is a breakpoint. Scroll Lock stops it and shows the
//      debugger's screen ; the runtime's -debug option starts it stopped. See documents/components/upd777.md.
//
//      The screen is drawn in the middle of the display's frame buffer, over what is there, which is put
//      back when it goes. While it shows, nothing else should be drawn (DBGIsShowing()).
//

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "cassvision_module.h"

void DBGSetMachine(CVMACHINE *machine,void (*reset)(void));
void DBGSetIdle(void (*function)(void));                                            // Called all the time while stopped
void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
bool DBGRunField(void);                                                             // CVMRunField(), under the debugger
bool DBGIsShowing(void);                                                            // The debugger's screen is on the display.
bool DBGIsStopped(void);
