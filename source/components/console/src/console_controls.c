// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      console_controls.c
//      Purpose :   The controls : the keyboard, gamepads and mouse, or control.py.
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Player 1 is the first gamepad (or the keyboard's stand in, WASD and KMIJ), with the
//      cursor keys too ; player 2 the second gamepad. How a pad works depends on the
//      cartridge's KEYS d-pad setting (documents/cartformat.md) :
//
//          0   left / right is the player's lever ; A B are PUSH 1 2 (player 2 : 3 4),
//              and X Y are PUSH 3 4 for player 1, so one player can reach all four
//          1   as 0, and up is PUSH 1 and 3, down PUSH 2 and 4 (Monster Mansion,
//              Elevator Panic)
//          2   left right up down are PUSH 1 2 3 4 (Pakpak Monster, Monster Block)
//
//      START is Return, SELECT Space, AUX Backspace, COURSE 1-5 (it stays where it is put).
//      The dials the cartridge uses are shared out, the first half to player 1, the rest
//      to player 2, and move with up and down (in d-pad setting 0) ; the mouse moving up
//      and down sets player 1's. The gun is the mouse, and its left button.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "console_module.h"
#include "display_module.h"
#include "hid_module.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"

#define PICTURE_X   (190)                                                           // Left of the picture (dot 16)
#define DOT_PIXELS  (12)                                                            // A dot's size, and a row's

#define DIAL_SPEED  (2)                                                             // A field, held

static uint8_t slide = 3;
static int32_t lastMouseY = -1;

static bool waiting = false;                                                        // For what is down to be let go
static uint32_t heldControls = 0;                                                   // From control.py : CONHOLD_ values
static int heldFrames = 0;                                                          // 0 : until changed
static int heldDials[4] = { -1,-1,-1,-1 },aimX = -1,aimY = -1;
static uint32_t randomOption = 0,randomCount = 0;                                   // -random

void CONSetCourse(int course) { slide = (course < 1) ? 1 : (course > 5) ? 5 : course; }
int CONGetCourse(void) { return slide; }
void CONWaitControls(void) { waiting = true; }
void CONHoldControls(uint32_t controls,int frames) { heldControls = controls;heldFrames = frames; }
void CONHoldDial(int dial,int value) { heldDials[(dial - 1) & 3] = (value > CVM_DIAL_MAX) ? CVM_DIAL_MAX : value; }
void CONHoldAim(int x,int y) { aimX = x;aimY = y; }
void CONSetRandom(uint32_t seed) { randomOption = seed;randomCount = 0; }

/**
 * @brief      Add the controls held from the PC.
 */
static void _AddHeld(CVCONTROLS *c) {
    if (heldControls & CONHOLD_START) c->start = true;
    if (heldControls & CONHOLD_SELECT) c->select = true;
    if (heldControls & CONHOLD_AUX) c->aux = true;
    for (int i = 0;i < 2;i++) {
        if (heldControls & (CONHOLD_LEVER1 << (i * 2))) c->lever[i] = -1;
        if (heldControls & (CONHOLD_LEVER1 << (i * 2 + 1))) c->lever[i] = 1;
    }
    for (int i = 0;i < 4;i++) if (heldControls & (CONHOLD_PUSH << i)) c->push[i] = true;
    if (heldControls & CONHOLD_TRIGGER) c->trigger = true;
    if (heldFrames > 0 && --heldFrames == 0) heldControls = 0;
    for (int i = 0;i < 4;i++) if (heldDials[i] >= 0) c->dial[i] = heldDials[i];
    if (aimX >= 0) { c->gunX = aimX;c->gunY = aimY; }
}

/**
 * @brief      Press the controls at random, for -random.
 */
static void _Random(CVCONTROLS *c) {
    static uint32_t seed = 0,held = 0;
    if (seed == 0) seed = randomOption;
    if (randomCount++ % 8 == 0) {
        seed ^= seed << 13;seed ^= seed >> 17;seed ^= seed << 5;
        held = seed;
        if (randomCount > 300 || (randomCount & 0x20) == 0) held &= ~3;             // START and SELECT, only at first
    }
    c->start = (held & 1) != 0;c->select = (held & 2) != 0;
    for (int i = 0;i < 2;i++) c->lever[i] = (int)((held >> (4 + i * 2)) & 3) % 3 - 1;
    for (int i = 0;i < 4;i++) {
        c->push[i] = (held >> (8 + i * 2) & 3) == 0;
        c->dial[i] = (held >> (16 + i * 2)) % (CVM_DIAL_MAX + 1);
    }
    c->slide = 1 + (held >> 24) % 5;
    c->trigger = (held >> 28 & 1) != 0;c->gunX = (held >> 10) % CVV_DOTS;c->gunY = (held >> 18) % CVV_ROWS;
}

/**
 * @brief      After the menu : is anything still down ? It isn't the game's, until it has been let go.
 */
static bool _IsWaiting(void) {
    if (!waiting) return false;
    waiting = false;
    for (int i = 0;i < 256;i++) waiting |= KBDIsUSBKeyDown(i);
    for (int i = 0;i < 2;i++) {
        HIDGAMEPAD *pad = HIDReadGamepad(i);
        if (pad != NULL && (pad->a || pad->b || pad->x || pad->y || pad->dx != 0 || pad->dy != 0)) waiting = true;
    }
    return waiting;
}

/**
 * @brief      Read a player's pad, as the console's controls.
 */
static void _Player(CVCONTROLS *c,int player,HIDGAMEPAD *pad,int dpadMode,int dx,int dy) {
    if (pad != NULL) {
        if (pad->dx != 0) dx = pad->dx;
        if (pad->dy != 0) dy = pad->dy;
    }
    bool a = pad != NULL && pad->a,b = pad != NULL && pad->b,x = pad != NULL && pad->x,y = pad != NULL && pad->y;
    if (dpadMode == 2) {                                                            // The d-pad is the PUSH keys.
        if (dx < 0) c->push[0] = true;
        if (dx > 0) c->push[1] = true;
        if (dy < 0) c->push[2] = true;
        if (dy > 0) c->push[3] = true;
        if (a) c->push[0] = true;                                                   // (And the buttons, as they are.)
        if (b) c->push[1] = true;
        return;
    }
    if (dx != 0) c->lever[player] = dx;
    if (a) c->push[player * 2] = true;
    if (b) c->push[player * 2 + 1] = true;
    if (player == 0 && x) c->push[2] = true;
    if (player == 0 && y) c->push[3] = true;
    if (dpadMode == 1 && dy < 0) c->push[0] = c->push[2] = true;
    if (dpadMode == 1 && dy > 0) c->push[1] = c->push[3] = true;
}

/**
 * @brief      Read the keyboard, pads and mouse, and set the machine's controls.
 */
void CONReadControls(void) {
    CVMACHINE *m = CONGetMachine();
    CVCONTROLS c;
    memset(&c,0,sizeof(c));
    memcpy(c.dial,m->controls.dial,4);
    if (_IsWaiting()) { c.slide = slide;_AddHeld(&c);CVMSetControls(m,&c);return; }
    int dpadMode = m->cart.keys[12] & CVC_DPAD_MASK;
    c.start = KBDIsUSBKeyDown(KEY_ENTER);
    c.select = KBDIsUSBKeyDown(KEY_SPACE);
    c.aux = KBDIsUSBKeyDown(KEY_BACKSPACE);
    for (int i = 0;i < 5;i++) if (KBDIsUSBKeyDown(KEY_1 + i)) slide = i + 1;
    c.slide = slide;
    int dx = 0,dy = 0;                                                              // The cursor keys : player 1
    if (KBDIsUSBKeyDown(KEY_LEFT)) dx = -1;
    if (KBDIsUSBKeyDown(KEY_RIGHT)) dx = 1;
    if (KBDIsUSBKeyDown(KEY_UP)) dy = -1;
    if (KBDIsUSBKeyDown(KEY_DOWN)) dy = 1;
    HIDGAMEPAD *pads[2] = { HIDReadGamepad(0),HIDReadGamepad(1) };
    _Player(&c,0,pads[0],dpadMode,dx,dy);
    if (pads[1] != NULL) _Player(&c,1,pads[1],dpadMode,0,0);
    int dials[4],dialCount = 0;                                                     // The dials used, in order
    for (int d = 1;d <= 4;d++) {
        for (int p = 0;p < 4;p++) if (m->cart.padl[p] == d) { dials[dialCount++] = d;break; }
    }
    for (int i = 0;i < dialCount && dpadMode == 0;i++) {                            // Up / down move them.
        int player = (dialCount > 1 && i >= (dialCount + 1) / 2) ? 1 : 0;
        int move = 0;
        if (player == 0) move = (pads[0] != NULL && pads[0]->dy != 0) ? pads[0]->dy : dy;
        else move = (pads[1] != NULL) ? pads[1]->dy : 0;
        int v = c.dial[dials[i] - 1] + move * DIAL_SPEED;
        c.dial[dials[i] - 1] = (v < 0) ? 0 : (v > CVM_DIAL_MAX) ? CVM_DIAL_MAX : v;
    }
    int32_t mx,my,buttons;
    HIDGetMouseStatus(&mx,&my,&buttons);
    if (lastMouseY >= 0 && my != lastMouseY && dialCount > 0) {                     // The mouse : player 1's dials
        int v = my * CVM_DIAL_MAX / DSP_HEIGHT;
        if (v < 0) v = 0;
        if (v > CVM_DIAL_MAX) v = CVM_DIAL_MAX;
        for (int i = 0;i < (dialCount + 1) / 2;i++) c.dial[dials[i] - 1] = v;
    }
    lastMouseY = my;
    if (m->cart.keys[12] & CVC_USES_GUN) {                                          // The gun
        c.gunX = (mx - PICTURE_X) / DOT_PIXELS + CVV_HBLANK_DOTS;
        c.gunY = my / DOT_PIXELS;
        c.trigger = (buttons & 1) != 0;
    }
    if (randomOption != 0) _Random(&c);
    _AddHeld(&c);
    CVMSetControls(m,&c);
}
