// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Epoch Cassette Vision
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs a cartridge (.cvc, documents/cartformat.md) in real time, a field every
//      1/59.94s : 23887 CPU cycles (91 a line, 262.5 lines). The cartridges on the storage
//      are listed to choose from (menu.c) ; ESC goes back to the list. In the runtime
//      (make run ARGS="..."), -cart <file> runs one at once, and -debug starts in the
//      µPD777 debugger (the Windows key, or CTRL SHIFT ALT, turns it on ; then F6 stops).
//      scripts/control.py controls it from the PC (make run ARGS=-control in the runtime).
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cassvision_app.h"
#include "usb_keycodes.h"

#define FIELD_US    (16683)                                                         // 23887.5 cycles at 1.431818MHz

CVMACHINE machine;
bool controlLoaded = false;
static const char *cartOption = NULL,*shotOption = NULL;
static bool fastOption = false;
static int fieldsOption = -1;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-fast") == 0) fastOption = true;
        if (strcmp(option,"-cart") == 0 && value != NULL) cartOption = value;
        if (strcmp(option,"-shot") == 0 && value != NULL) shotOption = value;
        if (strcmp(option,"-fields") == 0 && value != NULL) fieldsOption = atoi(value);
    }
}

/**
 * @brief      The sound output's source : the machine's two channels.
 */
static void _Sound(int16_t *stereo,int frames) {
    CVSRender(&machine.sound,stereo,frames);
}

/**
 * @brief      Load a cartridge : a file on the storage, or (in the runtime) on the PC.
 *
 * @return     true if it was loaded.
 */
static bool _Load(const char *name) {
    static uint8_t data[16384];
    int size = -1;
    int32_t h = FSOpen((char *)name);
    if (h >= 0) { size = FSRead(h,data,sizeof(data));FSClose(h); }
    #ifdef RUNTIME
    if (size < 0) {                                                                 // A file on the PC
        FILE *f = fopen(name,"rb");
        if (f != NULL) { size = fread(data,1,sizeof(data),f);fclose(f); }
    }
    #endif
    if (size < 0) { LOG("Can't read %s",name);return false; }
    char error[96];
    SNDSetSource(NULL);
    machine.sound.sampleRate = SNDGetSampleFrequency();
    if (!CVMLoad(&machine,data,size,error,sizeof(error))) { LOG("%s : %s",name,error);return false; }
    for (int d = 0;d < 4;d++) machine.controls.dial[d] = CVM_DIAL_MAX / 2;
    SNDSetSource(_Sound);
    LOG("%s : %s",name,machine.cart.title);
    CTLSetCartName(name);
    return true;
}

/**
 * @brief      LOAD, from the PC (control.py).
 */
static bool _ControlLoad(const char *name) {
    if (!_Load(name)) return false;
    controlLoaded = true;
    SCRClear();
    return true;
}

/**
 * @brief      -shot : the display as a BMP file on the PC (the frame buffer is blue, green,
 *             red, as BMP is, but BMP's lines go up the picture).
 */
static void _Screenshot(const char *name) {
    #ifdef RUNTIME
    FILE *f = fopen(name,"wb");
    uint8_t *fb = DSPGetFrameBuffer();
    if (f == NULL || fb == NULL) { LOG("Can't write %s",name);if (f) fclose(f);return; }
    uint32_t size = 54 + DSP_STRIDE * DSP_HEIGHT;
    uint8_t h[54] = { 'B','M' };
    #define PUT32(o,v) { h[o] = (v) & 0xFF;h[o+1] = ((v) >> 8) & 0xFF;h[o+2] = ((v) >> 16) & 0xFF;h[o+3] = ((v) >> 24) & 0xFF; }
    PUT32(2,size);PUT32(10,54);PUT32(14,40);PUT32(18,DSP_WIDTH);PUT32(22,DSP_HEIGHT);
    h[26] = 1;h[28] = 24;PUT32(34,DSP_STRIDE * DSP_HEIGHT);
    fwrite(h,1,54,f);
    for (int y = DSP_HEIGHT - 1;y >= 0;y--) fwrite(fb + y * DSP_STRIDE,1,DSP_STRIDE,f);
    fclose(f);
    LOG("Screenshot %s",name);
    #endif
}

/**
 * @brief      Run the loaded cartridge until ESC (or the application is closed).
 */
static void _Run(void) {
    SCRClear();
    uint64_t next = COMClockMicroseconds();
    while (COMAppRunning()) {
        if (CTLKeyPressed(KEY_ESC)) break;
        CTLUpdate(&machine);                                                        // Commands from the PC
        uint64_t now = COMClockMicroseconds();
        if (CTLIsPaused()) next = now;
        if (fastOption) next = now;
        if (now >= next && !CTLIsPaused()) {
            if (now - next > 10 * FIELD_US) next = now;                             // Too far behind : catch up.
            next += FIELD_US;
            CTLReadControls(&machine);
            #ifdef CPU_DEBUGGER
            bool frame = DBGRunField(&machine);
            bool showing = DBGIsShowing();
            #else
            bool frame = CVMRunField(&machine);
            bool showing = false;
            #endif
            if (frame && !showing) {
                SCRDrawFrame(&machine);
                if (machine.cart.keys[12] & CVC_USES_GUN) {                         // The gun's sight, on top
                    int32_t mx,my,buttons;
                    HIDGetMouseStatus(&mx,&my,&buttons);
                    SCRDrawSight(mx,my);
                }
            }
            #ifdef RUNTIME
            if (fieldsOption >= 0 && fieldsOption-- == 0) {                         // -fields : a screenshot and stop
                if (shotOption != NULL) _Screenshot(shotOption);
                SYSExit(0);
            }
            #endif
        }
        COMUpdate();
    }
    SNDSetSource(NULL);
}

/**
 * @brief      Choose cartridges and run them.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    _Options();
    CTLSetLoader(_ControlLoad);
    if (cartOption != NULL && _Load(cartOption)) _Run();
    char name[FS_MAXFILENAMESIZE + 8];
    while (COMAppRunning()) {
        if (!MENSelect(name,sizeof(name))) break;
        if (name[0] == '\0' || _Load(name)) _Run();                                // ("" : loaded from the PC)
    }
    return 0;
}
