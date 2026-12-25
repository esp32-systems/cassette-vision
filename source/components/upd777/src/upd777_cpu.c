// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      upd777_cpu.c
//      Purpose :   µPD777 execution : one instruction a cycle
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      documents/development/hardware.md §3. Every instruction takes one cycle, and so does a skipped
//      one. The program counter's low 7 bits are an LFSR that never leaves its page. RAM and
//      the accumulators are 7 bits, H is 5. "Skip on borrow" is a < b ; "skip on carry" is a
//      sum past 7Fh (1Fh for H).
//
//      The stack is the Design Note's (DN p.74-77) : three entries, shifted. A fourth call
//      loses the oldest return address, and returns past the bottom keep giving the bottom
//      one.
//
//      PD777's game fixes (PD777.cpp's PATCH_... and CMP_HA1_7bit) are the UPD_QUIRK_ flags.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "upd777_module.h"

/**
 * @brief      The address after this one : the LFSR advances, the page and A11 are kept.
 *
 * @param[in]  address  An address (11 bits)
 *
 * @return     The next address
 */
uint16_t UPDNextAddress(uint16_t address) {
    uint16_t feedback = 1 ^ ((address >> 5) & 1) ^ ((address >> 6) & 1);
    return (address & 0x780) | (((address << 1) | feedback) & 0x7F);
}

/**
 * @brief      How far along its page's sequence an address is : 0 is offset 00h, 126 the
 *             last (offset 40h).
 *
 * @param[in]  address  An address
 *
 * @return     0-126, or -1 for offset 7Fh, which the sequence never reaches.
 */
int UPDPagePosition(uint16_t address) {
    static int8_t position[128];
    static bool ready = false;
    if (!ready) {
        memset(position,-1,sizeof(position));
        uint16_t a = 0;
        for (int i = 0;i < UPD_PAGE_WORDS;i++) { position[a] = i;a = UPDNextAddress(a); }
        ready = true;
    }
    return position[address & 0x7F];
}

/**
 * @brief      The address at a position in a page's sequence.
 *
 * @param[in]  page      The page, 0-15 (bit 3 being A11)
 * @param[in]  position  0-126
 *
 * @return     The address
 */
uint16_t UPDPageAddress(int page,int position) {
    uint16_t a = 0;
    for (int i = 0;i < position;i++) a = UPDNextAddress(a);
    return (page << 7) | a;
}

/**
 * @brief      Reset (ACL) : PC 000 with A11 0, the stack full of 001 (DN p.77), all
 *             registers and flags clear. RAM is left alone, as games clear it themselves.
 *
 * @param      cpu     The CPU
 * @param[in]  rom     Its program, UPD_ROM_SIZE words
 * @param[in]  bus     The outside world
 * @param[in]  quirks  UPD_QUIRK_ flags
 */
void UPDReset(UPD777 *cpu,const uint16_t *rom,const UPDBUS *bus,uint32_t quirks) {
    UPDInitialiseTable();
    cpu->pc = 0;cpu->skip = false;
    cpu->a1 = cpu->a2 = cpu->a3 = cpu->a4 = 0;
    cpu->h = cpu->l = cpu->x4 = cpu->l2 = 0;
    for (int i = 0;i < UPD_STACK_SIZE;i++) cpu->stack[i] = UPDNextAddress(0);
    cpu->stb = 0;
    cpu->disp = cpu->gpe = cpu->kie = cpu->sme = false;
    cpu->mode = 0;cpu->fls = cpu->frs = 0;
    cpu->quirks = quirks;cpu->cycles = 0;
    cpu->rom = rom;cpu->bus = bus;
}

//
//      Helpers.
//
#define M           (cpu->ram[(cpu->h << 2) | cpu->l])
#define N2          (code & 3)                                                      // n=>L, in the low 2 bits

static void _Push(UPD777 *cpu,uint16_t address) {
    for (int i = UPD_STACK_SIZE - 1;i > 0;i--) cpu->stack[i] = cpu->stack[i - 1];
    cpu->stack[0] = address;
}

static uint16_t _Pop(UPD777 *cpu) {
    uint16_t address = cpu->stack[0];
    for (int i = 0;i < UPD_STACK_SIZE - 1;i++) cpu->stack[i] = cpu->stack[i + 1];
    return address;                                                                 // (The bottom stays.)
}

static void _SetMode(UPD777 *cpu,uint8_t value) {
    cpu->mode = value & 0x7F;
    if (cpu->bus != NULL && cpu->bus->setMode != NULL) cpu->bus->setMode(cpu->mode);
}

