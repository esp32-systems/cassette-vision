# Programming the Cassette Vision

How to write a program for this emulator, with `cvasm`. The µPD777 is an odd chip. It has no
frame buffer, and its program counter is a shift register. This guide covers what you need to
make it draw, read keys and make sounds. `source/samples/hello/hello.asm` is a complete
example; read it alongside this guide.

The hardware detail behind all of this is in `development/hardware.md`, and the cartridge file format is in
`cartformat.md`.

## 1. The tools

```sh
make tools                                   # into build/tools
build/tools/cvasm game.asm                           # -> game.cvc   (-l listing, -b game.bin777)
build/tools/cvrun game.cvc -f 300 -k start@60-65 -s shot.ppm      # run headless, screenshot
build/cassvision -cart game.cvc              # run it (make -C source/cassvision emulator first)
build/tools/cvdis disks/carts/galaxian.cvc -a              # read a real game
python3 source/scripts/cvpattern.py toasm sheet.png patterns.inc    # draw your patterns
```

- `cvrun` options:
  - `-k key@from-to` holds a control from one field to another. The keys are `start select aux
    l1l l1r l2l l2r p1-p4 s1-s5 gun`.
  - `-t from-to` traces every instruction in that range of fields.
  - `-w out.wav` records the sound.
  - `-S prefix` takes a screenshot of every frame.
- On the board, copy the `.cvc` file to the SD card, or send it there and start it with
  `python3 source/scripts/control.py play game.cvc`.

## 2. The machine

| | |
|---|---|
| Program | 2K × 12-bit words: 16 pages of 128 words, using addresses $000–$77F |
| RAM | 128 × 7-bit bytes, addressed by H (5 bits, a group of 4) and L (2 bits) |
| Registers | A1–A4 (7 bits), H, L, X4 / L' (a second H and L), a 3-deep return stack |
| Speed | 1.43 MHz, one instruction per cycle; 91 cycles per scan line, about 23,900 per field (60 Hz) |
| Screen | 60 rows of 4 lines, 75 visible dots across (dots 16–90) |

**M** is the RAM byte `[H*4 + L]`. Most instructions work on M, A1, A2 or H. Many also set L
as they finish (`…, $n=>L`), so that the next instruction uses the next byte of the group.

### The program counter

The low 7 bits of the PC are a shift register (an LFSR), not a counter. After address `a`,
the next address is

```
((a << 1) | (1 ^ a5 ^ a6)) & $7F,  in the same page
```

This gives the sequence 00, 01, 03, 07, 0F, 1F, 3F, 7E, 7D, …, which reaches all 127 offsets
except $7F and then wraps back round to $00.

cvasm places your code in this order, so you write ordinary sequential source. Consequences:

- **A page holds 127 words.** Running past the end wraps to the page's start. cvasm reports a
  clash if code is written twice to the same address.
- **Use `ORG` to start each page** ($000, $080, $100, …), and jump between pages. Nothing runs
  from one page into the next.
- **Address 0 is not run.** Start with `NOP`.
- **`JP` keeps A11**, the half of the ROM, so a `JP` can only reach the same 1K half. **`JS`
  can only call $000–$3FF**, and it clears A11. To move to the other half, use `$1=>A11`, or
  `JPM` (a jump through a table, selected by M).
- **The stack is 3 deep.** A fourth `JS` loses the oldest return address.

### Skips, not branches

There are no conditional jumps. Every test instead **skips the next instruction**. The *judge*
written before an instruction tells you when it skips:

| Judge | Skips when |
|---|---|
| `J` | the condition holds (`J VBLK`, `J 4H BLK`, `J PD1`…) |
| `J/` | the opposite |
| `CAJ` | an addition carries |
| `BOJ` / `BOJ/` | a subtraction or comparison borrows (a < b) / does not |
| `EQJ` / `EQJ/` | `&` is zero, or `=` is equal / the opposite |

The usual pattern is a test followed by a `JP`:

```
    BOJ M-$12               ; skip if M < 18
        JP      NotAtEdge   ; M >= 18
        SRE                 ; M < 18
```

