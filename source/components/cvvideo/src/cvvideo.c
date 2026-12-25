// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvvideo.c
//      Purpose :   The raster, the line buffers and the sprite renderer
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This follows PD777 (github.com/W88DodPECuThLOl/PD777, MIT : CRT.h, GraphCommand.h,
//      GraphCommandBuffer.h, PD777Graphics.cpp), so the two can be compared, with two
//      changes : the background colour is MODE as each row is shown, not at the end of
//      the frame (Monster Mansion changes it mid frame), and bent sprites move a quarter
//      dot a line, as the Design Note describes, on a grid of quarter dots.
//
//      A frame is finished when vertical blank ends. It is only shown if the program ran
//      J VBLK during it and sent some sprites (as PD777, to stop flicker when a game is
//      late) ; otherwise the last frame stays.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "cvvideo_module.h"

static const uint8_t defaultRepeat[4] = { 69,77,85,91 };

/**
 * @brief      Reset the raster, and set the cartridge's patterns.
 *
 * @param      video     The video
 * @param[in]  patterns  128 patterns x 8 rows (PATT : row 0 unused)
 * @param[in]  bent      16 bytes, a bit a pattern (BENT)
 * @param[in]  xRepeat   4 ends of the 8x7 patterns' repeats (XREP), or NULL
 */
void CVVReset(CVVIDEO *video,const uint8_t *patterns,const uint8_t *bent,const uint8_t *xRepeat) {
    memset(video,0,sizeof(*video));
    video->patterns = patterns;video->bent = bent;
    memcpy(video->xRepeat,(xRepeat != NULL) ? xRepeat : defaultRepeat,4);
}

/**
 * @brief      Advance the raster a CPU cycle.
 *
 * @param      video  The video
 *
 * @return     CVV_EVENT_ bits
 */
int CVVStep(CVVIDEO *video) {
    if (++video->hc < CVV_CYCLES_PER_LINE) return 0;
    video->hc = 0;
    int events = 0;
    bool wasBlank = CVVIsVBlank(video);
    int row = (video->vc - CVV_VBLANK_LINES) >> 2;                                  // The row ending, if any, keeps
    if (!wasBlank && (video->vc & 3) == 3 && row < CVV_ROWS) {                      // its MODE.
        video->building.mode[row] = video->mode;
    }
    video->vc++;
    if (video->vc > ((video->field == 0) ? 262 : 263)) {                            // 263 then 264 lines (PD777)
        video->vc = 0;video->field ^= 1;
    }
    if ((video->vc & 3) == 0) events |= CVV_EVENT_4H;
    if (wasBlank && !CVVIsVBlank(video)) {                                          // A frame is finished.
        events |= CVV_EVENT_FIELD;
        bool any = false;
        for (int r = 0;r < CVV_ROWS;r++) any |= video->building.count[r] != 0;
        if (video->vblankCalled && any) {
            video->shown = video->building;
            video->frameCount++;
            events |= CVV_EVENT_FRAME;
        }
        video->vblankCalled = false;
        memset(video->building.count,0,sizeof(video->building.count));
    }
    return events;
}

/**
 * @brief      H=>NRM : add a sprite to the row being sent. A row holds 12 ; after that, the
 *             oldest falls out.
 *
 * @param      video  The video
 * @param[in]  data   The sprite's 4 bytes
 */
void CVVAddSprite(CVVIDEO *video,const uint8_t *data) {
    if (CVVIsVBlank(video)) return;
    int row = (video->vc - CVV_VBLANK_LINES) >> 2;
    if (row >= CVV_ROWS) return;
    CVVCOMMAND *commands = video->building.command[row];
    uint8_t *count = &video->building.count[row];
    if (*count == CVV_ROW_SPRITES) {
        memmove(commands,commands + 1,sizeof(CVVCOMMAND) * (CVV_ROW_SPRITES - 1));
        (*count)--;
    }
    memcpy(commands[*count].data,data,4);
    (*count)++;
}

void CVVSetMode(CVVIDEO *video,uint8_t mode) {
    video->mode = mode & 0x7F;
}

// *******************************************************************************************
//
//                                     Drawing a row
//
// *******************************************************************************************

typedef struct {                                                                    // A sprite, decoded for a row
    bool    prio,bent,wide,hidden;
    int     startX,endX;                                                            // [startX,endX)
    uint8_t pattern,colour,bentType;
    uint8_t rowBits;                                                                // Its pattern row
} SPRITE;

typedef struct {                                                                    // A dot, as PD777's DotInfo
    uint8_t rgb;                                                                    // PRIO:RGB of the sprite drawn
    bool    colourEnable,bentEnable;
    uint8_t bentRising,bentFalling;                                                 // Bent types starting / ending
} DOTINFO;

static void _Decode(CVVIDEO *video,const CVVCOMMAND *c,int row,SPRITE *s) {
    s->prio = c->data[0] & 1;
    int y = c->data[0] >> 1;
    s->pattern = c->data[2] & 0x7F;
    s->hidden = (s->pattern & 7) == 7;                                              // ?7 and ?F : not shown
    s->wide = s->pattern >= 0x70;
    s->startX = c->data[1];s->endX = s->startX + 7;
    if (s->wide) {                                                                  // 8x7 : repeated across
        s->startX--;
        s->endX = video->xRepeat[s->pattern & 3];
    }
    int offset = (((c->data[3] >> 4) & 7) - (c->data[3] & 1)) & 7;                  // y' - ySUB
    if (y < row) offset = offset + (row - y);
    s->rowBits = video->patterns[s->pattern * 8 + 1 + (offset % 7)];
    s->colour = ((c->data[3] >> 1) & 7) | (s->prio << 3);
    s->bent = (video->bent[s->pattern >> 3] >> (s->pattern & 7)) & 1;
    s->bentType = (s->pattern & 1) ? 2 : 1;
}

static inline bool _InBox(const SPRITE *s,int x) {
    return !s->hidden && x >= s->startX && x < s->endX;
}

static inline bool _Dot(const SPRITE *s,int x) {
    if (!_InBox(s,x)) return false;
    if (s->wide) return (s->rowBits & (0x80 >> ((x - s->startX) % 8))) != 0;
    return (s->rowBits & (0x40 >> ((x - s->startX) % 7))) != 0;
}

/**
 * @brief      A layer's dot (PD777's getDotInfo) : the last 5 sprites whose box is over
 *             it, in drawing order, the last one with the dot set giving the colour.
 */
static void _DotInfo(SPRITE *sprites,int count,int prio,int x,DOTINFO *info) {
    int found[CVV_OVERLAP],n = 0,total = 0;
    for (int k = 0;k < count;k++) {                                                 // PRIO 0 in order, PRIO 1
        int i = (prio == 0) ? k : count - 1 - k;                                    // in reverse.
        if (sprites[i].prio != prio || !_InBox(&sprites[i],x)) continue;
        found[total % CVV_OVERLAP] = i;total++;
    }
    n = (total < CVV_OVERLAP) ? total : CVV_OVERLAP;
    int first = (total < CVV_OVERLAP) ? 0 : total % CVV_OVERLAP;
    memset(info,0,sizeof(*info));
    SPRITE *drawn = NULL;
    for (int k = 0;k < n;k++) {
        SPRITE *s = &sprites[found[(first + k) % CVV_OVERLAP]];
        if (!_Dot(s,x)) continue;
        drawn = s;
        if (s->bent) {
            info->bentEnable = true;
            if (x == 0 || !_Dot(s,x - 1)) info->bentRising |= s->bentType;
            if (x == CVV_DOTS - 1 || !_Dot(s,x + 1)) info->bentFalling |= s->bentType;
        }
    }
    info->colourEnable = (drawn != NULL);
    info->rgb = (drawn != NULL) ? drawn->colour : 0;
}

//
//      How far a bent dot moves on each line of the row, in quarter dots : type 1 (even
//      patterns) right as the lines go down, type 2 (odd) left.
//
static const uint8_t bentShift[3][CVV_LINES_PER_ROW] = { { 0,0,0,0 },{ 0,1,2,3 },{ 3,2,1,0 } };

static void _Fill(CVVROWCELLS cells,int line,int from,int to,uint32_t colour) {
    if (from < 0) from = 0;
    if (to > CVV_CELLS) to = CVV_CELLS;
    for (int c = from;c < to;c++) cells[line][c] = colour;
}

/**
 * @brief      Draw a layer's dots (PD777's dotRender, on quarter dots).
 */
static void _DrawLayer(CVVIDEO *video,int row,DOTINFO *dots,uint32_t background,CVVROWCELLS cells) {
    uint8_t bentType = 0,previousType = 0;
    for (int x = 0;x < CVV_DOTS;x++) {
        DOTINFO *d = &dots[x];
        bentType |= d->bentRising;
        uint32_t colour = (d->rgb != 0) ? CVVSpriteColour(d->rgb) : background;
        if (d->bentEnable && bentType == 0) colour = background;                    // Cut off by another bent
        bool previousBent = (x > 0) && dots[x - 1].bentEnable;
        int cell = x * CVV_SUBDOTS;
        if (d->colourEnable) {
            if (d->rgb != 0) video->hit[row][x] = 1;
            if (!previousBent && d->bentEnable && (bentType == 1 || bentType == 2)) {
                for (int l = 0;l < CVV_LINES_PER_ROW;l++) {                         // A bent run starts : late
                    int shift = bentShift[bentType][l];
                    _Fill(cells,l,cell,cell + shift,background);
                    _Fill(cells,l,cell + shift,cell + CVV_SUBDOTS,colour);
                }
            } else {
                for (int l = 0;l < CVV_LINES_PER_ROW;l++) _Fill(cells,l,cell,cell + CVV_SUBDOTS,colour);
            }
        }
        if (previousBent && !d->bentEnable && (previousType == 1 || previousType == 2)) {
            uint32_t last = CVVSpriteColour(dots[x - 1].rgb);                       // A bent run ends : it spills
            for (int l = 0;l < CVV_LINES_PER_ROW;l++) {                             // into this dot.
                _Fill(cells,l,cell,cell + bentShift[previousType][l],last);
            }
        }
        previousType = bentType;
        bentType &= ~d->bentFalling;
    }
}

/**
 * @brief      Draw a row of the shown frame.
 *
 * @param      video  The video
 * @param[in]  row    The row, 0-59
 * @param      cells  Its colours
 */
void CVVRenderRow(CVVIDEO *video,int row,CVVROWCELLS cells) {
    const CVVFRAME *frame = &video->shown;
    uint32_t background = CVVBackgroundColour(frame->mode[row]);
    for (int l = 0;l < CVV_LINES_PER_ROW;l++) _Fill(cells,l,0,CVV_CELLS,background);
    memset(video->hit[row],0,CVV_DOTS);
    int count = frame->count[row];
    if (count == 0) return;
    SPRITE sprites[CVV_ROW_SPRITES];
    for (int i = 0;i < count;i++) _Decode(video,&frame->command[row][i],row,&sprites[i]);
    DOTINFO dots[CVV_DOTS];
    for (int prio = 0;prio < 2;prio++) {
        for (int x = 0;x < CVV_DOTS;x++) _DotInfo(sprites,count,prio,x,&dots[x]);
        _DrawLayer(video,row,dots,background,cells);
    }
}
