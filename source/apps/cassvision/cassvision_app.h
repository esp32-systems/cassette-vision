// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cassvision_app.h
//      Purpose :   The Cassette Vision front end : shared between its files
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "cvpc.h"

#define SCREEN_X        (190)                                                       // Left of the picture (dot 16)
#define FIRST_DOT       (CVV_HBLANK_DOTS)                                           // Dots 16-90 are shown :
#define SHOWN_DOTS      (CVV_DOTS - FIRST_DOT)                                      // 75 x 12 = 900 pixels.
#define CELL_PIXELS     (3)                                                         // Pixels a quarter dot
#define LINE_PIXELS     (3)                                                         // Lines a scan line
#define DOT_PIXELS      (CELL_PIXELS * CVV_SUBDOTS)                                 // 12
#define ROW_PIXELS      (LINE_PIXELS * CVV_LINES_PER_ROW)                           // 12

extern CVMACHINE machine;
extern bool controlLoaded;                                                          // The PC has loaded a cartridge

void SCRClear(void);                                                                // All black, and redraw all
void SCRDrawFrame(CVMACHINE *m);                                                    // The rows that have changed
void SCRText(int x,int y,const char *text,int scale,uint32_t colour);               // Text, 5 x 7 font
void SCRFlush(void);                                                                // Show what was drawn (text)
void SCRDrawSight(int x,int y);                                                     // The gun's sight (x < 0 : none)

void CTLReadControls(CVMACHINE *m);                                                 // Keyboard, pads, mouse -> controls
bool CTLKeyPressed(uint8_t usbKey);                                                 // Gone down since last asked

bool MENSelect(char *fileName,int size);                                            // Choose a cartridge : false if closed
