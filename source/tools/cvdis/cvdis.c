// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvdis.c
//      Purpose :   Cassette Vision disassembler : a .cvc cartridge to cvasm source
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      cvdis <cart.cvc | program.prg> [-o <out.asm>] [-a]
//
//      Writes the whole cartridge as source : its INFO and NOTE, key wiring, paddles and
//      quirks as directives, each page's code in the order the CPU runs it (the LFSR order,
//      which is not the order of the addresses), and the patterns and bent list. cvasm
//      assembles the result back to the same cartridge.
//
//      A MAME .prg (0xF00 bytes, big endian) can be given instead : just its code.
//      -a adds each instruction's address and code as a comment.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "upd777_module.h"
#include "cvcart.h"

static CVCART cart;
static bool isLabel[UPD_ROM_SIZE];
static FILE *out;

static const char *quirkNames[] = { "HK_NOSKIP","MA1_LSB","A2A1_MOVE","ADD_SKIP","HA_7BIT" };

static const char *_Label(uint16_t target) {
    static char name[8];
    if (target >= UPD_ROM_SIZE || !isLabel[target]) return NULL;
    snprintf(name,sizeof(name),"L%03X",target);
    return name;
}

/**
 * @brief      Write a string as a quoted directive argument (" and \ escaped).
 */
static void _Quoted(const char *directive,const char *text,int length) {
    fprintf(out,"        %-8s\"",directive);
    for (int i = 0;i < length;i++) {
        if (text[i] == '"' || text[i] == '\\') fputc('\\',out);
        fputc(text[i],out);
    }
    fprintf(out,"\"\n");
}

/**
 * @brief      The cartridge's description : INFO, NOTE, keys, paddles, quirks.
 */
static void _Header(const char *source) {
    fprintf(out,"; *******************************************************************************************\n");
    fprintf(out,";\n;       %s\n;\n;       Disassembled from %s by cvdis.\n;\n",cart.title,source);
    fprintf(out,"; *******************************************************************************************\n\n");
    const char *p = cart.info;
    while (*p != '\0') {                                                            // INFO, except the crc
        const char *end = strchr(p,'\n'),*eq = strchr(p,'=');
        int length = (end != NULL) ? end - p : (int)strlen(p);
        if (eq != NULL && eq < p + length && strncmp(p,"crc=",4) != 0) {
            char key[32];
            snprintf(key,sizeof(key),"%.*s",(int)(eq - p),p);
            if (strcmp(key,"title") == 0) {
                _Quoted("TITLE",eq + 1,p + length - eq - 1);
            } else {
                fprintf(out,"        INFO    %s,",key);
                _Quoted("",eq + 1,p + length - eq - 1);
            }
        }
        p += length + (end != NULL);
    }
    p = cart.note;
    while (*p != '\0') {                                                            // NOTE, a line at a time
        const char *end = strchr(p,'\n');
        int length = (end != NULL) ? end - p : (int)strlen(p);
        _Quoted("NOTE",p,length);
        p += length + (end != NULL);
    }
    fprintf(out,"\n");
    for (int i = 0;i < 5;i++) if (cart.keys[i]) fprintf(out,"        KEY_MAP A%d=>S%d\n",8 + i,cart.keys[i]);
    for (int i = 0;i < 7;i++) fprintf(out,"        KEY_MAP B%d=>K%d\n",9 + i,cart.keys[5 + i]);
    fprintf(out,"        DPAD    %d\n",cart.keys[12] & CVC_DPAD_MASK);
    if (cart.keys[12] & CVC_USES_SLIDE) fprintf(out,"        SLIDE\n");
    if (cart.keys[12] & CVC_USES_GUN) fprintf(out,"        GUN\n");
    for (int i = 0;i < 4;i++) if (cart.padl[i]) fprintf(out,"        PADDLE  PD%d=>%d\n",i + 1,cart.padl[i]);
    if (cart.hasXrep) fprintf(out,"        XREPEAT %d,%d,%d,%d\n",cart.xrep[0],cart.xrep[1],cart.xrep[2],cart.xrep[3]);
    for (int b = 0;b < 32;b++) {
        if (cart.quirks & (1u << b)) {
            if (b < 5) fprintf(out,"        QUIRK   %s\n",quirkNames[b]); else fprintf(out,"        QUIRK   %d\n",b);
        }
    }
}

/**
 * @brief      The code, a page at a time, in the order it runs.
 */
