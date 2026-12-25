// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      console_machine.c
//      Purpose :   The Cassette Vision : cartridges, sound, and running a field.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine itself is plain C (components/cassvision). This gives it the storage, the display, the
//      sound output and the controls.
//
//      A cartridge is a .cvc file (documents/cartformat.md). It is read before the one that is in is
//      taken out, so one that is no good changes nothing.
//

#include <stdlib.h>
#include "console_module.h"
#include "sound_module.h"
#include "storage_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#ifdef RUNTIME
#include <sys/stat.h>
#endif

#define MAX_FILE    (16384)                                                         // Bytes in a .cvc

static CVMACHINE machine;
static char cartridgeName[FS_MAXFILENAMESIZE + 1] = "";
static uint32_t frameCount = 0;
static bool pictureWaiting = false;                                                 // One has been finished, but not drawn
uint64_t conBusyMicroseconds = 0;
uint64_t conProfile[PROF_COUNT];

CVMACHINE *CONGetMachine(void) { return &machine; }
const char *CONGetCartridge(void) { return machine.loaded ? cartridgeName : NULL; }
uint32_t CONGetFrameCount(void) { return frameCount; }

/**
 * @brief      The sound output's source : the machine's two channels.
 */
static void _Sound(int16_t *stereo,int frames) { CVSRender(&machine.sound,stereo,frames); }

/**
 * @brief      Read a file.
 *
 * @return     Its size, or -1.
 */
static int _ReadFile(const char *name,uint8_t *data) {
    #ifdef RUNTIME
    struct stat st;
    if (stat(name,&st) == 0 && S_ISREG(st.st_mode)) {
        FILE *f = fopen(name,"rb");
        if (f == NULL) return -1;
        const int n = fread(data,1,MAX_FILE,f);
        fclose(f);
        return n;
    }
    #endif
    const int32_t h = STGIsAvailable() ? FSOpen((char *)name) : -1;
    if (h < 0) return -1;
    const int32_t n = FSRead(h,data,MAX_FILE);
    FSClose(h);
    return n;
}

/**
 * @brief      Read a cartridge's file, and make sense of it.
 *
 * @return     Its size, or 0 if it isn't one. The file is in data.
 */
static int _Read(const char *name,uint8_t *data,CVCART *cart) {
    char error[96];
    const int size = _ReadFile(name,data);
    if (size < 0) { LOG("Can't read %s",name);return 0; }
    if (!CVCartRead(data,size,cart,error,sizeof(error))) { LOG("%s : %s",name,error);return 0; }
    return size;
}

bool CONReadCartridge(const char *name,CVCART *cart) {
    uint8_t *data = malloc(MAX_FILE);
    const bool ok = data != NULL && _Read(name,data,cart) > 0;
    free(data);
    return ok;
}

/**
 * @brief      Put a cartridge in, and reset.
 *
 * @param[in]  name  Its file ; NULL none.
 *
 * @return     true if it is in.
 */
bool CONInsertCartridge(const char *name) {
    if (name == NULL) {
        SNDSetSource(NULL);
        machine.loaded = pictureWaiting = false;cartridgeName[0] = '\0';
        CONClearDisplay();
        return true;
    }
    uint8_t *data = malloc(MAX_FILE);
    CVCART *cart = malloc(sizeof(CVCART));
    const int size = (data == NULL || cart == NULL) ? 0 : _Read(name,data,cart);
    if (size > 0) {
        char error[96];
        SNDSetSource(NULL);                                                         // (It uses the machine.)
        machine.sound.sampleRate = SNDGetSampleFrequency();
        CVMLoad(&machine,data,size,error,sizeof(error));
        for (int d = 0;d < 4;d++) machine.controls.dial[d] = CVM_DIAL_MAX / 2;
        snprintf(cartridgeName,sizeof(cartridgeName),"%s",name);
        pictureWaiting = false;
        CONClearDisplay();
        SNDSetSource(_Sound);
        LOG("%s : %s",name,machine.cart.title);
    }
    free(cart);free(data);
    return size > 0;
}

void CONReset(void) { if (machine.loaded) CVMReset(&machine); }

/**
 * @brief      Start with no cartridge.
 */
bool CONInitialise(void) {
    CONInsertCartridge(NULL);
    #ifdef CPU_DEBUGGER
    DBGSetMachine(&machine,CONReset);
    #endif
    return true;
}

/**
 * @brief      The gun sees what the last picture drawn had where it points, so one that isn't drawn has
 *             to be worked out all the same.
 */
static void _FindTargets(void) {
    static CVVROWCELLS cells;
    for (int row = 0;row < CVV_ROWS;row++) CVVRenderRow(&machine.video,row,cells);
}

/**
 * @brief      Read the controls, then run a field.
 *
 * @param[in]  draw  Draw the picture, if there is a new one
 */
void CONRunFrame(bool draw) {
    const uint64_t start = COMClockMicroseconds();
    PROFILE_START();
    frameCount++;
    if (!machine.loaded) return;
    CONReadControls();
    PROFILE_NEXT(PROF_FRAME);
    #ifdef CPU_DEBUGGER
    const bool frame = DBGRunField();
    if (DBGIsShowing()) draw = false;                                               // (It has just stopped.)
    #else
    const bool frame = CVMRunField(&machine);
    #endif
    PROFILE_NEXT(PROF_MACHINE);
    if (frame) pictureWaiting = true;
    if (draw && pictureWaiting) { pictureWaiting = false;CONDrawPicture(); }
    else if (frame && (machine.cart.keys[12] & CVC_USES_GUN) != 0) _FindTargets();
    PROFILE_NEXT(PROF_VIDEO);
    conBusyMicroseconds += COMClockMicroseconds() - start;
}
