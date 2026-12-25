; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      hello.asm
;       Purpose :   A first Cassette Vision program : a ship, an alien, a beep
;       Date :      19th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       cvasm hello.asm  ->  hello.cvc       (documents/programming.md explains it all)
;
;       Lever 1 moves the ship, PUSH 1 beeps, and the alien goes to and fro on its own.
;
;       RAM : groups $00-$18 are sprites (4 bytes each : Y*2+PRIO, X, pattern, y'/RGB/ySUB).
;       This uses sprites 0-2 and these groups for its own variables :
;
;           $19:0   the row being drawn, as 2 * row + 1
;           $1A:0   keys read from strobe S1 (START, lever 1)
;           $1B:0   the alien's direction (0 right, 1 left)
;           $1C:0   keys read from strobe S2 (PUSH 1, 2)
;           $1D:0   the beep's timer, in frames
;
; *******************************************************************************************
; *******************************************************************************************

        TITLE   "Hello Cassette Vision"
        INFO    author,"Paul Robson and claude.ai"
        INFO    year,"2026"
        NOTE    "Lever 1 moves the ship. PUSH 1 beeps."
        NOTE    "A sample program : source/samples/hello."

        KEY_MAP A8=>S1                              ; START, SELECT, lever 1 on strobe S1
        KEY_MAP A11=>S2                             ; PUSH 1, 2 on strobe S2

SPRITES = 3                                         ; Sprites drawn (0 to SPRITES-1)
SHIP_Y  = 50
GROUND_Y = 56                                       ; (At most 56 : see the row test.)

; *******************************************************************************************
;
;                                         Start up
;
; *******************************************************************************************

        ORG     $000
        NOP                                         ; (Address 0 is not run.)
        $1=>D, $0=>G, $0=>K, $0=>S, $0=>A11         ; Display on, keys off
        $01=>A1                                     ; Both sound channels silent
        A1=>FLS, $0=>L
        A1=>FRS, $1=>L
        $09=>A1                                     ; Background : BLACK/PRIO 1, blue
        A1=>MODE, $2=>L
;
;       Clear all the RAM : H counts down from $1F, A=>MA clears each group.
;
        $00=>A1
        $00=>A2
        $00=>A3
        $00=>A4
        $1F=>L,H
ClearLoop:
        A=>MA
    BOJ H-$01=>H
        JP      ClearLoop
;
;       The sprites : A1-A4 are a group's 4 bytes, A=>MA writes them to group H.
;
        SHIP_Y*2=>A1                                ; Sprite 0 : the ship, green
        $30=>A2
        $00=>A3
        $04=>A4
        $00=>L,H
        A=>MA
        $14=>A1                                     ; Sprite 1 : the alien, bent, red
        $28=>A2
        $10=>A3
        $08=>A4
        $01=>L,H
        A=>MA
        GROUND_Y*2=>A1                              ; Sprite 2 : the ground, an 8x7 pattern
        $10=>A2                                     ; repeated across, white
        $73=>A3
        $0E=>A4
        $02=>L,H
        A=>MA

; *******************************************************************************************
;
;                                       The frame loop
;
; *******************************************************************************************
;
;       J VBLK skips the next instruction in vertical blank. So this waits for blank, does
;       the game's work in it (24 lines, 2184 cycles), and waits for it to end.
;
Frame:
    J   VBLK
        JP      Frame
        JS      GameLogic
WaitDisplay:
    J   VBLK
        JP      Display
        JP      WaitDisplay
;
;       Each row of 4 lines : every sprite that is on the row (Y <= row < Y+7) is sent to
;       the line buffer with H=>NRM. The renderer takes the sprite's pattern row from
;       row - Y. Then it waits for the next row : out of the 4H blank, and into it again.
;
Display:
        $19=>L,H
        $01=>M                                      ; Row 0, as 2 * 0 + 1
RowLoop:
        $19=>L,H
        M=>A1, $0=>L                                ; A1 = 2 * row + 1
    CAJ M+$02=>M, $0=>L                             ; The next row
        NOP
        SPRITES-1=>L,H                              ; H : each sprite, the last first
SpriteLoop:
    BOJ/ M-A1, $0=>L                                ; Skip if 2Y >= 2row+1 : Y > row
        JP      LowerOK
        JP      NextSprite                          ; Not reached yet
LowerOK:
    CAJ M+$0E=>M, $0=>L                             ; 2Y + 14 (no carry, as Y <= 56)
        NOP
    BOJ M-A1, $0=>L                                 ; Skip if 2Y+14 < 2row+1 : row >= Y+7
        JP      Visible
    BOJ M-$0E=>M, $0=>L                             ; Past it : Y back, next
        JP      NextSprite
Visible:
    BOJ M-$0E=>M, $0=>L                             ; Y back (it never borrows),
        H=>NRM                                      ; then it is drawn on this row.
NextSprite:
    BOJ H-$01=>H                                    ; Skips when H was 0 : all done
        JP      SpriteLoop
Wait4HOut:
    J   4H BLK
        JP      Wait4HIn
        JP      Wait4HOut
Wait4HIn:
    J   4H BLK
        JP      Wait4HIn
    J   VBLK                                        ; Still showing : the next row,
        JP      RowLoop
        JP      Frame                               ; else the frame is over.

; *******************************************************************************************
;
;                                 The game (in vertical blank)
;
; *******************************************************************************************

        ORG     $080
;
;       Keys : n=>STB shifts a bit into the strobes, so 1 1 1 0 leaves S1 low (on), and
;       with K = 1, k=>M stores the K inputs (KIN) instead of k. Lever 1 left is K2, right
;       is K3 (A8's B14, B13) ; PUSH 1 is K7 (A11's B9).
;
GameLogic:
        $1=>STB
        $1=>STB
        $1=>STB
        $0=>STB                                     ; S1 on
        $1=>D, $0=>G, $1=>K, $0=>S, $0=>A11
        $1A=>L,H
        $00=>M                                      ; M = KIN
        $1=>STB
        $1=>STB
        $0=>STB
        $1=>STB                                     ; S2 on
        $1C=>L,H
        $00=>M
        $1=>D, $0=>G, $0=>K, $0=>S, $0=>A11
        $1A=>L,H
        $02=>A1
    EQJ M&A1, $0=>L                                 ; Skip if lever 1 is not left
        JS      MoveLeft
        $1A=>L,H
        $04=>A1
    EQJ M&A1, $0=>L                                 ; Skip if lever 1 is not right
        JS      MoveRight
        $1C=>L,H
        $40=>A1
    EQJ M&A1, $0=>L                                 ; Skip if PUSH 1 is not down
        JS      Beep
        JS      SoundTick
        JP      MoveAlien                           ; (It returns from the game.)

MoveLeft:
        $20=>L,H                                    ; The ship's X
    BOJ M-$12                                       ; Skip if X < 18 : at the edge
        JP      MoveLeftDo
        SRE
MoveLeftDo:
    BOJ M-$01=>M, $1=>L
        NOP
        SRE

MoveRight:
        $20=>L,H
    BOJ M-$52                                       ; Skip if X < 82 : room to move
        SRE
    CAJ M+$01=>M, $1=>L
        NOP
        SRE

Beep:
        $1D=>L,H
        $0A=>M                                      ; 10 frames
        $10=>A1                                     ; 15734 / 15 = 1049Hz
        A1=>FLS, $0=>L
        SRE

SoundTick:
        $1D=>L,H
    BOJ M-$01                                       ; Skip if the timer is 0
        JP      SoundCount
        SRE
SoundCount:
    BOJ M-$01=>M, $0=>L
        NOP
    BOJ M-$01                                       ; Skip if it has reached 0
        SRE
        $01=>A1
        A1=>FLS, $0=>L                              ; Silence
        SRE

MoveAlien:
        $1B=>L,H
    BOJ M-$01                                       ; Skip if going right
        JP      AlienLeft
        $21=>L,H                                    ; The alien's X
    BOJ M-$50                                       ; Skip if X < 80 : keep going
        JP      TurnLeft
    CAJ M+$01=>M, $1=>L
        NOP
        SRE
TurnLeft:
        $1B=>L,H
        $01=>M
        SRE
AlienLeft:
        $21=>L,H
    BOJ M-$12                                       ; Skip if X < 18 : turn round
        JP      AlienLeftDo
        $1B=>L,H
        $00=>M
        SRE
AlienLeftDo:
    BOJ M-$01=>M, $1=>L
        NOP
        SRE

; *******************************************************************************************
;
;                                         Patterns
;
; *******************************************************************************************
;
;       7x7 patterns are $00-$6F, 8x7 $70-$7F (repeated across the screen) ; $x7 and $xF
;       are never shown. Bent patterns slant a quarter dot a line.
;
        PATTERN $00                                 ; The ship
        ROW     "...X..."
        ROW     "...X..."
        ROW     "..XXX.."
        ROW     ".XXXXX."
        ROW     "XXXXXXX"
        ROW     "XX.X.XX"
        ROW     "X.....X"

        PATTERN $10                                 ; The alien
        ROW     "..XXX.."
        ROW     ".XXXXX."
        ROW     "XX.X.XX"
        ROW     "XXXXXXX"
        ROW     ".X.X.X."
        ROW     "X.....X"
        ROW     ".X...X."
        BENT    $10

        PATTERN $73                                 ; The ground
        ROW     "XXXXXXXX"
        ROW     "X.X.X.X."
        ROW     ".X.X.X.X"
        ROW     "XXXXXXXX"
        ROW     "........"
        ROW     "........"
        ROW     "........"