static void _Code(bool addresses) {
    memset(isLabel,0,sizeof(isLabel));
    for (int a = 0;a < CVC_PROG_WORDS;a++) {                                        // Every jump's target is a label.
        if (UPDPagePosition(a) < 0) continue;
        uint16_t target = UPDJumpTarget(a,cart.prog[a]);
        if (target < CVC_PROG_WORDS && UPDPagePosition(target) >= 0) isLabel[target] = true;
    }
    for (int page = 0;page < CVC_PROG_WORDS / 128;page++) {
        int last = -1;
        for (int pos = 0;pos < UPD_PAGE_WORDS;pos++) {
            uint16_t a = UPDPageAddress(page,pos);
            if (cart.prog[a] != 0 || isLabel[a]) last = pos;
        }
        if (last < 0) continue;
        fprintf(out,"\n; -------------------------------------------------------------------------------------------\n");
        fprintf(out,";       Page %d\n",page);
        fprintf(out,"; -------------------------------------------------------------------------------------------\n\n");
        fprintf(out,"        ORG     $%03X\n",page * 128);
        for (int pos = 0;pos <= last;pos++) {
            uint16_t a = UPDPageAddress(page,pos);
            char text[80];
            if (isLabel[a]) fprintf(out,"L%03X:\n",a);
            UPDDisassemble(a,cart.prog[a],text,sizeof(text),_Label);
            if (addresses) {
                fprintf(out,"        %-40s; %03X %03X\n",text,a,cart.prog[a]);
            } else {
                fprintf(out,"        %s\n",text);
            }
        }
    }
}

/**
 * @brief      The patterns and the bent list.
 */
static void _Patterns(void) {
    fprintf(out,"\n; -------------------------------------------------------------------------------------------\n");
    fprintf(out,";       Patterns (7x7 00-6F, 8x7 70-7F), rows 1-7\n");
    fprintf(out,"; -------------------------------------------------------------------------------------------\n");
    for (int p = 0;p < 128;p++) {
        const uint8_t *rows = cart.patt + p * 8;
        bool used = false;
        for (int r = 0;r < 8;r++) used |= rows[r] != 0;
        if (!used) continue;
        int width = (p >= 0x70) ? 8 : 7;
        fprintf(out,"\n        PATTERN $%02X\n",p);
        for (int r = (rows[0] != 0) ? 0 : 1;r < 8;r++) {
            char text[12];
            for (int x = 0;x < width;x++) text[x] = (rows[r] >> (width - 1 - x)) & 1 ? 'X' : '.';
            text[width] = '\0';
            if (r == 0) fprintf(out,"        ROW0    \"%s\"\n",text); else fprintf(out,"        ROW     \"%s\"\n",text);
        }
    }
    int count = 0;
    for (int p = 0;p < 128;p++) {                                                   // Twelve to a line
        if (!CVCartIsBent(&cart,p)) continue;
        fprintf(out,(count % 12 == 0) ? "\n        BENT    $%02X" : ",$%02X",p);
        count++;
    }
    fprintf(out,"\n");
}

int main(int argc,char *argv[]) {
    const char *input = NULL,*output = NULL;
    bool addresses = false;
    for (int i = 1;i < argc;i++) {
        if (strcmp(argv[i],"-o") == 0 && i + 1 < argc) output = argv[++i];
        else if (strcmp(argv[i],"-a") == 0) addresses = true;
        else input = argv[i];
    }
    if (input == NULL) {
        fprintf(stderr,"cvdis <cart.cvc | program.prg> [-o out.asm] [-a]\n");
        return 2;
    }
    FILE *f = fopen(input,"rb");
    if (f == NULL) { fprintf(stderr,"cvdis : can't open %s\n",input);return 1; }
    static uint8_t data[65536];
    int size = fread(data,1,sizeof(data),f);
    fclose(f);
    char error[128];
    if (size == CVC_PROG_WORDS * 2 && memcmp(data,"CVCART",6) != 0) {             // A MAME prg : code only
        memset(&cart,0,sizeof(cart));
        for (int i = 0;i < CVC_PROG_WORDS;i++) {
            cart.prog[i] = ((data[i * 2] << 8) | data[i * 2 + 1]) & 0xFFF;
            if ((i & 0x7F) == 0x7F) cart.prog[i] = 0;
        }
        strcpy(cart.title,input);
    } else if (!CVCartRead(data,size,&cart,error,sizeof(error))) {
        fprintf(stderr,"cvdis : %s : %s\n",input,error);
        return 1;
    }
    out = (output != NULL) ? fopen(output,"w") : stdout;
    if (out == NULL) { fprintf(stderr,"cvdis : can't write %s\n",output);return 1; }
    UPDInitialiseTable();
    _Header(input);
    _Code(addresses);
    _Patterns();
    if (out != stdout) fclose(out);
    return 0;
}