static void _SetSound(UPD777 *cpu,int channel,uint8_t value) {
    if (channel == 0) cpu->fls = value & 0x7F; else cpu->frs = value & 0x7F;
    if (cpu->bus != NULL && cpu->bus->setSound != NULL) cpu->bus->setSound(channel,value & 0x7F);
}

/**
 * @brief      An ALU operation : 0 AND, 1 ADD, 2 OR, 3 SUB.
 *
 * @param[in]  a       The first operand
 * @param[in]  b       The second
 * @param[in]  op      The operation
 * @param[in]  bits    The width (7, or 5 for H)
 * @param      skip    Set to whether the result skips : SUB on borrow, ADD on carry if
 *                     addSkip
 * @param[in]  addSkip ADD skips on carry
 *
 * @return     The result
 */
static uint8_t _ALU(uint8_t a,uint8_t b,int op,int bits,bool *skip,bool addSkip) {
    uint8_t mask = (1 << bits) - 1;
    *skip = false;
    switch (op) {
        case 0: return a & b;
        case 1: *skip = addSkip && (a + b) > mask;return (a + b) & mask;
        case 2: return a | b;
        default: *skip = (a < b);return (a - b) & mask;
    }
}

/**
 * @brief      Run one instruction cycle.
 *
 * @param      cpu   The CPU
 */
