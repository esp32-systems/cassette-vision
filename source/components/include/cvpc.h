// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvpc.h
//      Purpose :   Single include file for the whole library (Cassette Vision)
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"                                                          // Hardware & logging
#include "display_module.h"                                                         // HDMI display
#include "usb_module.h"                                                             // USB devices
#include "keyboard_module.h"                                                        // Keyboard
#include "hid_module.h"                                                             // Mouse and gamepad
#include "sound_module.h"                                                           // Sound output
#include "storage_module.h"                                                         // Files : SD card or USB key
#include "upd777_module.h"                                                          // The µPD777 CPU
#include "cvvideo_module.h"                                                         // Its video
#include "cvsound_module.h"                                                         // Its sound
#include "cassvision_module.h"                                                      // The machine and cartridges
#include "console_module.h"                                                         // The console, on the display
#include "control_module.h"                                                         // Control from the PC
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"                                                           // The µPD777 debugger
#endif
