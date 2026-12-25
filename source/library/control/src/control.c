// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the Cassette Vision from the PC, over the serial link
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From the c65 emulator's. A program on the PC (source/scripts/control.py) sends
//      commands over the serial link : on the board the USB-C port the log uses, in the
//      runtime a TCP port (-control). They are done by CTLUpdate(), between fields.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK CVCONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <loaded> <frames> <cycles>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      LOAD <file>                 Run a cartridge (.cvc) on the storage
//      CART                        OK <file> : the cartridge running ("" : none)
//      HOLD <mask>                 Hold controls down, as well as the PC's own (a bit each :
//                                  0 START 1 SELECT 2 AUX 3 L1 left 4 L1 right 5 L2 left
//                                  6 L2 right 7-10 PUSH 1-4 11 gun trigger) ; HOLD 0 lets go
//      SLIDE <n>                   The COURSE switch, 1-5 (0 : the PC's)
//      DIAL <n> <value>            Dial 1-4, 0-7D
//      AIM <x> <y>                 The gun's aim, in dots and rows
//      REGS                        OK <a1> <a2> <a3> <a4> <h> <l> <x4> <l'> <pc> <stb> <mode>
//                                     <skip> <stack0> <stack1> <stack2> <vc> <hc>
//      SETREG <reg> <value>        A1 A2 A3 A4 H L X4 L2 PC STB MODE
//      PEEK <address> <n>          OK <data> : RAM, $00-$7F
//      POKE <address> <data>
//      ROM <address> <n>           OK <words> : program words, 3 digits each, by address
//      RESET                       Reset the machine
//      PAUSE, RESUME               Stop and start it
//      SHOT <file>                 The display, as a PPM file (1280 x 720) on the storage
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <ctype.h>
#include "control_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (MAX_DATA * 2 + 512)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false,paused = false;
static CVMACHINE *machine;
static CTLLOADFUNCTION loader;
static char cartName[FS_MAXFILENAMESIZE + 1];
static uint32_t holdMask = 0;
static int slideOverride = 0,aimX = -1,aimY = -1;
static int dialOverride[4] = { -1,-1,-1,-1 };
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static int _Digit(char c) {
    c = toupper(c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

//
//      An argument as a number.
//
static bool _Number(int n,uint32_t *value) {
    if (n >= argumentCount || *arguments[n] == '\0') return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return true;
}

//
//      An argument as bytes (two digits each), into a buffer : returns the count, -1 if bad.
//
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    char *p = arguments[n];
    int count = 0;
    while (p[0] != '\0') {
        int h = _Digit(p[0]),l = (p[1] != '\0') ? _Digit(p[1]) : -1;
        if (h < 0 || l < 0 || count >= size) return -1;
        buffer[count++] = (h << 4) | l;
        p += 2;
    }
    return count;
}

//
//      An argument as a name (bytes, ended with a zero).
//
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,FS_MAXFILENAMESIZE);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static void _Reply(const char *text) {
    strcpy(reply,text);
}

static void _AddHex(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    char *p = reply + strlen(reply);
    for (int i = 0;i < count && p - reply < LINE_SIZE - 4;i++) {
        *p++ = hex[bytes[i] >> 4];*p++ = hex[bytes[i] & 15];
    }
    *p = '\0';
}

static void _AddText(const char *format,uint32_t value) {
    int n = strlen(reply);
    snprintf(reply + n,LINE_SIZE - n,format,(unsigned)value);
}

static void _Error(const char *message,int32_t code) {
    snprintf(reply,LINE_SIZE,"ERR %s (%d)",message,(int)code);
}

// *******************************************************************************************
//
//                                      File commands
//
// *******************************************************************************************

static void _Dir(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t h = FSOpenDirectory(name[0] == '\0' ? "/" : name);
    if (h < 0) { _Error("directory",h);return; }
    _Reply("OK ");
    FSOBJECTINFO info;
    bool first = true;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0) continue;                                                       // (Too long a name.)
        if (strlen(reply) + strlen(info.name) * 2 + 16 >= LINE_SIZE) break;
        if (!first) strcat(reply,",");
        first = false;
        _AddText(info.isDirectory ? "D:%X:" : "F:%X:",info.size);
        _AddHex((uint8_t *)info.name,strlen(info.name));
    }
    FSCloseDirectory(h);
}

