// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      upd777_module.h
//      Purpose :   The µPD777 CPU : registers, the instruction table, execution, disassembly
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU knows nothing of the console : what it reads and writes outside itself (the
//      line buffer, the raster, keys, paddles, the gun, MODE and sound) goes through a
//      UPDBUS, which the machine provides. It is plain C, with no platform dependencies, so
//      the PC tools (cvasm, cvdis) use the table and the disassembler too.
//
//      documents/development/hardware.md §3 describes the CPU ; the behaviour follows the Design Note and
//      PD777 (github.com/W88DodPECuThLOl/PD777, MIT), with PD777's game fixes as quirks.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define UPD_ROM_SIZE        (0x800)                                                 // Words of program ROM (0x780 used)
#define UPD_RAM_SIZE        (0x80)                                                  // Bytes of RAM, 7 bits each
#define UPD_STACK_SIZE      (3)                                                     // Return addresses
#define UPD_PAGE_WORDS      (127)                                                   // Reachable words in a page

//
//      Quirks (documents/cartformat.md, QURK) : behaviour that differs from the Design Note.
//
#define UPD_QUIRK_HK_NOSKIP (1 << 0)                                                // H+k=>H never skips
#define UPD_QUIRK_MA1_LSB   (1 << 1)                                                // EQJ/ M=A1, $0=>L ignores bit 0
#define UPD_QUIRK_A2A1_MOVE (1 << 2)                                                // A2-A1=>A1 is A2=>A1, no skip
#define UPD_QUIRK_ADD_SKIP  (1 << 3)                                                // Register adds skip on carry
#define UPD_QUIRK_HA_7BIT   (1 << 4)                                                // H=A1, H-A1 use all of A1
#define UPD_QUIRK_PD777     (UPD_QUIRK_HK_NOSKIP|UPD_QUIRK_MA1_LSB|UPD_QUIRK_A2A1_MOVE|UPD_QUIRK_HA_7BIT)

//
//      What the CPU does to the outside world. Any of these may be NULL.
//
typedef struct _UPDBUS {
    void    (*lineBuffer)(uint8_t h);                                               // H=>NRM : sprite H to the line buffer
    bool    (*is4HBlank)(void);                                                     // J 4H BLK
    bool    (*isVBlank)(void);                                                      // J VBLK
    uint8_t (*keyInput)(uint8_t stb);                                               // KIN, K1 = bit 0, for k=>M when KIE = 1
    uint8_t (*horizontalCounter)(void);                                             // HCL, for k=>M when SME = 1
    bool    (*paddle)(int n,uint8_t *value);                                        // PDn (0-3) input ; *value is written to M
    bool    (*gunLatch)(uint8_t *value);                                            // GPL : the latch ; *value is written to M
    bool    (*gunSwitch)(void);                                                     // GPSW/
    void    (*setMode)(uint8_t mode);                                               // MODE written
    void    (*setSound)(int channel,uint8_t value);                                 // FLS (0) or FRS (1) written
} UPDBUS;

//
//      The CPU.
//
typedef struct _UPD777 {
    uint16_t pc;                                                                    // 11 bits : A11, page (4), LFSR (7)
    bool     skip;                                                                  // The next instruction is skipped.
    uint8_t  a1,a2,a3,a4;                                                           // 7 bits each
    uint8_t  h,l;                                                                   // 5 and 2 bits : M is ram[h << 2 | l]
    uint8_t  x4,l2;                                                                 // H<=>X's shadows of H (7 bits) and L
    uint16_t stack[UPD_STACK_SIZE];                                                 // stack[0] is the top
    uint8_t  stb;                                                                   // 4 bits, key strobes
    bool     disp,gpe,kie,sme;                                                      // Flags set by $d=>D, ...
    uint8_t  mode,fls,frs;                                                          // MODE and the sound registers
    uint8_t  ram[UPD_RAM_SIZE];
    uint32_t quirks;                                                                // UPD_QUIRK_...
    uint64_t cycles;                                                                // Instructions executed (or skipped)
    const uint16_t *rom;                                                            // UPD_ROM_SIZE words
    const UPDBUS *bus;
} UPD777;

//
//      The instruction table : one row an instruction form, in decoding order.
//
enum {
    UPD_NOP, UPD_GPL, UPD_NRM, UPD_HX, UPD_SRE, UPD_STB, UPD_BLK4H, UPD_VBLK, UPD_GPSW, UPD_AMA,
    UPD_MAA, UPD_MAXA, UPD_SRE1, UPD_PDJ, UPD_PDNJ, UPD_TSTMK, UPD_ADDMK, UPD_SUBMK, UPD_TEST,
    UPD_NL, UPD_A2A1, UPD_A1SA2, UPD_FLS, UPD_FRS, UPD_MODE, UPD_RS, UPD_A1A2, UPD_A2SA1, UPD_ALUA,
    UPD_A1M, UPD_A2M, UPD_MXA1, UPD_MXA2, UPD_MA1, UPD_MA2, UPD_ALUM, UPD_A1H, UPD_A2H, UPD_HA1,
    UPD_HA2, UPD_ALUH, UPD_A11, UPD_JPM, UPD_FLAGS, UPD_SUBHK, UPD_ADDHK, UPD_KM, UPD_KLH, UPD_KA1,
    UPD_KA2, UPD_KA3, UPD_KA4, UPD_JP, UPD_JS
};

typedef struct _UPDOPCODE {
    uint16_t mask,value;                                                            // (code & mask) == value
    uint8_t  op;                                                                    // UPD_...
    const char *judge;                                                              // "", "J", "J/", "EQJ", "CAJ", ...
    const char *text;                                                               // asm777 syntax, with %sw operands
} UPDOPCODE;

extern const UPDOPCODE updOpcodes[];
extern const int updOpcodeCount;

void UPDInitialiseTable(void);                                                      // (Done when first needed.)
const UPDOPCODE *UPDDecode(uint16_t code);                                          // NULL : not an instruction (a NOP)

//
//      Running.
//
void UPDReset(UPD777 *cpu,const uint16_t *rom,const UPDBUS *bus,uint32_t quirks);
void UPDStep(UPD777 *cpu);                                                          // One instruction cycle
uint16_t UPDNextAddress(uint16_t address);                                          // The LFSR's next address
int UPDPagePosition(uint16_t address);                                              // 0-126 along the page (-1 : 7Fh)
uint16_t UPDPageAddress(int page,int position);                                     // Inverse of UPDPagePosition

//
//      Disassembly, in asm777 syntax. labelName (or NULL) names a JP/JS target, returning
//      NULL to have it written as a number.
//
typedef const char *(*UPDLABELFUNCTION)(uint16_t target);
int UPDDisassemble(uint16_t address,uint16_t code,char *buffer,int size,UPDLABELFUNCTION labelName);
uint16_t UPDJumpTarget(uint16_t address,uint16_t code);                             // Where JP/JS at address goes ($FFFF : not one)
