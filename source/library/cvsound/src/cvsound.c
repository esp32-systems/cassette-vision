// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvsound.c
//      Purpose :   The µPD777's sound : two square waves and the reverb
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The chip mixes both channels onto one pin, so this is mono, the same on both sides.
//      FRS is played quieter than FLS, and the reverb dies away 0.04s after a note is
//      written, by 0.9994 a sample (at 44.1kHz), as PD777 does : both choices by ear.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <math.h>
#include "cvsound_module.h"

#define LINE_FREQUENCY  (15734.0)                                                   // Hz
#define AMPLITUDE       (6000)                                                      // Of FLS, of 32767
static const float channelLevel[2] = { 1.0f,0.25f };

void CVSReset(CVSOUND *sound,int sampleRate) {
    memset(sound,0,sizeof(*sound));
    sound->sampleRate = (sampleRate > 0) ? sampleRate : 44100;
    for (int c = 0;c < 2;c++) sound->channel[c].value = 1;
}

/**
 * @brief      A channel's register is written : its frequency changes, and with the
 *             reverb on, the note starts again at full volume and then dies away.
 */
void CVSWrite(CVSOUND *sound,int channel,uint8_t value) {
    CVSCHANNEL *c = &sound->channel[channel & 1];
    value &= 0x7F;
    c->value = value;
    c->step = (value <= 1) ? 0 : (uint32_t)(LINE_FREQUENCY / (value - 1) * 65536.0 / sound->sampleRate);
    c->volume = 1.0f;
    c->decaying = sound->reverb;
    c->hold = sound->sampleRate * 4 / 100;
}

void CVSSetMode(CVSOUND *sound,uint8_t mode) {
    bool reverb = (mode & 0x40) != 0;
    if (reverb == sound->reverb) return;
    sound->reverb = reverb;
    for (int c = 0;c < 2;c++) {                                                     // Turning it off : full volume.
        if (!reverb) { sound->channel[c].decaying = false;sound->channel[c].volume = 1.0f; }
    }
}

/**
 * @brief      Make samples.
 *
 * @param      sound   The sound
 * @param      stereo  frames x 2 samples
 * @param[in]  frames  How many
 */
void CVSRender(CVSOUND *sound,int16_t *stereo,int frames) {
    float decay = powf(0.9994f,44100.0f / (float)sound->sampleRate);               // The same rate at any frequency
    for (int i = 0;i < frames;i++) {
        float total = 0.0f;
        for (int n = 0;n < 2;n++) {
            CVSCHANNEL *c = &sound->channel[n];
            if (c->step == 0 || sound->mute) continue;
            c->phase = (c->phase + c->step) & 0xFFFF;
            total += ((c->phase & 0x8000) ? 1.0f : -1.0f) * c->volume * channelLevel[n];
            if (c->decaying) {
                if (c->hold > 0) c->hold--; else c->volume *= decay;
            }
        }
        int16_t sample = (int16_t)(total * AMPLITUDE);
        stereo[i * 2] = sample;stereo[i * 2 + 1] = sample;
    }
}
