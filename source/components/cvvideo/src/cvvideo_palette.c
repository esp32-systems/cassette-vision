// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvvideo_palette.c
//      Purpose :   The colours
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The real colours are not known : the chip puts out luminance and colour difference
//      levels, not RGB (documents/development/hardware.md §4.5-4.6). These are PD777's tables, tuned by
//      eye against photographs (PD777Config.cpp, MIT ; the background's HSV values made
//      into RGB). One slot PD777 sets twice by mistake (BRIGHTNESS 0 HUE 1 BLACK 1, cyan)
//      is given the value the pattern of the table calls for.
//
// *******************************************************************************************
// *******************************************************************************************

#include "cvvideo_module.h"

//
//      Background : MODE bits 5-0, BRIGHTNESS HUE BLACK/PRIO R G B.
//
static const uint32_t backgroundColours[64] = {
    0x66B0F4,0x272B89,0x6BBC6E,0x60BEC4,0xB5554F,0xE592E2,0xB2A852,0xE29956,
    0x000000,0x272B89,0x6BBC6E,0x60BEC4,0xB5554F,0xE592E2,0xB2A852,0xA5A5A5,
    0x4CBEFF,0x1E31DB,0x31D838,0x1DD7E2,0xFF3F32,0xFC7AFF,0xBFAC00,0xFF8F28,
    0x000000,0x1E31DB,0x31D838,0x1DD7E2,0xFF3F32,0xFC7AFF,0xBFAC00,0xA5A5A5,
    0xD1FFFF,0x4549A5,0xCDF4CF,0xC4FBFF,0xF4948D,0xFEE8FF,0xFFF7B2,0xFFF7B5,
    0x000000,0x272B89,0x6BBC6E,0x60BEC4,0xB5554F,0xE592E2,0xB2A852,0xA5A5A5,
    0xB2FAFF,0x3D50FF,0x98EF97,0x7FF7FF,0xFF8170,0xFDC9FF,0xFFEF60,0xFFEB87,
    0x000000,0x1E31DB,0x31D838,0x1DD7E2,0xFF3F32,0xFC7AFF,0xBFAC00,0xA5A5A5,
};

//
//      Sprites : PRIO R G B. 0:000 is never used (it shows the background).
//
static const uint32_t spriteColours[16] = {
    0x000000,0x84C3CC,0xB0DF0B,0x62CEAA,0xFF81C4,0xD088CB,0xFFA11F,0xD0D0D0,
    0x000000,0x84C3CC,0xB0DF0B,0xA4EA96,0xFF87BE,0xC6B1FF,0xFFA022,0xD0D0D0,
};

uint32_t CVVBackgroundColour(uint8_t mode) {
    return backgroundColours[mode & 0x3F];
}

uint32_t CVVSpriteColour(int prioRGB) {
    return spriteColours[prioRGB & 15];
}
