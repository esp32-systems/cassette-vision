// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      console_display.c
//      Purpose :   The Cassette Vision's picture, on the display.
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A dot is 12 x 12 pixels : a quarter dot (the grid bent sprites move on) is 3 pixels
//      across, a scan line 3 lines down. 60 rows of 12 lines fill the 720 lines ; dots
//      16-90 (horizontal blank is 0-15) are 900 pixels, in the middle.
//
//      Each scan line drawn is remembered as a hash of its colours, and only lines that
//      change are sent to the display (on the board, by DMA from internal RAM).
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "console_module.h"
#include "display_module.h"
#include "hid_module.h"

#define SCREEN_X        (190)                                                       // Left of the picture (dot 16)
#define FIRST_DOT       (CVV_HBLANK_DOTS)                                           // Dots 16-90 are shown :
#define SHOWN_DOTS      (CVV_DOTS - FIRST_DOT)                                      // 75 x 12 = 900 pixels.
#define CELL_PIXELS     (3)                                                         // Pixels a quarter dot
#define LINE_PIXELS     (3)                                                         // Lines a scan line
#define ROW_PIXELS      (LINE_PIXELS * CVV_LINES_PER_ROW)                           // 12

static uint32_t lineHash[CVV_ROWS][CVV_LINES_PER_ROW];
static bool hashValid = false;
static bool lineDirty[CVV_ROWS][CVV_LINES_PER_ROW];                                // Drawn over : redraw it

/**
 * @brief      Clear the display to black, and draw the whole picture next time.
 */
void CONClearDisplay(void) {
    DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0x000000);
    DSPFlush(0,DSP_HEIGHT);
    hashValid = false;
}

static uint32_t _Hash(const uint32_t *cells,int count) {
    uint32_t h = 2166136261u;
    for (int i = 0;i < count;i++) h = (h ^ cells[i]) * 16777619u;
    return h;
}

/**
 * @brief      Draw the machine's last frame : the scan lines that have changed.
 */
static void _DrawLines(CVMACHINE *m) {
    static CVVROWCELLS cells;
    const int firstCell = FIRST_DOT * CVV_SUBDOTS,cellCount = SHOWN_DOTS * CVV_SUBDOTS;
    for (int row = 0;row < CVV_ROWS;row++) {
        CVVRenderRow(&m->video,row,cells);
        for (int l = 0;l < CVV_LINES_PER_ROW;l++) {
            uint32_t hash = _Hash(cells[l] + firstCell,cellCount);
            if (hashValid && hash == lineHash[row][l] && !lineDirty[row][l]) continue;
            lineDirty[row][l] = false;
            lineHash[row][l] = hash;
            uint8_t *buffer = DSPRowBuffer();
            uint8_t *p = buffer + SCREEN_X * DSP_BYTES_PER_PIXEL;
            for (int c = 0;c < cellCount;c++) {
                uint32_t rgb = cells[l][firstCell + c];
                uint8_t b = rgb & 0xFF,g = (rgb >> 8) & 0xFF,r = (rgb >> 16) & 0xFF;
                for (int i = 0;i < CELL_PIXELS;i++) { *p++ = b;*p++ = g;*p++ = r; }
            }
            DSPRowOutput(buffer,SCREEN_X * DSP_BYTES_PER_PIXEL,cellCount * CELL_PIXELS * DSP_BYTES_PER_PIXEL,
                         row * ROW_PIXELS + l * LINE_PIXELS,LINE_PIXELS);
        }
    }
    hashValid = true;
}

/**
 * @brief      The gun's sight : a cross, drawn over the picture. The scan lines under the
 *             last one are redrawn first (their hashes forgotten), so it leaves no trail.
 *
 * @param[in]  x     Pixel position (-1 : none)
 * @param[in]  y     Pixel position
 */
static void _DrawSight(int x,int y) {
    static int lastY = -1000;
    for (int l = lastY - 12;l <= lastY + 12;l++) {                                  // Forget what was under the last.
        if (l < 0 || l >= DSP_HEIGHT) continue;
        lineDirty[l / ROW_PIXELS][(l % ROW_PIXELS) / LINE_PIXELS] = true;
    }
    lastY = -1000;
    if (x < 0) return;
    if (x < 12) x = 12;
    if (x > DSP_WIDTH - 13) x = DSP_WIDTH - 13;
    if (y < 12) y = 12;
    if (y > DSP_HEIGHT - 13) y = DSP_HEIGHT - 13;
    lastY = y;
    DSPFillRect(x - 12,y - 1,25,3,0xFFFFFF);
    DSPFillRect(x - 1,y - 12,3,25,0xFFFFFF);
    DSPFillRect(x - 3,y - 1,7,3,0x000000);
    DSPFlush(y - 12,25);
}

/**
 * @brief      Draw the machine's picture, and the gun's sight if the cartridge has one.
 */
void CONDrawPicture(void) {
    CVMACHINE *m = CONGetMachine();
    if (!m->loaded) return;
    _DrawLines(m);
    if ((m->cart.keys[12] & CVC_USES_GUN) == 0) return;
    int32_t x,y,buttons;
    HIDGetMouseStatus(&x,&y,&buttons);
    _DrawSight(x,y);
}
