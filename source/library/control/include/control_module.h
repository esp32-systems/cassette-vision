// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control_module.h
//      Purpose :   Control of the Cassette Vision from the PC, over the serial link
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "common_module.h"
#include "cassvision_module.h"

typedef bool (*CTLLOADFUNCTION)(const char *fileName);                              // Load and run a cartridge

void CTLUpdate(CVMACHINE *m);                                                       // Do any commands that have come.
bool CTLIsPaused(void);                                                             // Paused (PAUSE).
void CTLSetLoader(CTLLOADFUNCTION load);                                            // How LOAD runs a cartridge
void CTLSetCartName(const char *name);                                              // The cartridge running (CART)
void CTLApplyControls(CVCONTROLS *c);                                               // Add the controls held from the PC
