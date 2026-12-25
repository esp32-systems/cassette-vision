// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   µPD777 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Running, a field runs at full speed, unless there is a breakpoint or a step over : then it is a
//      cycle at a time, and stops before either. Stopped, DBGRunField() waits here (keeping the display,
//      USB and keys going) until it is told to step or run.
//
//          Scroll Lock Stop (running), and show the debugger ; stopped, run
//          F5, ESC     Run
//          F7          Step one instruction
//          F8          Step over a JS
//          F9          Breakpoint at the top of the disassembly (again : none)
//          F2          The disassembly back to the PC
//          F1          Reset the machine
//          0-9 A-F     The disassembly's address ; with SHIFT or CTRL, the RAM's
//          TAB         Held, shows the game
//

#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

DEBUGGERSTATE dbg = {
    .running = true,
    .breakpoint = -1,
    .stepBreakpoint = -1
};

static void (*machineReset)(void) = NULL;
static void (*idle)(void) = NULL;
static bool startStopped = false,started = false;
static bool stepRequest = false,resetRequest = false,runRequest = false;
static bool runOnRelease = false;                                                   // Run when the key that asked is up.
static uint32_t lastKeyCheck,lastDraw;
static bool wasDown[256];

void DBGSetMachine(CVMACHINE *machine,void (*reset)(void)) { dbg.machine = machine;machineReset = reset; }
void DBGSetIdle(void (*function)(void)) { idle = function; }
void DBGStartStopped(void) { startStopped = true; }
bool DBGIsShowing(void) { return dbg.showing; }
bool DBGIsStopped(void) { return !dbg.running; }

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

static void _Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

/**
 * @brief      Stop : sound off, the screen showing the PC.
 */
static void _Stop(void) {
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = dbg.machine->cpu.pc;
    DBGPlatformSound(false);
    dbg.showing = true;
    for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);                    // (Scroll Lock is.)
    _Redraw();
}

/**
 * @brief      One instruction : cycles until one is fetched (what is skipped takes a cycle each).
 */
static void _StepOne(void) {
    CVMACHINE *m = dbg.machine;
    do { CVMStep(m); } while (m->cpu.skip);
}

/**
 * @brief      Run (F5, or stepping over). The instruction here is run first, as there may be a breakpoint
 *             on it.
 */
static void _Run(void) {
    _StepOne();
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();
    DBGPlatformSound(true);
}

/**
 * @brief      Where step over stops : after a JS, else -1 (it is just a step).
 */
static int _StepOverAddress(void) {
    const uint16_t over = CVMStepOverAddress(dbg.machine);
    return (over == 0xFFFF) ? -1 : over;
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down.
 */
static void _Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    #define PRESSED(k)  (keys[k] && !wasDown[k])
    bool changed = false;
    if (dbg.running) {
        if (PRESSED(KEY_SCROLLLOCK)) _Stop();
    } else {
        if (PRESSED(KEY_F1)) resetRequest = true;
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT or CTRL the data address.
                if (KBDIsKeyDown(KBD_MODIFIER)) dbg.dataAddress = ((dbg.dataAddress << 4) | i) & 0x70;
                else dbg.codeAddress = ((dbg.codeAddress << 4) | i) & (UPD_ROM_SIZE - 1);
                changed = true;
            }
        }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = dbg.machine->cpu.pc;changed = true; }
        if (PRESSED(KEY_F5) || PRESSED(KEY_ESC) || PRESSED(KEY_SCROLLLOCK)) runOnRelease = true;
        if (runOnRelease && !keys[KEY_F5] && !keys[KEY_ESC] && !keys[KEY_SCROLLLOCK]) {
            runOnRelease = false;runRequest = true;                                 // Run once the key is up, so the
        }                                                                           // program doesn't see it.
        if (PRESSED(KEY_F7)) stepRequest = true;
        if (PRESSED(KEY_F8)) {
            dbg.stepBreakpoint = _StepOverAddress();
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {
            dbg.breakpoint = (dbg.breakpoint == dbg.codeAddress) ? -1 : dbg.codeAddress;
            changed = true;
        }
        bool showing = !keys[KEY_TAB];                                              // TAB held : the display.
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    }
    for (int i = 0;i < 256;i++) wasDown[i] = keys[i];
    if (changed) _Redraw();
}

// *******************************************************************************************
//
//                                      DBGRunField()
//
// *******************************************************************************************

/**
 * @brief      Run until the field ends, or the PC is somewhere to stop.
 *
 * @return     true if a new frame is ready to show.
 */
static bool _RunToBreak(void) {
    CVMACHINE *m = dbg.machine;
    bool frame = false;
    for (int cycles = 0;cycles < 2 * 264 * CVV_CYCLES_PER_LINE;cycles++) {          // (Two fields at most.)
        const int events = CVMStep(m);
        if (events & CVV_EVENT_FRAME) frame = true;
        if (!m->cpu.skip && (m->cpu.pc == dbg.breakpoint || m->cpu.pc == dbg.stepBreakpoint)) { _Stop();break; }
        if (events & CVV_EVENT_FIELD) break;
    }
    return frame;
}

/**
 * @brief      CVMRunField(), under the debugger.
 *
 * @return     true if a new frame is ready to show. Stopped, it waits here, until something is run or the
 *             application is being closed.
 */
bool DBGRunField(void) {
    if (!started) {
        started = true;
        DBGPlatformStart();
        if (startStopped) _Stop();
    }
    _Keys();
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            machineReset();
            dbg.codeAddress = dbg.machine->cpu.pc;
            _Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {
            runRequest = false;
            _Run();
            break;
        }
        if (stepRequest) {
            stepRequest = false;
            _StepOne();
            dbg.codeAddress = dbg.machine->cpu.pc;
            _Redraw();
            return false;
        }
        if (!COMAppRunning()) return false;                                         // Closed : let the application end.
        COMUpdate();
        if (idle != NULL) idle();
        _Keys();
        if (COMClock() - lastDraw >= 100) _Redraw();
    }
    if (dbg.breakpoint < 0 && dbg.stepBreakpoint < 0) return CVMRunField(dbg.machine); // Nothing to stop at
    return _RunToBreak();
}
