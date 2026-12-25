// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvsound_module.h
//      Purpose :   The µPD777's sound : two square waves (FLS, FRS) and the reverb (REV)
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      documents/development/hardware.md §5. Each channel is 15734 / (N - 1) Hz, silent for N of 0 or
//      1. With MODE's REV bit set, a note written dies away (PD777's model). Plain C : the
//      machine calls CVSWrite as the CPU writes, the sound output calls CVSRender.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct _CVSCHANNEL {
    uint8_t  value;                                                                 // FLS or FRS
    uint32_t phase;                                                                 // 16.16 fraction of a cycle
    uint32_t step;                                                                  // Added a sample
    float    volume;                                                                // 1.0 : full
    int      hold;                                                                  // Samples before the decay starts
    bool     decaying;
} CVSCHANNEL;

typedef struct _CVSOUND {
    CVSCHANNEL channel[2];                                                          // FLS, FRS
    bool       reverb;                                                              // MODE bit 6
    int        sampleRate;
    bool       mute;
} CVSOUND;

void CVSReset(CVSOUND *sound,int sampleRate);
void CVSWrite(CVSOUND *sound,int channel,uint8_t value);                            // FLS (0) or FRS (1) written
void CVSSetMode(CVSOUND *sound,uint8_t mode);                                       // MODE written (REV)
void CVSRender(CVSOUND *sound,int16_t *stereo,int frames);                          // Interleaved L R samples