static void _Read(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t got = FSSeek(h,offset);
    if (got >= 0) got = FSRead(h,data,count);
    FSClose(h);
    if (got < 0 && got != FSERR_EOF) { _Error("read",got);return; }
    _Reply("OK ");
    _AddHex(data,got < 0 ? 0 : got);
}

static void _Write(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset) || count < 0) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    if (done >= 0) done = FSWrite(h,data,count);
    int32_t closed = FSClose(h);
    if (done != count) { _Error("write",done);return; }
    if (closed < 0) { _Error("close",closed);return; }
    _Reply("OK");
}

static void _NameCommand(int32_t (*action)(char *),const char *what) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t e = action(name);
    if (e < 0) _Error(what,e); else _Reply("OK");
}

static int32_t _DeleteAny(char *name) {                                             // A file, or an empty directory
    int32_t h = FSOpenDirectory(name);
    if (h >= 0) {                                                                   // It is a directory.
        FSCloseDirectory(h);
        return FSDeleteDirectory(name);
    }
    return FSDelete(name);
}

static void _Rename(void) {
    char from[FS_MAXFILENAMESIZE+1],to[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,from) || !_Name(2,to)) { _Error("names",0);return; }
    int32_t e = FSRename(from,to);
    if (e < 0) _Error("rename",e); else _Reply("OK");
}

// *******************************************************************************************
//
//                                  Cassette Vision commands
//
// *******************************************************************************************

//
//      The display, as a PPM file : P6, then the pixels red, green, blue (the frame buffer is
//      blue, green, red).
//
static void _Shot(void) {
    char name[FS_MAXFILENAMESIZE+1];
    static uint8_t row[DSP_STRIDE];
    if (!_Name(1,name)) { _Error("arguments",0);return; }
    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) { _Error("no display",0);return; }
    int32_t e = FSCreate(name);
    int32_t h = (e < 0) ? e : FSOpen(name);
    if (h < 0) { _Error("create",h);return; }
    char header[32];
    snprintf(header,sizeof(header),"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    e = FSWrite(h,header,strlen(header));
    for (int y = 0;y < DSP_HEIGHT && e >= 0;y++) {
        const uint8_t *p = fb + y * DSP_STRIDE;
        for (int x = 0;x < DSP_WIDTH * 3;x += 3) { row[x] = p[x+2];row[x+1] = p[x+1];row[x+2] = p[x]; }
        e = FSWrite(h,row,DSP_STRIDE);
    }
    FSClose(h);
    if (e < 0) _Error("write",e); else _Reply("OK");
}

static void _Load(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    if (loader == NULL || !loader(name)) { _Error("not a cartridge",0);return; }
    snprintf(cartName,sizeof(cartName),"%s",name);
    _Reply("OK");
}

static void _Cart(void) {
    _Reply("OK ");
    _AddHex((const uint8_t *)cartName,strlen(cartName));
}

static void _Registers(void) {
    UPD777 *c = &machine->cpu;
    _Reply("OK");
    uint32_t values[] = { c->a1,c->a2,c->a3,c->a4,c->h,c->l,c->x4,c->l2,c->pc,c->stb,c->mode,c->skip,
                          c->stack[0],c->stack[1],c->stack[2],machine->video.vc,machine->video.hc };
    for (int i = 0;i < (int)(sizeof(values) / sizeof(values[0]));i++) _AddText(" %X",values[i]);
}

static void _SetRegister(void) {
    uint32_t value;
    UPD777 *c = &machine->cpu;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    if (strcmp(r,"A1") == 0) c->a1 = value & 0x7F;
    else if (strcmp(r,"A2") == 0) c->a2 = value & 0x7F;
    else if (strcmp(r,"A3") == 0) c->a3 = value & 0x7F;
    else if (strcmp(r,"A4") == 0) c->a4 = value & 0x7F;
    else if (strcmp(r,"H") == 0) c->h = value & 0x1F;
    else if (strcmp(r,"L") == 0) c->l = value & 3;
    else if (strcmp(r,"X4") == 0) c->x4 = value & 0x7F;
    else if (strcmp(r,"L2") == 0) c->l2 = value & 3;
    else if (strcmp(r,"PC") == 0) c->pc = value & 0x7FF;
    else if (strcmp(r,"STB") == 0) c->stb = value & 0xF;
    else if (strcmp(r,"MODE") == 0) { c->mode = value & 0x7F;CVVSetMode(&machine->video,c->mode);CVSSetMode(&machine->sound,c->mode); }
    else { _Error("register",0);return; }
    _Reply("OK");
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > UPD_RAM_SIZE) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = machine->cpu.ram[(address + i) & 0x7F];
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,UPD_RAM_SIZE);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) machine->cpu.ram[(address + i) & 0x7F] = data[i] & 0x7F;
    _Reply("OK");
}

