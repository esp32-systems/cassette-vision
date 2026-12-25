// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      controls.c
//      Purpose :   The keyboard, gamepads and mouse, as the console's controls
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
#include "cassvision_app.h"
#include "usb_keycodes.h"

#define DIAL_SPEED  (2)                                                             // A field, held

static uint8_t slide = 3;
static bool wasDown[256];
static int32_t lastMouseY = -1;

/**
 * @brief      Has a key gone down since this was last asked about it ?
 */
bool CTLKeyPressed(uint8_t usbKey) {
    bool down = KBDIsUSBKeyDown(usbKey);
    bool pressed = down && !wasDown[usbKey];
    wasDown[usbKey] = down;
    return pressed;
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
void CTLReadControls(CVMACHINE *m) {
    CVCONTROLS c;
    memset(&c,0,sizeof(c));
    memcpy(c.dial,m->controls.dial,4);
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
        c.gunX = (mx - SCREEN_X) / DOT_PIXELS + FIRST_DOT;
        c.gunY = my / ROW_PIXELS;
        c.trigger = (buttons & 1) != 0;
    }
    CTLApplyControls(&c);                                                           // (And any held from the PC.)
    CVMSetControls(m,&c);
}