void UPDStep(UPD777 *cpu) {
    cpu->cycles++;
    if (cpu->skip) {                                                                // Skipped : the cycle is spent,
        cpu->skip = false;                                                          // nothing is done.
        cpu->pc = UPDNextAddress(cpu->pc);
        return;
    }
    uint16_t code = cpu->rom[cpu->pc & (UPD_ROM_SIZE - 1)] & 0xFFF;
    cpu->pc = UPDNextAddress(cpu->pc);
    const UPDOPCODE *row = UPDDecode(code);
    if (row == NULL) return;                                                        // Not an instruction : nothing.
    const UPDBUS *bus = cpu->bus;
    uint8_t value,a,b;
    bool skip;
    switch (row->op) {
        case UPD_NOP:
            break;
        case UPD_GPL:                                                               // J GPL : the gun's latch
            value = 0;
            cpu->skip = (bus != NULL && bus->gunLatch != NULL) ? bus->gunLatch(&value) : false;
            M = value & 0x7F;
            break;
        case UPD_NRM:                                                               // H=>NRM
            if (bus != NULL && bus->lineBuffer != NULL) bus->lineBuffer(cpu->h);
            break;
        case UPD_HX:                                                                // H<=>X : H with X4, L with L'
            value = cpu->h;cpu->h = cpu->x4 & 0x1F;cpu->x4 = value;
            value = cpu->l;cpu->l = cpu->l2;cpu->l2 = value;
            break;
        case UPD_SRE:
            cpu->pc = _Pop(cpu);
            break;
        case UPD_SRE1:
            cpu->pc = _Pop(cpu);cpu->skip = true;
            break;
        case UPD_STB:                                                               // n=>STB : shifted in
            cpu->stb = ((cpu->stb << 1) | (code & 1)) & 0x0F;
            break;
        case UPD_BLK4H:
            cpu->skip = (bus != NULL && bus->is4HBlank != NULL) && bus->is4HBlank();
            break;
        case UPD_VBLK:                                                              // J VBLK, which also clears every
            cpu->skip = (bus != NULL && bus->isVBlank != NULL) && bus->isVBlank();  // sprite's ySUB.
            for (int i = 0;i <= 0x18;i++) cpu->ram[(i << 2) | 3] &= 0x7E;
            break;
        case UPD_GPSW:
            cpu->skip = (bus != NULL && bus->gunSwitch != NULL) && bus->gunSwitch();
            break;
        case UPD_AMA:                                                               // A=>MA
            cpu->ram[cpu->h << 2] = cpu->a1;cpu->ram[(cpu->h << 2) | 1] = cpu->a2;
            cpu->ram[(cpu->h << 2) | 2] = cpu->a3;cpu->ram[(cpu->h << 2) | 3] = cpu->a4;
            break;
        case UPD_MAA:                                                               // MA=>A
            cpu->a1 = cpu->ram[cpu->h << 2];cpu->a2 = cpu->ram[(cpu->h << 2) | 1];
            cpu->a3 = cpu->ram[(cpu->h << 2) | 2];cpu->a4 = cpu->ram[(cpu->h << 2) | 3];
            break;
        case UPD_MAXA: {                                                            // MA<=>A
            uint8_t *m = &cpu->ram[cpu->h << 2],t;
            t = m[0];m[0] = cpu->a1;cpu->a1 = t;
            t = m[1];m[1] = cpu->a2;cpu->a2 = t;
            t = m[2];m[2] = cpu->a3;cpu->a3 = t;
            t = m[3];m[3] = cpu->a4;cpu->a4 = t;
            break;
        }
        case UPD_PDJ:                                                               // J PDn / J/ PDn : a paddle input,
        case UPD_PDNJ:                                                              // whose value goes to M (as PD777).
            value = 0;
            skip = (bus != NULL && bus->paddle != NULL) ? bus->paddle((code >> 2) & 3,&value) : false;
            cpu->skip = (row->op == UPD_PDJ) ? skip : !skip;
            M = value & 0x7F;
            break;
        case UPD_TSTMK:                                                             // BOJ M-k
            cpu->skip = M < (code & 0x7F);
            break;
        case UPD_ADDMK:                                                             // CAJ M+k=>M, n=>L
            value = M + (code & 0x1F);
            cpu->skip = value > 0x7F;M = value & 0x7F;
            cpu->l = (code >> 5) & 3;
            break;
        case UPD_SUBMK:                                                             // BOJ M-k=>M, n=>L
            cpu->skip = M < (code & 0x1F);M = (M - (code & 0x1F)) & 0x7F;
            cpu->l = (code >> 5) & 3;
            break;
        case UPD_TEST: {                                                            // 0010 rr i R oo nn : tests
            int rr = (code >> 6) & 3,inv = (code >> 5) & 1,R = (code >> 4) & 1,oo = (code >> 2) & 3;
            b = R ? cpu->a2 : cpu->a1;
            a = (rr == 0) ? cpu->a1 : (rr == 1) ? cpu->a2 : (rr == 2) ? M : cpu->h;
            if (rr == 3) {                                                          // H : 5 bits, unless HA_7BIT
                bool full = (cpu->quirks & UPD_QUIRK_HA_7BIT) && R == 0 && oo != 0;
                if (!full) b &= 0x1F;
            }
            if (rr == 2 && R == 0 && oo == 2 && inv && N2 == 0 && (cpu->quirks & UPD_QUIRK_MA1_LSB)) {
                a &= 0x7E;b &= 0x7E;                                                // PD777 : finds PRIO 1 sprites
            }
            bool result = (oo == 0) ? (a & b) == 0 : (oo == 2) ? (a == b) : (a < b);
            cpu->skip = inv ? !result : result;
            cpu->l = N2;
            break;
        }
        case UPD_NL:
            cpu->l = N2;
            break;
        case UPD_A2A1:
            cpu->a1 = cpu->a2;cpu->l = N2;
            break;
        case UPD_A1A2:
            cpu->a2 = cpu->a1;cpu->l = N2;
            break;
        case UPD_A1SA2:                                                             // BOJ A1-A2=>A2
            cpu->skip = cpu->a1 < cpu->a2;cpu->a2 = (cpu->a1 - cpu->a2) & 0x7F;cpu->l = N2;
            break;
        case UPD_A2SA1:                                                             // BOJ A2-A1=>A1
            if (cpu->quirks & UPD_QUIRK_A2A1_MOVE) {
                cpu->a1 = cpu->a2;                                                  // PD777 : Battle Vader, Pakpak
            } else {
                cpu->skip = cpu->a2 < cpu->a1;cpu->a1 = (cpu->a2 - cpu->a1) & 0x7F;
            }
            cpu->l = N2;
            break;
        case UPD_FLS:                                                               // x=>FLS, 0=>L
        case UPD_FRS:                                                               // x=>FRS, 1=>L
        case UPD_MODE:                                                              // x=>MODE, 1n=>L
            value = ((code & 0xC0) == 0x00) ? cpu->a1 : ((code & 0xC0) == 0x40) ? cpu->a2 : M;
            if (row->op == UPD_MODE) _SetMode(cpu,value); else _SetSound(cpu,row->op == UPD_FRS,value);
            cpu->l = (row->op == UPD_FLS) ? 0 : (row->op == UPD_FRS) ? 1 : N2;
            break;
        case UPD_RS:                                                                // x=>RS : shift right
            if ((code & 0xC0) == 0x00) cpu->a1 >>= 1; else if ((code & 0xC0) == 0x40) cpu->a2 >>= 1; else M >>= 1;
            cpu->l = N2;
            break;
        case UPD_ALUA: {                                                            // 0011 0r1R oo nn : A op A => A
            uint8_t *d = ((code >> 6) & 1) ? &cpu->a2 : &cpu->a1;
            b = ((code >> 4) & 1) ? cpu->a2 : cpu->a1;
            *d = _ALU(*d,b,(code >> 2) & 3,7,&skip,(cpu->quirks & UPD_QUIRK_ADD_SKIP) != 0);
            cpu->skip = skip;cpu->l = N2;
            break;
        }
        case UPD_ALUM:                                                              // M op A => M
            b = ((code >> 4) & 1) ? cpu->a2 : cpu->a1;
            M = _ALU(M,b,(code >> 2) & 3,7,&skip,true);                             // (M+A skips on carry.)
            cpu->skip = skip;cpu->l = N2;
            break;
        case UPD_ALUH:                                                              // H op A => H, 5 bits
            b = (((code >> 4) & 1) ? cpu->a2 : cpu->a1) & 0x1F;
            cpu->h = _ALU(cpu->h,b,(code >> 2) & 3,5,&skip,(cpu->quirks & UPD_QUIRK_ADD_SKIP) != 0);
            cpu->skip = skip;cpu->l = N2;
            break;
        case UPD_A1M: M = cpu->a1;cpu->l = N2;break;
        case UPD_A2M: M = cpu->a2;cpu->l = N2;break;
        case UPD_MXA1: value = M;M = cpu->a1;cpu->a1 = value;cpu->l = N2;break;
        case UPD_MXA2: value = M;M = cpu->a2;cpu->a2 = value;cpu->l = N2;break;
        case UPD_MA1: cpu->a1 = M;cpu->l = N2;break;
        case UPD_MA2: cpu->a2 = M;cpu->l = N2;break;
        case UPD_A1H: cpu->h = cpu->a1 & 0x1F;cpu->l = N2;break;
        case UPD_A2H: cpu->h = cpu->a2 & 0x1F;cpu->l = N2;break;
        case UPD_HA1: cpu->a1 = cpu->h;cpu->l = N2;break;
        case UPD_HA2: cpu->a2 = cpu->h;cpu->l = N2;break;
        case UPD_A11:                                                               // n=>A11
            cpu->pc = (cpu->pc & 0x3FF) | ((code & 1) << 10);
            break;
        case UPD_JPM:                                                               // JPM : via M, A11 = n, L = 0
            cpu->pc = ((code & 1) << 10) | ((M & 0x1F) << 2) | 2 | (code & 1);
            cpu->l = 0;
            break;
        case UPD_FLAGS:                                                             // d=>D, g=>G, k=>K, s=>S, n=>A11
            cpu->disp = (code >> 5) & 1;cpu->gpe = (code >> 4) & 1;
            cpu->kie = (code >> 3) & 1;cpu->sme = (code >> 2) & 1;
            cpu->pc = (cpu->pc & 0x3FF) | ((code & 1) << 10);
            break;
        case UPD_SUBHK:                                                             // BOJ H-k=>H
            cpu->skip = cpu->h < (code & 0x1F);cpu->h = (cpu->h - (code & 0x1F)) & 0x1F;
            break;
        case UPD_ADDHK:                                                             // CAJ H+k=>H
            value = cpu->h + (code & 0x1F);
            cpu->skip = (value > 0x1F) && !(cpu->quirks & UPD_QUIRK_HK_NOSKIP);
            cpu->h = value & 0x1F;
            break;
        case UPD_KM:                                                                // k=>M, or KIN (KIE), or HCL (SME)
            if (cpu->kie) {
                M = (bus != NULL && bus->keyInput != NULL) ? bus->keyInput(cpu->stb) & 0x7F : 0;
            } else if (cpu->sme) {
                M = (bus != NULL && bus->horizontalCounter != NULL) ? bus->horizontalCounter() & 0x7F : 0;
            } else {
                M = code & 0x7F;
            }
            break;
        case UPD_KLH:                                                               // k=>L,H
            cpu->l = (code >> 5) & 3;cpu->h = code & 0x1F;
            break;
        case UPD_KA1: cpu->a1 = code & 0x7F;break;
        case UPD_KA2: cpu->a2 = code & 0x7F;break;
        case UPD_KA3: cpu->a3 = code & 0x7F;break;
        case UPD_KA4: cpu->a4 = code & 0x7F;break;
        case UPD_JP:                                                                // JP : A11 kept
            cpu->pc = (cpu->pc & 0x400) | (code & 0x3FF);
            break;
        case UPD_JS:                                                                // JS : A11 = 0, return address pushed
            _Push(cpu,cpu->pc);
            cpu->pc = code & 0x3FF;
            break;
    }
}
