// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      upd777_table.c
//      Purpose :   The µPD777 instruction table : decoding, and the text of each instruction
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      One table, used by the CPU (to decode), the disassembler and the assembler (cvasm), so
//      they cannot disagree. Made by a script from the Design Note's instruction table, in the
//      order of PD777's decoder ; no code is matched by two rows. The text is asm777's syntax
//      (PD777supplement), so asm777 can assemble what the disassembler writes, and cvasm can
//      assemble asm777's sources.
//
//      In the text, %sw is an operand : a field of the code, starting at bit s, w bits wide
//      (s and w hexadecimal digits ; %0A is a 10 bit address). It is written as $hex.
//
// *******************************************************************************************
// *******************************************************************************************

#include "upd777_module.h"

const UPDOPCODE updOpcodes[] = {
    { 0xFFF,0x000,UPD_NOP   ,"",     "NOP" },
    { 0xFFF,0x004,UPD_GPL   ,"J",    "GPL" },
    { 0xFFF,0x008,UPD_NRM   ,"",     "H=>NRM" },
    { 0xFFF,0x018,UPD_HX    ,"",     "H<=>X" },
    { 0xFFF,0x020,UPD_SRE   ,"",     "SRE" },
    { 0xFFE,0x028,UPD_STB   ,"",     "%01=>STB" },
    { 0xFFF,0x049,UPD_BLK4H ,"J",    "4H BLK" },
    { 0xFFF,0x04A,UPD_VBLK  ,"J",    "VBLK" },
    { 0xFFF,0x04C,UPD_GPSW  ,"J",    "GPSW/" },
    { 0xFFF,0x054,UPD_AMA   ,"",     "A=>MA" },
    { 0xFFF,0x058,UPD_MAA   ,"",     "MA=>A" },
    { 0xFFF,0x05C,UPD_MAXA  ,"",     "MA<=>A" },
    { 0xFFF,0x060,UPD_SRE1  ,"",     "SRE+1" },
    { 0xFFF,0x030,UPD_PDJ   ,"J",    "PD1" },
    { 0xFFF,0x034,UPD_PDJ   ,"J",    "PD2" },
    { 0xFFF,0x038,UPD_PDJ   ,"J",    "PD3" },
    { 0xFFF,0x03C,UPD_PDJ   ,"J",    "PD4" },
    { 0xFFF,0x070,UPD_PDNJ  ,"J/",   "PD1" },
    { 0xFFF,0x074,UPD_PDNJ  ,"J/",   "PD2" },
    { 0xFFF,0x078,UPD_PDNJ  ,"J/",   "PD3" },
    { 0xFFF,0x07C,UPD_PDNJ  ,"J/",   "PD4" },
    { 0xF80,0x080,UPD_TSTMK ,"BOJ",  "M-%07" },
    { 0xF80,0x100,UPD_ADDMK ,"CAJ",  "M+%05=>M, %52=>L" },
    { 0xF80,0x180,UPD_SUBMK ,"BOJ",  "M-%05=>M, %52=>L" },
    { 0xFFC,0x200,UPD_TEST  ,"EQJ",  "A1&A1, %02=>L" },
    { 0xFFC,0x208,UPD_TEST  ,"EQJ",  "A1=A1, %02=>L" },
    { 0xFFC,0x20C,UPD_TEST  ,"BOJ",  "A1-A1, %02=>L" },
    { 0xFFC,0x210,UPD_TEST  ,"EQJ",  "A1&A2, %02=>L" },
    { 0xFFC,0x218,UPD_TEST  ,"EQJ",  "A1=A2, %02=>L" },
    { 0xFFC,0x21C,UPD_TEST  ,"BOJ",  "A1-A2, %02=>L" },
    { 0xFFC,0x220,UPD_TEST  ,"EQJ/", "A1&A1, %02=>L" },
    { 0xFFC,0x228,UPD_TEST  ,"EQJ/", "A1=A1, %02=>L" },
    { 0xFFC,0x22C,UPD_TEST  ,"BOJ/", "A1-A1, %02=>L" },
    { 0xFFC,0x230,UPD_TEST  ,"EQJ/", "A1&A2, %02=>L" },
    { 0xFFC,0x238,UPD_TEST  ,"EQJ/", "A1=A2, %02=>L" },
    { 0xFFC,0x23C,UPD_TEST  ,"BOJ/", "A1-A2, %02=>L" },
    { 0xFFC,0x240,UPD_TEST  ,"EQJ",  "A2&A1, %02=>L" },
    { 0xFFC,0x248,UPD_TEST  ,"EQJ",  "A2=A1, %02=>L" },
    { 0xFFC,0x24C,UPD_TEST  ,"BOJ",  "A2-A1, %02=>L" },
    { 0xFFC,0x250,UPD_TEST  ,"EQJ",  "A2&A2, %02=>L" },
    { 0xFFC,0x258,UPD_TEST  ,"EQJ",  "A2=A2, %02=>L" },
    { 0xFFC,0x25C,UPD_TEST  ,"BOJ",  "A2-A2, %02=>L" },
    { 0xFFC,0x260,UPD_TEST  ,"EQJ/", "A2&A1, %02=>L" },
    { 0xFFC,0x268,UPD_TEST  ,"EQJ/", "A2=A1, %02=>L" },
    { 0xFFC,0x26C,UPD_TEST  ,"BOJ/", "A2-A1, %02=>L" },
    { 0xFFC,0x270,UPD_TEST  ,"EQJ/", "A2&A2, %02=>L" },
    { 0xFFC,0x278,UPD_TEST  ,"EQJ/", "A2=A2, %02=>L" },
    { 0xFFC,0x27C,UPD_TEST  ,"BOJ/", "A2-A2, %02=>L" },
    { 0xFFC,0x280,UPD_TEST  ,"EQJ",  "M&A1, %02=>L" },
    { 0xFFC,0x288,UPD_TEST  ,"EQJ",  "M=A1, %02=>L" },
    { 0xFFC,0x28C,UPD_TEST  ,"BOJ",  "M-A1, %02=>L" },
    { 0xFFC,0x290,UPD_TEST  ,"EQJ",  "M&A2, %02=>L" },
    { 0xFFC,0x298,UPD_TEST  ,"EQJ",  "M=A2, %02=>L" },
    { 0xFFC,0x29C,UPD_TEST  ,"BOJ",  "M-A2, %02=>L" },
    { 0xFFC,0x2A0,UPD_TEST  ,"EQJ/", "M&A1, %02=>L" },
    { 0xFFC,0x2A8,UPD_TEST  ,"EQJ/", "M=A1, %02=>L" },
    { 0xFFC,0x2AC,UPD_TEST  ,"BOJ/", "M-A1, %02=>L" },
    { 0xFFC,0x2B0,UPD_TEST  ,"EQJ/", "M&A2, %02=>L" },
    { 0xFFC,0x2B8,UPD_TEST  ,"EQJ/", "M=A2, %02=>L" },
    { 0xFFC,0x2BC,UPD_TEST  ,"BOJ/", "M-A2, %02=>L" },
    { 0xFFC,0x2C0,UPD_TEST  ,"EQJ",  "H&A1, %02=>L" },
    { 0xFFC,0x2C8,UPD_TEST  ,"EQJ",  "H=A1, %02=>L" },
    { 0xFFC,0x2CC,UPD_TEST  ,"BOJ",  "H-A1, %02=>L" },
    { 0xFFC,0x2D0,UPD_TEST  ,"EQJ",  "H&A2, %02=>L" },
    { 0xFFC,0x2D8,UPD_TEST  ,"EQJ",  "H=A2, %02=>L" },
    { 0xFFC,0x2DC,UPD_TEST  ,"BOJ",  "H-A2, %02=>L" },
    { 0xFFC,0x2E0,UPD_TEST  ,"EQJ/", "H&A1, %02=>L" },
    { 0xFFC,0x2E8,UPD_TEST  ,"EQJ/", "H=A1, %02=>L" },
    { 0xFFC,0x2EC,UPD_TEST  ,"BOJ/", "H-A1, %02=>L" },
    { 0xFFC,0x2F0,UPD_TEST  ,"EQJ/", "H&A2, %02=>L" },
    { 0xFFC,0x2F8,UPD_TEST  ,"EQJ/", "H=A2, %02=>L" },
    { 0xFFC,0x2FC,UPD_TEST  ,"BOJ/", "H-A2, %02=>L" },
    { 0xFFC,0x300,UPD_NL    ,"",     "%02=>L" },
    { 0xFFC,0x310,UPD_A2A1  ,"",     "A2=>A1, %02=>L" },
    { 0xFFC,0x31C,UPD_A1SA2 ,"BOJ",  "A1-A2=>A2, %02=>L" },
    { 0xFFF,0x308,UPD_FLS   ,"",     "A1=>FLS, $0=>L" },
    { 0xFFF,0x309,UPD_FRS   ,"",     "A1=>FRS, $1=>L" },
    { 0xFFF,0x30A,UPD_MODE  ,"",     "A1=>MODE, $2=>L" },
    { 0xFFF,0x30B,UPD_MODE  ,"",     "A1=>MODE, $3=>L" },
    { 0xFFC,0x318,UPD_RS    ,"",     "A1=>RS, %02=>L" },
    { 0xFFC,0x340,UPD_A1A2  ,"",     "A1=>A2, %02=>L" },
    { 0xFFF,0x348,UPD_FLS   ,"",     "A2=>FLS, $0=>L" },
    { 0xFFF,0x349,UPD_FRS   ,"",     "A2=>FRS, $1=>L" },
    { 0xFFF,0x34A,UPD_MODE  ,"",     "A2=>MODE, $2=>L" },
    { 0xFFF,0x34B,UPD_MODE  ,"",     "A2=>MODE, $3=>L" },
    { 0xFFC,0x34C,UPD_A2SA1 ,"BOJ",  "A2-A1=>A1, %02=>L" },
    { 0xFFC,0x358,UPD_RS    ,"",     "A2=>RS, %02=>L" },
    { 0xFFF,0x388,UPD_FLS   ,"",     "M=>FLS, $0=>L" },
    { 0xFFF,0x389,UPD_FRS   ,"",     "M=>FRS, $1=>L" },
    { 0xFFF,0x38A,UPD_MODE  ,"",     "M=>MODE, $2=>L" },
    { 0xFFF,0x38B,UPD_MODE  ,"",     "M=>MODE, $3=>L" },
    { 0xFFC,0x398,UPD_RS    ,"",     "M=>RS, %02=>L" },
    { 0xFFC,0x320,UPD_ALUA  ,"",     "A1&A1=>A1, %02=>L" },
    { 0xFFC,0x324,UPD_ALUA  ,"CAJ",  "A1+A1=>A1, %02=>L" },
    { 0xFFC,0x328,UPD_ALUA  ,"",     "A1|A1=>A1, %02=>L" },
    { 0xFFC,0x32C,UPD_ALUA  ,"BOJ",  "A1-A1=>A1, %02=>L" },
    { 0xFFC,0x330,UPD_ALUA  ,"",     "A1&A2=>A1, %02=>L" },
    { 0xFFC,0x334,UPD_ALUA  ,"CAJ",  "A1+A2=>A1, %02=>L" },
    { 0xFFC,0x338,UPD_ALUA  ,"",     "A1|A2=>A1, %02=>L" },
    { 0xFFC,0x33C,UPD_ALUA  ,"BOJ",  "A1-A2=>A1, %02=>L" },
    { 0xFFC,0x360,UPD_ALUA  ,"",     "A2&A1=>A2, %02=>L" },
    { 0xFFC,0x364,UPD_ALUA  ,"CAJ",  "A2+A1=>A2, %02=>L" },
    { 0xFFC,0x368,UPD_ALUA  ,"",     "A2|A1=>A2, %02=>L" },
    { 0xFFC,0x36C,UPD_ALUA  ,"BOJ",  "A2-A1=>A2, %02=>L" },
    { 0xFFC,0x370,UPD_ALUA  ,"",     "A2&A2=>A2, %02=>L" },
    { 0xFFC,0x374,UPD_ALUA  ,"CAJ",  "A2+A2=>A2, %02=>L" },
    { 0xFFC,0x378,UPD_ALUA  ,"",     "A2|A2=>A2, %02=>L" },
    { 0xFFC,0x37C,UPD_ALUA  ,"BOJ",  "A2-A2=>A2, %02=>L" },
    { 0xFFC,0x380,UPD_A1M   ,"",     "A1=>M, %02=>L" },
    { 0xFFC,0x390,UPD_A2M   ,"",     "A2=>M, %02=>L" },
    { 0xFFC,0x384,UPD_MXA1  ,"",     "M<=>A1, %02=>L" },
    { 0xFFC,0x394,UPD_MXA2  ,"",     "M<=>A2, %02=>L" },
    { 0xFFC,0x38C,UPD_MA1   ,"",     "M=>A1, %02=>L" },
    { 0xFFC,0x39C,UPD_MA2   ,"",     "M=>A2, %02=>L" },
    { 0xFFC,0x3B0,UPD_ALUM  ,"",     "M&A2=>M, %02=>L" },
    { 0xFFC,0x3B4,UPD_ALUM  ,"CAJ",  "M+A2=>M, %02=>L" },
    { 0xFFC,0x3B8,UPD_ALUM  ,"",     "M|A2=>M, %02=>L" },
    { 0xFFC,0x3BC,UPD_ALUM  ,"BOJ",  "M-A2=>M, %02=>L" },
    { 0xFFC,0x3A0,UPD_ALUM  ,"",     "M&A1=>M, %02=>L" },
    { 0xFFC,0x3A4,UPD_ALUM  ,"CAJ",  "M+A1=>M, %02=>L" },
    { 0xFFC,0x3A8,UPD_ALUM  ,"",     "M|A1=>M, %02=>L" },
    { 0xFFC,0x3AC,UPD_ALUM  ,"BOJ",  "M-A1=>M, %02=>L" },
    { 0xFFC,0x3C0,UPD_A1H   ,"",     "A1=>H, %02=>L" },
    { 0xFFC,0x3D0,UPD_A2H   ,"",     "A2=>H, %02=>L" },
    { 0xFFC,0x3CC,UPD_HA1   ,"",     "H=>A1, %02=>L" },
    { 0xFFC,0x3DC,UPD_HA2   ,"",     "H=>A2, %02=>L" },
    { 0xFFC,0x3E0,UPD_ALUH  ,"",     "H&A1=>H, %02=>L" },
    { 0xFFC,0x3E4,UPD_ALUH  ,"CAJ",  "H+A1=>H, %02=>L" },
    { 0xFFC,0x3E8,UPD_ALUH  ,"",     "H|A1=>H, %02=>L" },
    { 0xFFC,0x3EC,UPD_ALUH  ,"BOJ",  "H-A1=>H, %02=>L" },
    { 0xFFC,0x3F0,UPD_ALUH  ,"",     "H&A2=>H, %02=>L" },
    { 0xFFC,0x3F4,UPD_ALUH  ,"CAJ",  "H+A2=>H, %02=>L" },
    { 0xFFC,0x3F8,UPD_ALUH  ,"",     "H|A2=>H, %02=>L" },
    { 0xFFC,0x3FC,UPD_ALUH  ,"BOJ",  "H-A2=>H, %02=>L" },
    { 0xFFE,0x400,UPD_A11   ,"",     "%01=>A11" },
    { 0xFFE,0x402,UPD_JPM   ,"",     "JPM, $0=>L, %01=>A11" },
    { 0xFC2,0x440,UPD_FLAGS ,"",     "%51=>D, %41=>G, %31=>K, %21=>S, %01=>A11" },
    { 0xFE0,0x480,UPD_SUBHK ,"BOJ",  "H-%05=>H" },
    { 0xFE0,0x4C0,UPD_ADDHK ,"CAJ",  "H+%05=>H" },
    { 0xF80,0x500,UPD_KM    ,"",     "%07=>M" },
    { 0xF80,0x580,UPD_KLH   ,"",     "%07=>L,H" },
    { 0xF80,0x600,UPD_KA1   ,"",     "%07=>A1" },
    { 0xF80,0x680,UPD_KA2   ,"",     "%07=>A2" },
    { 0xF80,0x700,UPD_KA3   ,"",     "%07=>A3" },
    { 0xF80,0x780,UPD_KA4   ,"",     "%07=>A4" },
    { 0xC00,0x800,UPD_JP    ,"",     "JP %0A" },
    { 0xC00,0xC00,UPD_JS    ,"",     "JS %0A" },
};

const int updOpcodeCount = sizeof(updOpcodes) / sizeof(updOpcodes[0]);

static uint8_t decodeTable[4096];                                                   // Code -> row + 1 (0 : not an instruction)
static bool decodeReady = false;

/**
 * @brief      Build the decoding table (once).
 */
void UPDInitialiseTable(void) {
    if (decodeReady) return;
    for (int code = 0;code < 4096;code++) {
        decodeTable[code] = 0;
        for (int i = 0;i < updOpcodeCount;i++) {
            if ((code & updOpcodes[i].mask) == updOpcodes[i].value) { decodeTable[code] = i + 1;break; }
        }
    }
    decodeReady = true;
}

/**
 * @brief      Decode an instruction.
 *
 * @param[in]  code  The 12 bit code
 *
 * @return     Its row in the table, or NULL if it is not an instruction (the CPU treats it as
 *             a NOP).
 */
const UPDOPCODE *UPDDecode(uint16_t code) {
    if (!decodeReady) UPDInitialiseTable();
    int n = decodeTable[code & 0xFFF];
    return (n == 0) ? NULL : &updOpcodes[n - 1];
}
