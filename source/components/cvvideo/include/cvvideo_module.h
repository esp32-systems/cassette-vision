// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvvideo_module.h
//      Purpose :   The µPD777's video : the raster, the line buffers and the sprite renderer
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      documents/development/hardware.md §2 and §4. The raster counts 91 cycles a line and 263 or 264
//      lines a field (PD777's CRT). H=>NRM adds a sprite (its 4 bytes, read then) to the row
//      of 4 lines it is on ; at the end of vertical blank the rows collected are a frame.
//
//      The frame is drawn a row at a time onto a grid of quarter dots (bent sprites move a
//      quarter dot a line) : 91 dots x 4 = 364 cells across, 4 lines down, a colour each.
//      The machine decides what to do with the cells (cassvision : 3 pixels a cell, 3
//      lines a line).
//
//      Plain C, no platform dependencies.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define CVV_CYCLES_PER_LINE (91)                                                    // CPU cycles (dots) a line
#define CVV_DOTS            (91)                                                    // Dots across, 0-90
#define CVV_ROWS            (60)                                                    // Rows of 4 lines
#define CVV_VBLANK_LINES    (24)                                                    // Lines 0-23 are vertical blank
#define CVV_HBLANK_DOTS     (16)                                                    // Dots 0-15 are horizontal blank
#define CVV_ROW_SPRITES     (12)                                                    // Line buffer stages
#define CVV_OVERLAP         (5)                                                     // Sprites that can overlap at a dot
#define CVV_SUBDOTS         (4)                                                     // Quarter dots a dot
#define CVV_CELLS           (CVV_DOTS * CVV_SUBDOTS)                                // Cells across a line
#define CVV_LINES_PER_ROW   (4)

typedef struct _CVVCOMMAND {
    uint8_t data[4];                                                                // The sprite's RAM group, when sent
} CVVCOMMAND;

typedef struct _CVVFRAME {                                                          // What is drawn
    CVVCOMMAND command[CVV_ROWS][CVV_ROW_SPRITES];
    uint8_t    count[CVV_ROWS];
    uint8_t    mode[CVV_ROWS];                                                      // MODE as each row was shown
} CVVFRAME;

typedef struct _CVVIDEO {
    uint8_t  hc;                                                                    // Horizontal counter, 0-90
    uint16_t vc;                                                                    // Vertical counter
    uint8_t  field;                                                                 // 0 or 1 (262 or 263 lines)
    bool     vblankCalled;                                                          // J VBLK run this frame
    CVVFRAME building;                                                              // The frame being sent
    CVVFRAME shown;                                                                 // The last frame finished
    uint32_t frameCount;                                                            // Frames finished (shown changed)
    uint8_t  mode;                                                                  // MODE now
    const uint8_t *patterns;                                                        // 128 x 8 rows (cart PATT)
    const uint8_t *bent;                                                            // 128 bits (cart BENT)
    uint8_t  xRepeat[4];                                                            // XREP
    uint8_t  hit[CVV_ROWS][CVV_DOTS];                                               // Drawn by a sprite (the gun)
} CVVIDEO;

//
//      Events from a cycle.
//
#define CVV_EVENT_4H        (1)                                                     // A 4 line boundary (ySUB cleared)
#define CVV_EVENT_FRAME     (2)                                                     // A new frame to show
#define CVV_EVENT_FIELD     (4)                                                     // Vertical blank ended

void CVVReset(CVVIDEO *video,const uint8_t *patterns,const uint8_t *bent,const uint8_t *xRepeat);
int CVVStep(CVVIDEO *video);                                                        // One CPU cycle ; CVV_EVENT_ bits
void CVVAddSprite(CVVIDEO *video,const uint8_t *data);                              // H=>NRM, data = RAM[H*4..]
void CVVSetMode(CVVIDEO *video,uint8_t mode);
static inline bool CVVIsVBlank(const CVVIDEO *video) { return video->vc < CVV_VBLANK_LINES; }
static inline bool CVVIs4HBlank(const CVVIDEO *video) { return (video->vc & 3) == 0; }

//
//      Drawing a row of the shown frame : cells[line][cell], each $RRGGBB.
//
typedef uint32_t CVVROWCELLS[CVV_LINES_PER_ROW][CVV_CELLS];
void CVVRenderRow(CVVIDEO *video,int row,CVVROWCELLS cells);
uint32_t CVVBackgroundColour(uint8_t mode);
uint32_t CVVSpriteColour(int prioRGB);
