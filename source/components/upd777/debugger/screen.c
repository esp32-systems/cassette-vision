// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      screen.c
//      Purpose :   µPD777 debugger screen, as a grid of characters
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Rows from 0, each after a blank column :
//
//          Rows 0-10       Disassembly from the code address, in the order the CPU runs
//                          it (the LFSR's), not the order of the addresses
//          Rows 12-16      Registers, flags, the stack, the raster
//          Rows 18-24      RAM : 4 sprite groups (16 bytes) a row, 7 rows from the RAM
//                          address (00-70)
//
// *******************************************************************************************
// *******************************************************************************************

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "debugger_local.h"

#define CODE_LINES      (11)
#define REGISTER_ROW    (12)
#define MEMORY_ROW      (18)
#define MEMORY_LINES    (7)
#define LEFT_MARGIN     (1)

DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];
uint8_t dbgRowShift[GRID_HEIGHT];                                                   // (None is.)
const uint16_t dbgColours[5] = { 0x004,0x0F0,0x0FF,0xFF0,0xF00 };

static __attribute__((noinline)) void Text(int col,int row,const char *text,int colour,int background) {
    for (col += LEFT_MARGIN;*text != '\0' && col < GRID_WIDTH - LEFT_MARGIN;text++,col++) {
        int c = (uint8_t)*text;
        if (c < 0x20 || c > 0x7F) c = '?';
        dbgGrid[row][col].character = c;
        dbgGrid[row][col].colours = (colour << 4) | background;
    }
}

static void Labelled(int col,int row,const char *label,const char *fmt,unsigned value) {
    char buffer[16];
    Text(col,row,label,DBG_ADDRESS,DBG_BACKGROUND);
    snprintf(buffer,sizeof(buffer),fmt,value);
    Text(col + strlen(label) + 1,row,buffer,DBG_DATA,DBG_BACKGROUND);
}

/**
 * @brief      Lower case, but for hex numbers : after $ or &, or ending in h, or a segment before a colon.
 */
static void _LowerCase(char *p) {
    while (*p != '\0') {
        if (!isalnum((unsigned char)*p)) {
            const bool isHex = *p == '$' || *p == '&';
            p++;
            while (isHex && isxdigit((unsigned char)*p)) p++;
            continue;
        }
        char *end = p,*digits = p;
        while (isalnum((unsigned char)*end)) end++;
        while (isxdigit((unsigned char)*digits)) digits++;
        const bool isHex = (digits == end - 1 && *digits == 'h' && end - p > 2) || (digits == end && end - p == 4 && *end == ':');
        for (;p < end;p++) if (!isHex) *p = tolower((unsigned char)*p);
    }
}

/**
 * @brief      Fill the grid with the debugger screen.
 */
void DBGDrawScreen(void) {
    CVMACHINE *m = dbg.machine;
    UPD777 *cpu = &m->cpu;
    for (int row = 0;row < GRID_HEIGHT;row++) {
        for (int col = 0;col < GRID_WIDTH;col++) {
            dbgGrid[row][col].character = ' ';
            dbgGrid[row][col].colours = DBG_BACKGROUND;
        }
    }
    char buffer[64];
    uint16_t a = dbg.codeAddress;                                                   // Disassembly
    for (int row = 0;row < CODE_LINES;row++) {
        bool isPC = (a == cpu->pc);
        snprintf(buffer,sizeof(buffer),"%03X",a);
        Text(0,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_ADDRESS,(a == dbg.breakpoint) ? DBG_BREAKPOINT : DBG_BACKGROUND);
        UPDDisassemble(a,m->rom[a],buffer,sizeof(buffer),NULL);
        _LowerCase(buffer);
        buffer[36] = '\0';
        Text(4,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_DATA,DBG_BACKGROUND);
        a = UPDNextAddress(a);
    }
    int r = REGISTER_ROW;                                                           // Registers
    Labelled(0,r,"A1","%02X",cpu->a1);Labelled(6,r,"A2","%02X",cpu->a2);
    Labelled(12,r,"A3","%02X",cpu->a3);Labelled(18,r,"A4","%02X",cpu->a4);
    Labelled(25,r,"PC","%03X",cpu->pc);Labelled(32,r,"SK","%d",cpu->skip);
    r++;
    Labelled(0,r,"H","%02X",cpu->h);Labelled(6,r,"L","%d",cpu->l);
    Labelled(12,r,"X4","%02X",cpu->x4);Labelled(18,r,"L'","%d",cpu->l2);
    Labelled(25,r,"STB","%X",cpu->stb);Labelled(32,r,"M","%02X",cpu->ram[(cpu->h << 2) | cpu->l]);
    r++;
    snprintf(buffer,sizeof(buffer),"D%d G%d K%d S%d",cpu->disp,cpu->gpe,cpu->kie,cpu->sme);
    Text(0,r,buffer,DBG_DATA,DBG_BACKGROUND);
    Labelled(13,r,"MODE","%02X",cpu->mode);Labelled(21,r,"FLS","%02X",cpu->fls);Labelled(28,r,"FRS","%02X",cpu->frs);
    r++;
    snprintf(buffer,sizeof(buffer),"%03X %03X %03X",cpu->stack[0],cpu->stack[1],cpu->stack[2]);
    Text(0,r,"SP",DBG_ADDRESS,DBG_BACKGROUND);Text(3,r,buffer,DBG_DATA,DBG_BACKGROUND);
    Labelled(17,r,"VC","%03d",m->video.vc);Labelled(24,r,"HC","%02d",m->video.hc);
    Text(31,r,"BP",DBG_ADDRESS,DBG_BACKGROUND);
    if (dbg.breakpoint >= 0) snprintf(buffer,sizeof(buffer),"%03X",dbg.breakpoint); else strcpy(buffer,"---");
    Text(34,r,buffer,DBG_DATA,DBG_BACKGROUND);
    r++;
    Labelled(0,r,"CY","%010u",(unsigned)cpu->cycles);
    Labelled(17,r,"FRAME","%u",(unsigned)m->video.frameCount);
    for (int row = 0;row < MEMORY_LINES;row++) {                                    // RAM, 16 bytes (4 groups) a row
        int base = (dbg.dataAddress + row * 16) & 0x7F;
        snprintf(buffer,sizeof(buffer),"%02X",base);
        Text(0,MEMORY_ROW + row,buffer,DBG_ADDRESS,DBG_BACKGROUND);
        for (int g = 0;g < 4;g++) {
            const uint8_t *p = &cpu->ram[base + g * 4];
            snprintf(buffer,sizeof(buffer),"%02X%02X%02X%02X",p[0],p[1],p[2],p[3]);
            Text(3 + g * 9,MEMORY_ROW + row,buffer,DBG_DATA,DBG_BACKGROUND);
        }
    }
}
