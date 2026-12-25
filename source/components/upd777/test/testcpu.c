// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      testcpu.c
//      Purpose :   Unit tests for the µPD777 core, run on the PC (make -C this directory)
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each test puts a few instructions at the start of page 0 (in LFSR order, as the CPU
//      runs them), steps the CPU and checks the registers and RAM. A stub bus records what
//      the CPU did to the outside world.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "upd777_module.h"

static uint16_t rom[UPD_ROM_SIZE];
static UPD777 cpu;
static int failures = 0,checks = 0;

//
//      The stub bus.
//
static int nrmCount;static uint8_t nrmLast;
static bool blank4H,blankV;
static uint8_t lastMode,lastSound[2],stbSeen;
static uint8_t _Keys(uint8_t stb) { stbSeen = stb;return 0x55; }
static uint8_t _HCL(void) { return 0x2A; }
static bool _Paddle(int n,uint8_t *v) { *v = 0x10 + n;return n == 1; }
static bool _Gun(uint8_t *v) { *v = 0x02;return true; }
static void _NRM(uint8_t h) { nrmCount++;nrmLast = h; }
static bool _4H(void) { return blank4H; }
static bool _VB(void) { return blankV; }
static void _Mode(uint8_t m) { lastMode = m; }
static void _Sound(int c,uint8_t v) { lastSound[c] = v; }
static const UPDBUS bus = { _NRM,_4H,_VB,_Keys,_HCL,_Paddle,_Gun,NULL,_Mode,_Sound };

static void _Check(bool ok,const char *fmt,...) {
    checks++;
    if (ok) return;
    failures++;
    va_list a;va_start(a,fmt);
    printf("FAIL : ");vprintf(fmt,a);printf("\n");
    va_end(a);
}

/**
 * @brief      Load a program at 000 (in LFSR order) and reset.
 */
static void _Program(uint32_t quirks,int count,...) {
    memset(rom,0,sizeof(rom));
    va_list a;va_start(a,count);
    uint16_t address = 0;
    for (int i = 0;i < count;i++) { rom[address] = va_arg(a,int);address = UPDNextAddress(address); }
    va_end(a);
    UPDReset(&cpu,rom,&bus,quirks);
    memset(cpu.ram,0,sizeof(cpu.ram));
}

static void _Run(int n) { while (n-- > 0) UPDStep(&cpu); }

//
//      The tests.
//
static void _TestLFSR(void) {
    uint16_t a = 0;
    bool seen[128] = { false };
    for (int i = 0;i < 127;i++) {
        _Check(!seen[a & 0x7F],"LFSR repeats at step %d",i);
        seen[a & 0x7F] = true;
        _Check(UPDPagePosition(a) == i,"position of %03X",a);
        a = UPDNextAddress(a);
    }
    _Check(a == 0,"LFSR cycle is 127");
    _Check(!seen[0x7F] && UPDPagePosition(0x7F) == -1,"7Fh is never reached");
    _Check(UPDNextAddress(0x440) == 0x400 && UPDNextAddress(0x7C0) == 0x780,"stays in page and half");
    _Check(UPDNextAddress(0x000) == 0x001 && UPDNextAddress(0x001) == 0x003,"001, 003 follow 000");
    _Check(UPDPageAddress(3,UPDPagePosition(0x1B5 & 0x7F)) == (0x180 | (0x1B5 & 0x7F)),"page address");
}

static void _TestLoads(void) {
    _Program(0,6,0x612,0x6A3,0x734,0x7C5,0x599,0x51F);                             // k=>A1..A4, $19=>L,H, $1F=>M
    _Run(6);
    _Check(cpu.a1 == 0x12 && cpu.a2 == 0x23 && cpu.a3 == 0x34 && cpu.a4 == 0x45,"k=>An");
    _Check(cpu.h == 0x19 && cpu.l == 0 && cpu.ram[0x64] == 0x1F,"k=>L,H then k=>M");
    _Program(0,3,0x5BF,0x57F,0x054);                                                // $3F=>L,H : L 1 H 1F
    cpu.a1 = 1;cpu.a2 = 2;cpu.a3 = 3;cpu.a4 = 4;
    _Run(3);
    _Check(cpu.h == 0x1F && cpu.l == 1 && cpu.ram[0x7D] == 2,"A=>MA after $7F=>M");
    _Check(cpu.ram[0x7C] == 1 && cpu.ram[0x7E] == 3 && cpu.ram[0x7F] == 4,"A=>MA");
}

static void _TestSkip(void) {
    _Program(0,4,0x105,0x6A1,0x6A2,0x000);                                          // CAJ M+5 (no carry), $21, $22
    _Run(3);
    _Check(cpu.a2 == 0x22 && cpu.cycles == 3,"no skip");
    _Program(0,4,0x105,0x6A1,0x6A2,0x000);
    cpu.ram[0] = 0x7D;
    _Run(2);
    _Check(cpu.ram[0] == 0x02 && cpu.a2 == 0 && cpu.skip == false && cpu.cycles == 2,"carry skips, taking a cycle");
    _Run(1);
    _Check(cpu.a2 == 0x22,"after the skip");
    _Program(0,2,0x0C0 | 0x10,0x6A1);                                               // BOJ M-$50 with M=$4F
    cpu.ram[0] = 0x4F;_Run(2);
    _Check(cpu.a2 == 0,"M-k borrow skips");
}

static void _TestTests(void) {
    struct { uint16_t code;uint8_t a1,a2,m,h;bool skip; } t[] = {
        { 0x210,0x0F,0x30,0,0,true },  { 0x210,0x0F,0x31,0,0,false },             // EQJ A1&A2
        { 0x230,0x0F,0x31,0,0,true },                                               // EQJ/ A1&A2
        { 0x218,0x11,0x11,0,0,true },  { 0x238,0x11,0x11,0,0,false },             // A1=A2
        { 0x21C,0x10,0x11,0,0,true },  { 0x23C,0x10,0x11,0,0,false },             // A1-A2
        { 0x24C,0x10,0x11,0,0,false }, { 0x26C,0x10,0x11,0,0,true },              // A2-A1
        { 0x288,0x33,0,0x33,0,true },  { 0x28C,0x34,0,0x33,0,true },              // M=A1, M-A1
        { 0x2D8,0,0x25,0,0x05,true },  { 0x2DC,0,0x26,0,0x05,true },             // H=A2 (5 bits), H-A2
        { 0x208,0x12,0,0,0,true },     { 0x22C,0x12,0,0,0,true },                 // A1=A1, BOJ/ A1-A1
    };
    for (int i = 0;i < (int)(sizeof(t) / sizeof(t[0]));i++) {
        _Program(0,1,t[i].code | 2);
        cpu.a1 = t[i].a1;cpu.a2 = t[i].a2;cpu.ram[0] = t[i].m;cpu.h = t[i].h;
        if (t[i].h != 0) cpu.ram[t[i].h << 2] = t[i].m;
        _Run(1);
        _Check(cpu.skip == t[i].skip && cpu.l == 2,"test %03X",t[i].code);
    }
    _Program(UPD_QUIRK_HA_7BIT,1,0x2C8);cpu.h = 0x05;cpu.a1 = 0x25;_Run(1);
    _Check(!cpu.skip,"HA_7BIT : H=A1 uses 7 bits");
    _Program(0,1,0x2C8);cpu.h = 0x05;cpu.a1 = 0x25;_Run(1);
    _Check(cpu.skip,"H=A1 uses 5 bits");
    _Program(UPD_QUIRK_MA1_LSB,1,0x2A8);cpu.a1 = 0x10;cpu.ram[0] = 0x11;_Run(1);
    _Check(!cpu.skip,"MA1_LSB : M=A1 ignores bit 0");
    _Program(0,1,0x2A8);cpu.a1 = 0x10;cpu.ram[0] = 0x11;_Run(1);
    _Check(cpu.skip,"EQJ/ M=A1");
}

static void _TestALU(void) {
    _Program(0,1,0x334);cpu.a1 = 0x70;cpu.a2 = 0x20;_Run(1);                        // CAJ A1+A2=>A1
    _Check(cpu.a1 == 0x10 && !cpu.skip,"A1+A2 wraps, no skip");
    _Program(UPD_QUIRK_ADD_SKIP,1,0x334);cpu.a1 = 0x70;cpu.a2 = 0x20;_Run(1);
    _Check(cpu.a1 == 0x10 && cpu.skip,"ADD_SKIP");
    _Program(0,1,0x33C);cpu.a1 = 0x10;cpu.a2 = 0x20;_Run(1);                        // BOJ A1-A2=>A1
    _Check(cpu.a1 == 0x70 && cpu.skip,"A1-A2 borrow");
    _Program(0,1,0x3A4);cpu.a1 = 0x50;cpu.ram[0] = 0x40;_Run(1);                    // CAJ M+A1=>M
    _Check(cpu.ram[0] == 0x10 && cpu.skip,"M+A1 carry skips");
    _Program(0,1,0x3B8);cpu.a2 = 0x0F;cpu.ram[0] = 0x30;_Run(1);                    // M|A2=>M
    _Check(cpu.ram[0] == 0x3F,"M|A2");
    _Program(0,1,0x3EC);cpu.h = 3;cpu.a1 = 0x24;_Run(1);                            // BOJ H-A1=>H
    _Check(cpu.h == 0x1F && cpu.skip,"H-A1 (5 bits) borrow");
    _Program(0,1,0x34C);cpu.a1 = 0x05;cpu.a2 = 0x03;_Run(1);                        // BOJ A2-A1=>A1
    _Check(cpu.a1 == 0x7E && cpu.skip,"A2-A1=>A1");
    _Program(UPD_QUIRK_A2A1_MOVE,1,0x34C);cpu.a1 = 0x05;cpu.a2 = 0x03;_Run(1);
    _Check(cpu.a1 == 0x03 && !cpu.skip,"A2A1_MOVE");
    _Program(0,2,0x318,0x398);cpu.a1 = 0x41;cpu.ram[0] = 0x7F;_Run(2);
    _Check(cpu.a1 == 0x20 && cpu.ram[0] == 0x3F,"right shifts");
    _Program(0,1,0x4C3);cpu.h = 0x1E;_Run(1);
    _Check(cpu.h == 0x01 && cpu.skip,"H+k carry skips");
    _Program(UPD_QUIRK_HK_NOSKIP,1,0x4C3);cpu.h = 0x1E;_Run(1);
    _Check(cpu.h == 0x01 && !cpu.skip,"HK_NOSKIP");
    _Program(0,1,0x384);cpu.a1 = 0x11;cpu.ram[0] = 0x22;_Run(1);
    _Check(cpu.a1 == 0x22 && cpu.ram[0] == 0x11,"M<=>A1");
}

static void _TestJumps(void) {
    _Program(0,2,0x400 | 1,0x000);_Run(1);                                         // $1=>A11
    _Check(cpu.pc == 0x401,"n=>A11 : %03X",cpu.pc);
    _Program(0,1,0x800 | 0x123);_Run(1);
    _Check(cpu.pc == 0x123,"JP");
    _Program(0,1,0x400 | 1);
    rom[0x401] = 0x800 | 0x055;_Run(2);
    _Check(cpu.pc == 0x455,"JP keeps A11");
    _Program(0,1,0xC00 | 0x100);
    _Run(1);
    _Check(cpu.pc == 0x100 && cpu.stack[0] == 0x001,"JS pushes the next address");
    rom[0x100] = 0x060;_Run(1);                                                     // SRE+1
    _Check(cpu.pc == 0x001 && cpu.skip,"SRE+1");
    UPDReset(&cpu,rom,&bus,0);
    cpu.pc = 0x200;
    rom[0x200] = 0xC00 | 0x210;rom[0x210] = 0xC00 | 0x220;rom[0x220] = 0xC00 | 0x230;rom[0x230] = 0xC00 | 0x240;
    _Run(4);
    uint16_t r1 = UPDNextAddress(0x210),r2 = UPDNextAddress(0x220),r3 = UPDNextAddress(0x230);
    _Check(cpu.stack[0] == r3 && cpu.stack[1] == r2 && cpu.stack[2] == r1,"four calls lose the oldest");
    rom[0x240] = 0x020;rom[r3] = 0x020;rom[r2] = 0x020;rom[r1] = 0x020;
    _Run(4);
    _Check(cpu.pc == r1,"a return past the bottom repeats it : %03X",cpu.pc);
    _Program(0,1,0x403);cpu.ram[0] = 0x05;cpu.l = 2;cpu.ram[2] = 0x05;_Run(1);     // JPM, $1=>A11
    _Check(cpu.pc == (0x400 | (5 << 2) | 3) && cpu.l == 0,"JPM : %03X",cpu.pc);
}

static void _TestBus(void) {
    _Program(0,5,0x029,0x028,0x029,0x029,0x5C0);                                    // 1,0,1,1=>STB ; $40=>L,H
    _Run(5);
    _Check(cpu.stb == 0x0B,"n=>STB shifts");
    _Program(0,2,0x448,0x500);_Run(2);                                              // K=1, k=>M reads keys
    _Check(cpu.kie && cpu.ram[0] == 0x55,"k=>M with KIE reads KIN");
    _Program(0,2,0x444,0x500);_Run(2);
    _Check(cpu.sme && cpu.ram[0] == 0x2A,"k=>M with SME reads HCL");
    _Program(0,2,0x461,0x000);_Run(1);
    _Check(cpu.disp && cpu.pc == 0x401,"flags and A11");
    nrmCount = 0;_Program(0,2,0x59A,0x008);_Run(2);
    _Check(nrmCount == 1 && nrmLast == 0x1A,"H=>NRM");
    _Program(0,2,0x30A,0x349);cpu.a1 = 0x41;cpu.a2 = 0x33;_Run(2);
    _Check(lastMode == 0x41 && cpu.mode == 0x41 && lastSound[1] == 0x33 && cpu.l == 1,"MODE and FRS");
    blankV = true;_Program(0,1,0x04A);
    for (int i = 0;i < 25;i++) cpu.ram[i * 4 + 3] = 0x7F;
    cpu.ram[0x67] = 0x7F;_Run(1);
    _Check(cpu.skip && cpu.ram[3] == 0x7E && cpu.ram[0x63] == 0x7E && cpu.ram[0x67] == 0x7F,"J VBLK clears ySUB of 00-18");
    blankV = false;blank4H = true;_Program(0,1,0x049);_Run(1);
    _Check(cpu.skip,"J 4H BLK");
    _Program(0,2,0x034,0x070);_Run(1);
    _Check(cpu.skip && cpu.ram[0] == 0x11,"J PD2");
    _Run(1);_Run(0);
    _Program(0,1,0x070);_Run(1);
    _Check(cpu.skip && cpu.ram[0] == 0x10,"J/ PD1");
    _Program(0,1,0x004);_Run(1);
    _Check(cpu.skip && cpu.ram[0] == 0x02,"J GPL");
    _Program(0,3,0x5A1,0x018,0x018);cpu.x4 = 0x07;cpu.l2 = 3;_Run(2);
    _Check(cpu.h == 0x07 && cpu.l == 3 && cpu.x4 == 0x01 && cpu.l2 == 1,"H<=>X");
}

static void _TestDisassembler(void) {
    char text[64];
    struct { uint16_t code;const char *text; } t[] = {
        { 0x000,"NOP" },{ 0x102,"CAJ  M+$2=>M, $0=>L" },{ 0x049,"J    4H BLK" },
        { 0x2A8,"EQJ/ M=A1, $0=>L" },{ 0x599,"$19=>L,H" },{ 0x460,"$1=>D, $0=>G, $0=>K, $0=>S, $0=>A11" },
        { 0x92E,"JP $12E" },{ 0x001,"$001" },{ 0x34D,"BOJ  A2-A1=>A1, $1=>L" },{ 0x029,"$1=>STB" },
    };
    for (int i = 0;i < (int)(sizeof(t) / sizeof(t[0]));i++) {
        UPDDisassemble(0x100,t[i].code,text,sizeof(text),NULL);
        _Check(strcmp(text,t[i].text) == 0,"disassemble %03X : '%s' not '%s'",t[i].code,text,t[i].text);
    }
    int known = 0;
    for (int c = 0;c < 4096;c++) known += UPDDecode(c) != NULL;
    _Check(known == 3726,"%d codes decode",known);
}

int main(void) {
    _TestLFSR();_TestLoads();_TestSkip();_TestTests();_TestALU();_TestJumps();_TestBus();_TestDisassembler();
    printf("%d checks, %d failed\n",checks,failures);
    return failures != 0;
}
