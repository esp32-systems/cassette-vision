// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvrun.c
//      Purpose :   Run a cartridge with no display : for tests, traces and screenshots
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      cvrun <cart.cvc> [options]
//
//          -f <n>                  run n fields (default 300, 5 seconds)
//          -k <key>@<from>-<to>    hold a control from field 'from' to 'to'. Keys : start
//                                  select aux l1l l1r l2l l2r p1 p2 p3 p4 s1..s5 gun
//          -d <dial>=<value>       set dial 1-4 (0-125)
//          -g <x>,<y>              aim the gun (dots)
//          -s <file.ppm>           a screenshot of the last frame (1092 x 720)
//          -S <prefix>             a screenshot of every frame shown, prefix0000.ppm ...
//          -t <from>-<to>          trace the CPU over those fields (stdout)
//          -w <file.wav>           record the sound
//          -q                      no summary
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cassvision_module.h"

#define MAX_PRESSES (64)
#define SCALE_X     (3)                                                             // Pixels a quarter dot
#define SCALE_Y     (3)                                                             // Lines a line
#define WIDTH       (CVV_CELLS * SCALE_X)
#define HEIGHT      (CVV_ROWS * CVV_LINES_PER_ROW * SCALE_Y)

typedef struct { char key[8];int from,to; } PRESS;

static CVMACHINE m;
static PRESS presses[MAX_PRESSES];
static int pressCount = 0;
static int traceFrom = -1,traceTo = -1,field = 0;

static void _Trace(const UPD777 *cpu) {
    if (field < traceFrom || field > traceTo) return;
    char text[64];
    uint16_t code = cpu->rom[cpu->pc];
    UPDDisassemble(cpu->pc,code,text,sizeof(text),NULL);
    printf("%04d %3d:%02d %03X %03X  %-34s A1:%02X A2:%02X A3:%02X A4:%02X H:%02X L:%d STB:%X\n",
           field,m.video.vc,m.video.hc,cpu->pc,code,text,cpu->a1,cpu->a2,cpu->a3,cpu->a4,cpu->h,cpu->l,cpu->stb);
}

static void _Screenshot(const char *path) {
    FILE *f = fopen(path,"wb");
    if (f == NULL) { fprintf(stderr,"cvrun : can't write %s\n",path);return; }
    fprintf(f,"P6\n%d %d\n255\n",WIDTH,HEIGHT);
    static CVVROWCELLS cells;
    static uint8_t line[WIDTH * 3];
    for (int row = 0;row < CVV_ROWS;row++) {
        CVVRenderRow(&m.video,row,cells);
        for (int l = 0;l < CVV_LINES_PER_ROW;l++) {
            for (int c = 0;c < CVV_CELLS;c++) {
                for (int p = 0;p < SCALE_X;p++) {
                    uint8_t *px = line + (c * SCALE_X + p) * 3;
                    px[0] = cells[l][c] >> 16;px[1] = cells[l][c] >> 8;px[2] = cells[l][c];
                }
            }
            for (int r = 0;r < SCALE_Y;r++) fwrite(line,1,sizeof(line),f);
        }
    }
    fclose(f);
}

static void _Controls(void) {
    CVCONTROLS c;
    memset(&c,0,sizeof(c));
    c.gunX = m.controls.gunX;c.gunY = m.controls.gunY;
    memcpy(c.dial,m.controls.dial,4);
    for (int i = 0;i < pressCount;i++) {
        PRESS *p = &presses[i];
        if (field < p->from || field > p->to) continue;
        const char *k = p->key;
        if (strcmp(k,"start") == 0) c.start = true;
        else if (strcmp(k,"select") == 0) c.select = true;
        else if (strcmp(k,"aux") == 0) c.aux = true;
        else if (strcmp(k,"l1l") == 0) c.lever[0] = -1;
        else if (strcmp(k,"l1r") == 0) c.lever[0] = 1;
        else if (strcmp(k,"l2l") == 0) c.lever[1] = -1;
        else if (strcmp(k,"l2r") == 0) c.lever[1] = 1;
        else if (k[0] == 'p' && k[1] >= '1' && k[1] <= '4') c.push[k[1] - '1'] = true;
        else if (k[0] == 's' && k[1] >= '1' && k[1] <= '5') c.slide = k[1] - '0';
        else if (strcmp(k,"gun") == 0) c.trigger = true;
    }
    CVMSetControls(&m,&c);
}

