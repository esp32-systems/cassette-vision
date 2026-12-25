// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      upd777_disasm.c
//      Purpose :   µPD777 disassembly, in asm777's syntax
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The text comes from the instruction table (upd777_table.c). A code that is not an
//      instruction is written as a bare number ($xxx), which asm777 and cvasm both assemble
//      back to the same code.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "upd777_module.h"

static int _Hex(char c) {
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 0;
}

/**
 * @brief      Where a JP or JS goes.
 *
 * @param[in]  address  Its address
 * @param[in]  code     Its code
 *
 * @return     The target, or $FFFF if the code is not a JP or JS.
 */
uint16_t UPDJumpTarget(uint16_t address,uint16_t code) {
    if ((code & 0xC00) == 0x800) return (address & 0x400) | (code & 0x3FF);        // JP keeps A11
    if ((code & 0xC00) == 0xC00) return code & 0x3FF;                               // JS clears it
    return 0xFFFF;
}

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address    Its address (for JP's A11)
 * @param[in]  code       The code
 * @param      buffer     Where the text goes
 * @param[in]  size       Its size
 * @param[in]  labelName  Names a jump target (NULL, or returning NULL : a number)
 *
 * @return     The length of the text
 */
int UPDDisassemble(uint16_t address,uint16_t code,char *buffer,int size,UPDLABELFUNCTION labelName) {
    char text[80];
    code &= 0xFFF;
    const UPDOPCODE *row = UPDDecode(code);
    if (row == NULL) {
        snprintf(text,sizeof(text),"$%03X",code);
    } else {
        int n = (row->judge[0] != '\0') ? snprintf(text,sizeof(text),"%-5s",row->judge) : 0;
        for (const char *t = row->text;*t != '\0' && n < (int)sizeof(text) - 12;t++) {
            if (*t != '%') { text[n++] = *t;continue; }
            int shift = _Hex(t[1]),width = _Hex(t[2]);
            t += 2;
            uint16_t value = (code >> shift) & ((1 << width) - 1);
            if (width == 10) {                                                      // A jump : by name, if it has one
                uint16_t target = UPDJumpTarget(address,code);
                const char *name = (labelName != NULL) ? labelName(target) : NULL;
                if (name != NULL) {
                    n += snprintf(text + n,sizeof(text) - n,"%s",name);
                } else {
                    n += snprintf(text + n,sizeof(text) - n,"$%03X",value);
                }
            } else {
                n += snprintf(text + n,sizeof(text) - n,"$%X",value);
            }
        }
        text[n] = '\0';
    }
    snprintf(buffer,size,"%s",text);
    return strlen(buffer);
}