static void _Rom(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA / 2) { _Error("arguments",0);return; }
    _Reply("OK ");
    for (uint32_t i = 0;i < count;i++) _AddText("%03X",machine->rom[(address + i) & (UPD_ROM_SIZE - 1)]);
}

static void _Controls(void) {
    uint32_t a,b;
    char *word = arguments[0];
    if (strcmp(word,"HOLD") == 0 && _Number(1,&a)) { holdMask = a;_Reply("OK");return; }
    if (strcmp(word,"SLIDE") == 0 && _Number(1,&a) && a <= 5) { slideOverride = a;_Reply("OK");return; }
    if (strcmp(word,"DIAL") == 0 && _Number(1,&a) && _Number(2,&b) && a >= 1 && a <= 4) {
        dialOverride[a - 1] = (b > CVM_DIAL_MAX) ? CVM_DIAL_MAX : b;_Reply("OK");return;
    }
    if (strcmp(word,"AIM") == 0 && _Number(1,&a) && _Number(2,&b)) { aimX = a;aimY = b;_Reply("OK");return; }
    _Error("arguments",0);
}

/**
 * @brief      Add the controls held from the PC to the machine's.
 *
 * @param      c     The controls read from the keyboard, pads and mouse
 */
void CTLApplyControls(CVCONTROLS *c) {
    if (holdMask & (1 << 0)) c->start = true;
    if (holdMask & (1 << 1)) c->select = true;
    if (holdMask & (1 << 2)) c->aux = true;
    if (holdMask & (1 << 3)) c->lever[0] = -1;
    if (holdMask & (1 << 4)) c->lever[0] = 1;
    if (holdMask & (1 << 5)) c->lever[1] = -1;
    if (holdMask & (1 << 6)) c->lever[1] = 1;
    for (int i = 0;i < 4;i++) if (holdMask & (1 << (7 + i))) c->push[i] = true;
    if (holdMask & (1 << 11)) c->trigger = true;
    if (slideOverride != 0) c->slide = slideOverride;
    for (int i = 0;i < 4;i++) if (dialOverride[i] >= 0) c->dial[i] = dialOverride[i];
    if (aimX >= 0) { c->gunX = aimX;c->gunY = aimY; }
}

void CTLSetLoader(CTLLOADFUNCTION load) {
    loader = load;
}

void CTLSetCartName(const char *name) {
    snprintf(cartName,sizeof(cartName),"%s",name != NULL ? name : "");
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK CVCONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) {
        _Reply("OK");_AddText(" %d",paused);_AddText(" %d",machine->loaded);
        _AddText(" %X",machine->video.frameCount);_AddText(" %X",(uint32_t)machine->cpu.cycles);
    }
    else if (strcmp(word,"DIR") == 0) _Dir();
    else if (strcmp(word,"READ") == 0) _Read();
    else if (strcmp(word,"WRITE") == 0) _Write();
    else if (strcmp(word,"CREATE") == 0) _NameCommand(FSCreate,"create");
    else if (strcmp(word,"DELETE") == 0) _NameCommand(_DeleteAny,"delete");
    else if (strcmp(word,"MKDIR") == 0) _NameCommand(FSCreateDirectory,"mkdir");
    else if (strcmp(word,"RENAME") == 0) _Rename();
    else if (strcmp(word,"LOAD") == 0) _Load();
    else if (strcmp(word,"CART") == 0) _Cart();
    else if (strcmp(word,"HOLD") == 0 || strcmp(word,"SLIDE") == 0 || strcmp(word,"DIAL") == 0 || strcmp(word,"AIM") == 0) _Controls();
    else if (strcmp(word,"SHOT") == 0) _Shot();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"ROM") == 0) _Rom();
    else if (strcmp(word,"RESET") == 0) { CVMReset(machine);_Reply("OK"); }
    else if (strcmp(word,"PAUSE") == 0) { paused = true;_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { paused = false;_Reply("OK"); }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(CVMACHINE *m) {
    machine = m;
    uint32_t start = COMClock();
    int c;
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                lastCommand = COMClock();
                _Execute();
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}

/**
 * @return     true if the machine is paused (PAUSE).
 */
bool CTLIsPaused(void) {
    return paused;
}