static void _WriteWavHeader(FILE *f,int samples) {
    uint32_t rate = 44100,bytes = samples * 2;
    uint8_t h[44];
    memcpy(h,"RIFF",4);uint32_t v = 36 + bytes;memcpy(h + 4,&v,4);memcpy(h + 8,"WAVEfmt ",8);
    v = 16;memcpy(h + 16,&v,4);uint16_t s = 1;memcpy(h + 20,&s,2);memcpy(h + 22,&s,2);
    memcpy(h + 24,&rate,4);v = rate * 2;memcpy(h + 28,&v,4);s = 2;memcpy(h + 32,&s,2);s = 16;memcpy(h + 34,&s,2);
    memcpy(h + 36,"data",4);memcpy(h + 40,&bytes,4);
    fseek(f,0,SEEK_SET);fwrite(h,1,44,f);
}

int main(int argc,char *argv[]) {
    const char *cartName = NULL,*shotName = NULL,*shotPrefix = NULL,*wavName = NULL;
    int fields = 300;
    bool quiet = false;
    for (int i = 1;i < argc;i++) {
        const char *a = argv[i],*v = (i + 1 < argc) ? argv[i + 1] : "";
        if (strcmp(a,"-f") == 0) { fields = atoi(v);i++; }
        else if (strcmp(a,"-k") == 0 && pressCount < MAX_PRESSES) {
            PRESS *p = &presses[pressCount++];
            if (sscanf(v,"%7[^@]@%d-%d",p->key,&p->from,&p->to) != 3) { fprintf(stderr,"cvrun : -k key@from-to\n");return 2; }
            i++;
        }
        else if (strcmp(a,"-d") == 0) { int d,x;if (sscanf(v,"%d=%d",&d,&x) == 2 && d >= 1 && d <= 4) m.controls.dial[d - 1] = x;i++; }
        else if (strcmp(a,"-g") == 0) { sscanf(v,"%d,%d",&m.controls.gunX,&m.controls.gunY);i++; }
        else if (strcmp(a,"-s") == 0) { shotName = v;i++; }
        else if (strcmp(a,"-S") == 0) { shotPrefix = v;i++; }
        else if (strcmp(a,"-t") == 0) { sscanf(v,"%d-%d",&traceFrom,&traceTo);i++; }
        else if (strcmp(a,"-w") == 0) { wavName = v;i++; }
        else if (strcmp(a,"-q") == 0) quiet = true;
        else cartName = a;
    }
    if (cartName == NULL) { fprintf(stderr,"cvrun <cart.cvc> [-f fields] [-k key@from-to] [-s shot.ppm] [-t from-to] ...\n");return 2; }
    FILE *f = fopen(cartName,"rb");
    if (f == NULL) { fprintf(stderr,"cvrun : can't open %s\n",cartName);return 1; }
    static uint8_t data[65536];
    int size = fread(data,1,sizeof(data),f);
    fclose(f);
    char error[128];
    CVCONTROLS saved = m.controls;
    m.sound.sampleRate = 44100;
    if (!CVMLoad(&m,data,size,error,sizeof(error))) { fprintf(stderr,"cvrun : %s : %s\n",cartName,error);return 1; }
    m.controls = saved;
    if (traceFrom >= 0) m.trace = _Trace;
    FILE *wav = NULL;
    int samples = 0;
    if (wavName != NULL) { wav = fopen(wavName,"wb");if (wav) fseek(wav,44,SEEK_SET); }
    int frames = 0,lastFrameField = -1;
    for (field = 0;field < fields;field++) {
        _Controls();
        if (CVMRunField(&m)) {
            frames++;lastFrameField = field;
            if (shotPrefix != NULL) {
                char name[1024];
                snprintf(name,sizeof(name),"%s%04d.ppm",shotPrefix,field);
                _Screenshot(name);
            }
        }
        if (wav != NULL) {                                                          // 735 samples a field
            int16_t buffer[735 * 2],mono[735];
            CVSRender(&m.sound,buffer,735);
            for (int i = 0;i < 735;i++) mono[i] = buffer[i * 2];
            fwrite(mono,2,735,wav);samples += 735;
        }
    }
    if (wav != NULL) { _WriteWavHeader(wav,samples);fclose(wav); }
    if (shotName != NULL) _Screenshot(shotName);
    if (!quiet) {
        printf("%s : %d fields, %d frames shown (last at field %d), %llu cycles, PC %03X\n",
               m.cart.title,fields,frames,lastFrameField,(unsigned long long)m.cpu.cycles,m.cpu.pc);
    }
    return 0;
}