An instruction that *can* skip (for example `CAJ M+$02=>M`) skips the next instruction whenever
it carries. If you don't care about the carry, put a `NOP` after it.

## 3. The display

### Sprites

Everything on screen is a sprite. Groups $00–$18 of RAM (25 sprites) hold them, 4 bytes each:

| Byte | Bits | |
|---|---|---|
| 0 | `YYYYYYP` | Y (the row, 0–59) × 2, plus PRIO in bit 0 |
| 1 | `XXXXXXX` | X, in dots. 16 is the left edge of the screen; 7×7 patterns go up to 90 |
| 2 | `NNNNNNN` | the pattern, $00–$7F |
| 3 | `-yyyRGBs` | y' (the first pattern row) in bits 6–4, colour R G B in bits 3–1, ySUB in bit 0 |

- **Patterns $00–$6F are 7×7.** Patterns $70–$7F are 8 wide, start one dot further left, and
  **repeat across** to dot 69, 77, 85 or 91 (chosen by the pattern's low 2 bits). Use them for
  floors and walls.
- **Patterns $x7 and $xF are never shown**, so you can hide a sprite by giving it one of those.
- Each pattern has rows 1–7. Draw them with `PATTERN $nn` followed by seven `ROW "X.X...."`
  lines, or draw them on a PNG sheet and convert it with `cvpattern.py`.
- **Colour:** RGB 000 is transparent, and the rest are 7 colours. Sprites with PRIO 1 are
  drawn over sprites with PRIO 0, and PRIO 1 with RGB 000 is black.
- **Up to 5 sprites can overlap** at one dot, and **up to 12 can be on one row**. If you send
  more than 12, the first ones sent are lost.
- **Bent patterns** (`BENT $nn`, …) are drawn slanted, moving a quarter dot per scan line.
  Even-numbered patterns slant one way and odd-numbered ones the other. They give smooth
  diagonals, as in the trees and diamonds of the real games.

### Drawing a frame

There is no frame buffer. **During every row**, the program sends each sprite that appears on
that row to the line buffer with `H=>NRM`, which uses the sprite group H. The renderer draws
pattern row `y' + (row − Y)` (counting `row − Y` only when the row is below Y), so if a sprite
is sent on 7 rows in a row, from row Y on, its whole pattern is drawn.

The frame loop from `hello.asm`:

```
Frame:
    J   VBLK                ; wait for vertical blank
        JP      Frame
        JS      GameLogic   ; the game's work, in the blank (about 2,000 cycles)
WaitDisplay:
    J   VBLK                ; wait for the blank to end
        JP      Display
        JP      WaitDisplay
Display:                    ; for each row : H=>NRM each sprite on it, then
    ...                     ; wait out of 4H BLK and back into it (the next row)
    J   VBLK
        JP      RowLoop     ; still showing : the next row
        JP      Frame
```

- **A row lasts 364 cycles**, so whatever you do on a row has to fit in that.
- `J 4H BLK` is true on the first scan line of each row (91 cycles). To move on exactly one
  row, wait for it to become false, then true again.
- **A frame is only shown if the program ran `J VBLK` during it.** Otherwise the last frame
  stays on screen. `J VBLK` also clears every sprite's ySUB bit.

### The background: MODE

Write the background with `A1=>MODE, $2=>L` (or from A2 or M). Its bits are:

| Bit | |
|---|---|
| 6 | REV: notes written to FLS/FRS die away (reverb) |
| 5 | BRIGHTNESS |
| 4 | HUE: light or deep |
| 3 | BLACK/PRIO: 1 gives black for RGB 000; 0 gives a blue-cyan |
| 2–0 | RGB |

For example, $08 is black, $09 dark blue, and $00 sky blue. MODE can be changed between rows,
and each row uses the MODE it ends with.

## 4. Keys

The console's controls form a matrix. A cartridge connects the matrix's A lines to the chip's
strobes S1–S4, and its B lines to the chip's inputs K1–K7. Say how your cartridge is wired
with `KEY_MAP`:

```
        KEY_MAP A8=>S1      ; START, SELECT, AUX and lever 1 on strobe 1
        KEY_MAP A9=>S1      ; lever 2
        KEY_MAP A11=>S2     ; PUSH 1, 2
        KEY_MAP A10=>S2     ; PUSH 3, 4
        KEY_MAP A12=>S3     ; the COURSE slide switch
```

With the default B wiring (B9 → K7 … B15 → K1), the K bits you read are:

| Line | K1 ($01) | K2 ($02) | K3 ($04) | K4 ($08) | K5 ($10) | K6 ($20) | K7 ($40) |
|---|---|---|---|---|---|---|---|
| A8 | START | lever 1 left | lever 1 right | SELECT | AUX | | |
| A9 | | lever 2 left | lever 2 right | | | | |
| A10 | | | | | | PUSH 4 | PUSH 3 |
| A11 | | | | | | PUSH 2 | PUSH 1 |
| A12 | COURSE 1 | 2 | 3 | 4 | 5 | | |

To read the keys:

1. Shift a strobe pattern into STB with four `$n=>STB`. The last bit shifted is S1, and **0
   selects the strobe**: `1 1 1 0` selects S1, and `1 1 0 1` selects S2.
2. Turn key input on with `$1=>D, $0=>G, $1=>K, $0=>S, $0=>A11`.
3. Any `k=>M` now stores the K bits instead of k.
4. Turn key input off again, and test the bits with `EQJ M&A1`.

Also set `DPAD`, `SLIDE`, `GUN` and `PADDLE` so that the front end maps the PC's controls
sensibly (see §6).

**Paddles:** `J PDn` stores paddle n's value (0–125) in M. **The light gun:** `J GPL` stores 2
in M if the trigger has been pulled since the last `GPL`, and skips if the gun is pointing at a
sprite.

## 5. Sound

There are two square-wave channels:

- **FLS** is set with `A1=>FLS, $0=>L`.
- **FRS** is set with `A1=>FRS, $1=>L`, and is quieter.

A value N plays **15734 / (N − 1) Hz**, and 0 or 1 is silence. With MODE's REV bit set, each
note written fades away by itself.

| N | Hz | | N | Hz |
|---|---|---|---|---|
| $08 | 2248 | | $20 | 508 |
| $10 | 1049 | | $40 | 250 |
| $15 | 787 | | $7F | 125 |

## 6. cvasm

cvasm uses the syntax of asm777 (from PD777supplement): one instruction per line, with the
judge first, and numbers written as `$hex`. A label is `name:` at the start of a line, and a
comment starts with `;`. A line that is just `$hhh` emits that word. cvasm adds:

| Directive | |
|---|---|
| `name EQU expr` / `name = expr` | a constant. Expressions use `+ - * / & |` (worked left to right) and `( )`; numbers are `$hex`, decimal or `%binary`; `*` as a value is the current address |
| `ORG addr` / `ALIGN` | where code goes / move to the next page |
| `INCLUDE "file"` | another source file |
| `WORD expr` | a word |
| `TITLE "…"` / `INFO key,"…"` / `NOTE "…"` | the cartridge's title, other information (`author`, `year`…) and the help shown in the menu (one line each) |
| `KEY_MAP A8=>S1` / `KEY_MAP B9=>K7` | the wiring (asm777's `B9=>$40` works too) |
| `DPAD n` | how the gamepad works: 0 = levers, 1 = levers plus up/down as PUSH 1+3 / 2+4, 2 = d-pad as PUSH 1–4 |
| `SLIDE` / `GUN` / `PADDLE PD1=>n` | the controls used (`n` is the dial, 1–4) |
| `PATTERN n`, `ROW "…"`, `ROW0 "…"`, `BENT n,…` | patterns |
| `XREPEAT a,b,c,d` | where 8-wide patterns stop repeating |
| `QUIRK name` | behave like a particular chip (see `cartformat.md`); a new program needs none |

asm777's macros for indexed RAM are also supported: `A1+$off,$l=>H,L`,
`M[A1+$off,$l]=>A2`, `A2=>M[A1+$off,$l]`, `$k=>M[A2+$off,$l]` and the others.

## 7. Instructions

`k5` is a 5-bit constant, `k2` a 2-bit one, and so on. Where an instruction ends `k2=>L`, L is
set after the operation.

| Code | Instruction | Does |
|---|---|---|
| 000 | `NOP` | nothing |
| 004 | `J GPL` | gun latch to M; skip if fired and on target |
| 008 | `H=>NRM` | sprite H to this row's line buffer |
| 018 | `H<=>X` | swap H with X4, and L with L' |
| 020 / 060 | `SRE` / `SRE+1` | return / return and skip |
| 028 | `k1=>STB` | shift a bit into the strobes |
| 049 | `J 4H BLK` | skip on the first line of each row |
| 04A | `J VBLK` | skip in vertical blank; clears ySUB |
| 04C | `J GPSW/` | gun switch (never skips here) |
| 054 / 058 / 05C | `A=>MA` / `MA=>A` / `MA<=>A` | A1–A4 and RAM group H |
| 030–03C / 070–07C | `J PDn` / `J/ PDn` | paddle n to M |
| 080 | `BOJ M-k7` | skip if M < k |
| 100 / 180 | `CAJ M+k5=>M, k2=>L` / `BOJ M-k5=>M, k2=>L` | add / subtract a constant |
| 2xx | `EQJ[/] a&b`, `EQJ[/] a=b`, `BOJ[/] a-b` (`, k2=>L`) | tests: a is A1, A2, M or H; b is A1 or A2 |
| 300 | `k2=>L` | set L |
| 310 / 340 | `A2=>A1` / `A1=>A2` | copy |
| 31C / 34C | `BOJ A1-A2=>A2` / `BOJ A2-A1=>A1` | subtract, skip on borrow |
| 308 / 348 / 388 | `A1 / A2 / M =>FLS, $0=>L` | sound channel 1 |
| 309 / 349 / 389 | `… =>FRS, $1=>L` | sound channel 2 |
| 30A,B / 34A,B / 38A,B | `… =>MODE, $2 or $3=>L` | MODE |
| 318 / 358 / 398 | `A1 / A2 / M =>RS` | shift right |
| 320–37C | `A1 or A2  & + \| -  A1 or A2 =>A1 or A2` | register arithmetic (`CAJ +`, `BOJ -`) |
| 380 / 390, 38C / 39C, 384 / 394 | `A1=>M`, `M=>A1`, `M<=>A1` (and A2) | |
| 3A0–3BC | `M  & + \| -  A1 or A2 =>M` | + skips on carry, − on borrow |
| 3C0 / 3D0, 3CC / 3DC | `A1=>H`, `H=>A1` (and A2) | |
| 3E0–3FC | `H  & + \| -  A1 or A2 =>H` | 5 bits |
| 400 | `k1=>A11` | the PC's half |
| 402 | `JPM, $0=>L, k1=>A11` | jump to (M & $1F) × 4 + 2 + n |
| 440 | `d=>D, g=>G, k=>K, s=>S, n=>A11` | display, gun, key input, HCL input, half |
| 480 / 4C0 | `BOJ H-k5=>H` / `CAJ H+k5=>H` | |
| 500 | `k7=>M` | (KIN if K = 1, HCL if S = 1) |
| 580 | `k7=>L,H` | L = k >> 5, H = k & $1F |
| 600 / 680 / 700 / 780 | `k7=>A1` … `k7=>A4` | |
| 800 / C00 | `JP addr` / `JS addr` | jump / call |

`build/tools/cvdis -a` on any cartridge shows the exact form of every instruction it contains, and
`source/components/upd777/src/upd777_table.c` is the complete list.

## 8. Checklist when it doesn't work

- **Nothing on screen?** Check that the program runs `J VBLK` every frame, and sends `H=>NRM`
  during the display rows, not during the blank.
- **A sprite shows the wrong rows?** It was sent on rows above its Y, or Y is wrong. Remember
  that byte 0 holds Y × 2.
- **Code goes astray?** Check whether a page is full (127 words), whether a `JP` crosses the
  1K halves, or whether an instruction that can skip (CAJ, BOJ) has no `NOP` after it.
- **Running out of time on a row?** `cvrun -t` shows the raster position (VC:HC) of every
  instruction.
- To debug interactively, run `build/cassvision -debug -cart game.cvc` and use the debugger
  keys: F7 to step, F9 for a breakpoint.
