// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   Choosing a cartridge
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The .cvc files in the storage's top directory and in its carts directory, by their
//      titles. Up and down choose, Return (or A) runs, and the cartridge's NOTE (how to
//      play) is shown under the list.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "cassvision_app.h"
#include "usb_keycodes.h"

#define MAX_CARTS   (32)
#define LINE_HEIGHT (36)

typedef struct { char file[FS_MAXFILENAMESIZE + 8];char title[64];char note[CVC_TEXT_SIZE]; } ENTRY;

static ENTRY *entries = NULL;
static int count = 0;

/**
 * @brief      Read a file from the storage.
 *
 * @return     Its size, or -1.
 */
static int _ReadFile(const char *name,uint8_t *data,int size) {
    int32_t h = FSOpen((char *)name);
    if (h < 0) return -1;
    int n = FSRead(h,data,size);
    FSClose(h);
    return n;
}

static void _Scan(const char *directory) {
    int32_t d = FSOpenDirectory((char *)directory);
    if (d < 0) return;
    FSOBJECTINFO info;
    static uint8_t data[16384];
    static CVCART cart;
    while (count < MAX_CARTS && FSReadDirectory(d,&info) == 0) {
        int n = strlen(info.name);
        if (info.isDirectory || n < 5 || strcasecmp(info.name + n - 4,".cvc") != 0) continue;
        ENTRY *e = &entries[count];
        if (directory[0] != '\0') snprintf(e->file,sizeof(e->file),"%s/%s",directory,info.name);
        else snprintf(e->file,sizeof(e->file),"%s",info.name);
        char error[64];
        int size = _ReadFile(e->file,data,sizeof(data));
        if (size <= 0 || !CVCartRead(data,size,&cart,error,sizeof(error))) continue;
        snprintf(e->title,sizeof(e->title),"%s",cart.title);
        snprintf(e->note,sizeof(e->note),"%s",cart.note);
        count++;
    }
    FSCloseDirectory(d);
}

static void _Draw(int selected) {
    DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0x000020);
    SCRText(40,24,"CASSETTE VISION",5,0xFFA11F);
    if (count == 0) {
        SCRText(40,120,"No cartridges (.cvc) on the storage",3,0xFFFFFF);
        SCRText(40,160,"(its top directory, or carts)",3,0xFFFFFF);
    }
    for (int i = 0;i < count;i++) {
        uint32_t colour = (i == selected) ? 0xFFFF00 : 0x84C3CC;
        SCRText(60,100 + i * LINE_HEIGHT,(i == selected) ? ">" : " ",4,colour);
        SCRText(100,100 + i * LINE_HEIGHT,entries[i].title,4,colour);
    }
    if (count > 0) {                                                                // The note, a line at a time
        int y = 120 + count * LINE_HEIGHT;
        const char *p = entries[selected].note;
        while (*p != '\0' && y < DSP_HEIGHT - 30) {
            char line[100];
            int n = 0;
            while (p[n] != '\0' && p[n] != '\n' && n < 95) n++;
            int cut = n;
            if (p[n] != '\0' && p[n] != '\n') {                                     // Too long : break at a space.
                while (cut > 0 && p[cut] != ' ') cut--;
                if (cut == 0) cut = n;
            }
            memcpy(line,p,cut);line[cut] = '\0';
            SCRText(60,y,line,2,0xD0D0D0);
            y += 20;
            p += cut;
            while (*p == ' ' || *p == '\n') p++;
        }
    }
    SCRFlush();
}

/**
 * @brief      Choose a cartridge.
 *
 * @param      fileName  Its file, on the storage ("" : the PC has loaded one)
 * @param[in]  size      The size of fileName
 *
 * @return     false if the application was closed.
 */
bool MENSelect(char *fileName,int size) {
    controlLoaded = false;
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_CARTS);
    if (entries == NULL) return false;
    count = 0;
    if (STGIsAvailable()) { _Scan("");_Scan("carts"); }
    static int selected = 0;
    if (selected >= count) selected = 0;
    _Draw(selected);
    int lastDy = 0;
    bool lastA = true;
    while (COMAppRunning()) {
        HIDGAMEPAD *pad = HIDReadGamepad(0);
        int dy = (pad != NULL) ? pad->dy : 0;
        if (KBDIsUSBKeyDown(KEY_UP)) dy = -1;
        if (KBDIsUSBKeyDown(KEY_DOWN)) dy = 1;
        bool a = (pad != NULL && pad->a) || KBDIsUSBKeyDown(KEY_ENTER);
        if (dy != 0 && dy != lastDy && count > 0) {
            selected = (selected + dy + count) % count;
            _Draw(selected);
        }
        if (a && !lastA && count > 0) {
            snprintf(fileName,size,"%s",entries[selected].file);
            while (KBDIsUSBKeyDown(KEY_ENTER) && COMAppRunning()) COMUpdate();      // (Not START as well.)
            return true;
        }
        if (CTLKeyPressed(KEY_F5)) { count = 0;if (STGIsAvailable()) { _Scan("");_Scan("carts"); } _Draw(selected); }
        lastDy = dy;lastA = a;
        CTLUpdate(&machine);                                                        // LOAD from the PC : run it.
        if (controlLoaded) { fileName[0] = '\0';return true; }
        COMUpdate();
    }
    return false;
}
