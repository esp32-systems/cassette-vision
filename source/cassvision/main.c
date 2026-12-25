// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Epoch Cassette Vision emulator
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs a cartridge (.cvc, documents/cartformat.md) in real time, a field every 1/59.94s. Scroll Lock
//      stops it, in the debugger (the runtime's -debug starts it stopped), and Print Screen opens the
//      menu. It has no ROM of its own : a cartridge is all there is, so it starts with the list of them.
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -cart <file>        The cartridge. -load is the same
//          -speed <n>          Run at n times the speed, 1-16 ; 0 (or max) is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the RAM and registers when it closes
//          -start <n>          Press START for 10 frames, from frame n
//          -random <seed>      Press the controls at random
//

#include "cvpc.h"
#include "input.h"
#include "menu.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

static const char *cartOption = NULL;
static const char *screenshot = NULL,*dumpFile = NULL;
static int speedOption = -1,framesOption = 0,startOption = -1;
static uint32_t randomOption = 0;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-cart") == 0 || strcmp(option,"-load") == 0) cartOption = value;
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
        if (strcmp(option,"-start") == 0) startOption = atoi(value);
        if (strcmp(option,"-random") == 0) randomOption = strtoul(value,NULL,0);
    }
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(screenshot,"wb");
    if (f == NULL) { LOG("Can't write %s",screenshot);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save the RAM and registers, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(const char *name,CVMACHINE *m) {
    FILE *f = fopen(name,"wb");
    if (f == NULL) { LOG("Can't write %s",name);return false; }
    const UPD777 *c = &m->cpu;
    fwrite(c->ram,1,UPD_RAM_SIZE,f);
    fprintf(f,"\nA1 %02X A2 %02X A3 %02X A4 %02X H %02X L %d X4 %02X L2 %d STB %X PC %03X SKIP %d\n",
              c->a1,c->a2,c->a3,c->a4,c->h,c->l,c->x4,c->l2,c->stb,c->pc,c->skip);
    fprintf(f,"STACK %03X %03X %03X MODE %02X FLS %02X FRS %02X VC %d HC %d FRAMES %u CYCLES %u\n",
              c->stack[0],c->stack[1],c->stack[2],c->mode,c->fls,c->frs,m->video.vc,m->video.hc,
              (unsigned)m->video.frameCount,(unsigned)c->cycles);
    return fclose(f) == 0;
}

/**
 * @brief      The first frame is about to be run, or the next : anything the options want of it.
 */
static void _BeforeFrame(void) {
    const int frame = CONGetFrameCount();
    if (startOption >= 0 && frame == startOption) CONHoldControls(CONHOLD_START,10);
    if (framesOption > 0 && frame + 1 >= framesOption) CONDrawNextFrame();          // (The last one's is the picture.)
}

/**
 * @brief      Run the Cassette Vision.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    CONInitialise();
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    SETLoad();
    _Options();
    if (speedOption >= 0) CONSetSpeed(speedOption);
    CONSetRandom(randomOption);
    if (cartOption != NULL) CONInsertCartridge(cartOption);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("Cassette Vision running : Print Screen the menu, Scroll Lock the debugger");
    if (CONGetCartridge() == NULL && framesOption == 0) MENOpenCartridges();
    while (COMAppRunning()) {
        PROFILE_START();
        CTLUpdate();                                                                // Commands from control.py
        PROFILE_NEXT(PROF_CONTROL);
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the console is stopped
        INPUpdate();
        _BeforeFrame();
        PROFILE_NEXT(PROF_MENU);
        const bool frame = CONUpdate();
        _profileTime = CONCycleCount();                                             // (CONRunFrame() counts its own.)
        if (frame && framesOption > 0 && (int)CONGetFrameCount() >= framesOption) break;
        COMUpdate();
        PROFILE_NEXT(PROF_UPDATE);
    }
    if (screenshot != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory(dumpFile,CONGetMachine())) return 1;
    return 0;
}
