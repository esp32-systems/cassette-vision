// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   µPD777 debugger : keys, running, stopping, stepping and breakpoints
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As the c65 emulator's (which is the Neo6502 emulator's). Off, a field runs at full
//      speed (CVMRunField). On and running, it runs a cycle at a time, stopping at the
//      breakpoint or the step over address. Stopped, DBGRunField waits here (keeping the
//      display, USB and keys going) until it is told to step or run, and returns no frame.
//
// *******************************************************************************************
// *******************************************************************************************

#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "debugger_local.h"

DEBUGGERSTATE dbg = {
    .running = true,
    .breakpoint = -1,
    .stepBreakpoint = -1
};

static bool startStopped = false,started = false;
static bool enabled = false;                                                        // The function keys work.
static bool stepRequest = false,resetRequest = false,runRequest = false;
static uint32_t lastKeyCheck,lastDraw;

void DBGStartStopped(void) {
    startStopped = true;
    enabled = true;
}

void DBGEnable(void) {
    if (!enabled) {
        LOG("µPD777 debugger on : F6 stops the program.");
        SNDBeep(220,150);
    }
    enabled = true;
}

bool DBGIsShowing(void) {
    return dbg.showing;
}

static void Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

static void Stop(void) {
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = dbg.machine->cpu.pc;
    DBGPlatformSound(false);
    dbg.showing = true;
    Redraw();
}

/**
 * @brief      One instruction : cycles until one is fetched (skips take a cycle each).
 */
static void StepOne(void) {
    CVMACHINE *m = dbg.machine;
    do { CVMStep(m); } while (m->cpu.skip);
}

static void Run(void) {
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();
    DBGPlatformSound(true);
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};
static bool wasDown[256];

static void Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    #define PRESSED(k)  (keys[k] && !wasDown[k])
    bool changed = false;
    if (!enabled) {
        if (keys[KEY_LEFTMETA] || keys[KEY_RIGHTMETA] ||
            ((keys[KEY_LEFTCTRL] || keys[KEY_RIGHTCTRL]) &&
             (keys[KEY_LEFTSHIFT] || keys[KEY_RIGHTSHIFT]) &&
             (keys[KEY_LEFTALT] || keys[KEY_RIGHTALT]))) DBGEnable();
        for (int i = 0;i < 256;i++) wasDown[i] = keys[i];
        return;
    }
    if (PRESSED(KEY_F1)) resetRequest = true;                                       // F1 : reset
    if (!dbg.running) {
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT the RAM address.
                if (keys[KEY_LEFTSHIFT] || keys[KEY_RIGHTSHIFT]) {
                    dbg.dataAddress = ((dbg.dataAddress << 4) | i) & 0x70;
                } else {
                    dbg.codeAddress = ((dbg.codeAddress << 4) | i) & 0x7FF;
                }
                changed = true;
            }
        }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = dbg.machine->cpu.pc;changed = true; }
        if (PRESSED(KEY_F5)) runRequest = true;
        if (PRESSED(KEY_F7)) stepRequest = true;
        if (PRESSED(KEY_F8)) {
            uint16_t over = CVMStepOverAddress(dbg.machine);
            dbg.stepBreakpoint = (over == 0xFFFF) ? -1 : over;
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {
            dbg.breakpoint = (dbg.breakpoint == dbg.codeAddress) ? -1 : dbg.codeAddress;
            changed = true;
        }
        bool showing = !keys[KEY_TAB];
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    } else {
        if (PRESSED(KEY_F6)) Stop();
    }
    for (int i = 0;i < 256;i++) wasDown[i] = keys[i];
    if (changed) Redraw();
}

// *******************************************************************************************
//
//                                     DBGRunField()
//
// *******************************************************************************************

/**
 * @brief      CVMRunField(), under the debugger.
 *
 * @return     true if a new frame is ready to show.
 */
bool DBGRunField(CVMACHINE *m) {
    dbg.machine = m;
    if (!started) {
        started = true;
        DBGPlatformStart();
        if (startStopped) Stop();
    }
    Keys();
    while (true) {
        if (resetRequest) {
            resetRequest = false;
            CVMReset(m);
            dbg.codeAddress = m->cpu.pc;
            if (!dbg.running) Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {                                                           // F5, F8 on a JS : off the
            runRequest = false;                                                     // breakpoint first.
            StepOne();
            Run();
            break;
        }
        if (stepRequest) {
            stepRequest = false;
            StepOne();
            dbg.codeAddress = m->cpu.pc;
            Redraw();
            return false;
        }
        if (!COMAppRunning()) return false;
        COMUpdate();
        Keys();
        if (COMClock() - lastDraw >= 100) Redraw();
    }
    if (!enabled || (dbg.breakpoint < 0 && dbg.stepBreakpoint < 0)) {               // Nothing to stop at : full speed.
        return CVMRunField(m);
    }
    bool frame = false;
    for (int cycles = 0;cycles < 2 * 264 * CVV_CYCLES_PER_LINE;cycles++) {
        int events = CVMStep(m);
        if (events & CVV_EVENT_FRAME) frame = true;
        if (!m->cpu.skip && (m->cpu.pc == dbg.breakpoint || m->cpu.pc == dbg.stepBreakpoint)) {
            Stop();
            return frame;
        }
        if (events & CVV_EVENT_FIELD) break;
    }
    return frame;
}
