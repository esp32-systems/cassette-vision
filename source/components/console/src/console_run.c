// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      console_run.c
//      Purpose :   Running the Cassette Vision in real time, or faster.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A frame here is a field of the television's, which is 262.5 lines of 91 of the chip's cycles : 59.94 a
//      second. Frame n is due at the start time + n frames, worked out from the total, so it doesn't drift.
//
//      One that is late is still run, but isn't drawn, though 10 a second always are. If it is very late
//      it starts again from now. Faster than real, only as many are drawn as can be seen. While it is
//      paused (control.py) nothing runs, but for the frames RUN asked for.
//

#include "console_module.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#include "sound_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define FRAME_US        (16683)                                                     // 23887.5 cycles at 1.431818MHz
#define SEEN_US         (16000)                                                     // Faster than real, one is only drawn this often.
#define ALWAYS_US       (100000)                                                    // However late, one is drawn this often.
#define VERY_LATE       (10)                                                        // Frames

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static bool drawNext = false;                                                       // Whatever else, draw the next
static uint64_t startTime = 0,framesSince = 0;                                      // Frame n is due at the start + n frames
static uint32_t framesDrawn = 0;

static void _StartAgain(void) { startTime = COMClockMicroseconds();framesSince = 0; }

void CONSetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > CON_MAX_SPEED) ? CON_MAX_SPEED : times;
    _StartAgain();
}

int CONGetSpeed(void) { return speed; }

uint32_t CONFrameMicroseconds(void) {
    return speed == 0 ? FRAME_US : FRAME_US / speed;
}

void CONPause(bool on) {
    paused = on;framesLeft = 0;
    SNDMute(on);
    _StartAgain();
}

bool CONIsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void CONRunFrames(uint32_t frames) { CONPause(true);framesLeft = frames; }

uint32_t CONFramesLeft(void) { return framesLeft; }
uint32_t CONGetFramesDrawn(void) { return framesDrawn; }
void CONDrawNextFrame(void) { drawNext = true; }
const char *CONBuildCommit(void) { return BUILD_COMMIT; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool CONUpdate(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (speed != 0) {
        const uint64_t due = startTime + framesSince * FRAME_US / speed;
        if (now < due) return false;
        if (now - due > CONFrameMicroseconds() * VERY_LATE) _StartAgain();
        else draw = now - due < CONFrameMicroseconds() || now - lastDrawn >= ALWAYS_US;
    }
    if (speed != 1) draw = now - lastDrawn >= SEEN_US;
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;
    const bool showing = DBGIsShowing();                                            // Not over the debugger : all drawn again
    if (showing) draw = false;                                                      // when it goes.
    if (wasShowing && !showing) CONClearDisplay();
    wasShowing = showing;
    #endif
    if (draw) { lastDrawn = now;framesDrawn++; }
    CONRunFrame(draw);
    framesSince++;
    if (framesLeft != 0) framesLeft--;
    return true;
}
