# Epoch Cassette Vision — Hardware Reference

Living document. Built up as research and emulator work progresses.

Confidence tags used below:

- **[both]** MAME and PD777 agree, or the fact comes from the chip designer's notes as quoted by both.
- **[PD777]** only from the PD777 emulator (MIT, W88DodPECuThLOl), which runs the commercial games.
- **[MAME]** only from MAME's `upd777` core (BSD-3, flagged *not working*).
- **[guess]** inference, not yet verified.

Sources are listed at the end.

---

## 1. System overview

The Cassette Vision (Epoch, Japan, 1981) is unusual: **the "CPU" lives in the cartridge.**
Each cartridge holds one NEC µPD77x mask-ROM microcontroller that contains:

- the program ROM (game code)
- the pattern ROM (sprite bitmaps)
- 128 × 7-bit data RAM
- the video generator (sprites, background colour, NTSC timing)
- the sound generator (two square-wave channels)

The console itself holds only the power supply, controls, NTSC encoder/RF and audio output.
**There is no BIOS or system ROM**, so an emulator that runs homebrew needs no Epoch code at all.

The chip was designed by Tetsuji Oguchi at NEC. It was first designed for Epoch's unreleased
"Super 10" console and is limited to roughly the 1978 TV Baseball level of hardware.

### Chip variants

| Chip | Used in | Notes |
|---|---|---|
| µPD777C | most games (mask numbers 002–015) | the main part |
| µPD778C | Baseball | variant; differences not yet documented |
| µPD774C | Battle Vader | variant; differences not yet documented |

MAME treats all three the same way, as a µPD777 **[MAME]**.

---

## 2. Clocks and timing

| Item | Value | Source |
|---|---|---|
| Input clock | 3.579545 MHz (NTSC colour burst) | [PD777] |
| CPU clock | 1.431818 MHz (= 3.579545 / 2.5) | [PD777] |
| Instruction timing | **1 instruction per CPU cycle**. Skipped instructions also take one cycle. | [both] |
| Line frequency | 15.734 kHz | [PD777], article |
| Instructions per scanline | **91** (1431818 / 15734 ≈ 91.0) | [PD777] |
| Lines per field | 262 / 263, alternating (interlaced 525) | [PD777] |

MAME guesses 2 MHz for the clock, marked "frequency?" **[MAME]**. PD777's value comes from
colour-burst arithmetic and works with real games. **Use PD777's.**

Because every instruction takes one cycle, the CPU and the video beam are locked together.
Games build sprite lists for each scanline group in real time, racing the beam, so the timing has
to be cycle-exact for anything to display correctly.

### Raster counters (PD777 model)

- Horizontal counter 0–90 (91 positions = 91 instructions). Dots 0–15 are horizontal blank.
- Vertical counter 0–262. Lines 0–23 are vertical blank (`VBLK`).
- Visible area: **60 rows × ~75 columns of "dots"**. Each dot is 4 scanlines tall.
  PD777 draws a 91-wide buffer, including the H-blank columns.
- The "4H" signal is true on every 4th line (`(vcount & 3) == 0`). Each group of 4 scanlines is
  one dot row.

From the Design Note's raster diagram **[DN p.3]**:
- The horizontal counter runs from X = 0 to 90, and H.BLK covers X = 0–15.
- V.BLK is 24H.
- The display area is 238.5H tall. The vertical counter counts half-lines (fH/2), interlaced:
  Y = 0 is at count 47 (odd field) or 48 (even field), and Y = 59 is at 524 or 525.

**Clock generator [DN p.68–72].**
- The on-chip prescaler turns 5 input CLOCKs into 2 instruction cycles, so φ = fsc × 2/5 =
  1.431818 MHz.
- It is a 3-bit polynomial counter cycling 6, 4, 0, 1, 3. Each instruction cycle has four phases:
  φ2, φ3, φ1, φ4.
- The note works out the visible area itself:
  - fsc/fH/2.5 = **91** X positions, of which 16 are H-blank, leaving 75 visible.
  - 525 lines minus 48 of V-blank leaves 477 lines; (525−48)/8 = 60 Y positions.
- "X-75 × Y-60" was chosen so that dots come out square on a 4:3 TV.
- One Y unit = 8 interlaced half-lines, i.e. 4 scanlines per field. That 4-line group is the "4H".
- The note also gives PAL numbers (4.433618 MHz, 625/50) but no PAL Cassette Vision is known.

**Horizontal counter [DN p.55–59].** The truth table and Verilog give:
- X = 0–90. HBLK is X = 0–15, HSYNC X = 2–8, plus equalising-pulse timing.
- `fh2` toggles at mid-line; it drives the vertical counter's count pulse at 2·fH.
- `hc4t` fires every 8 clocks.

**Vertical counter [DN p.60–66].**
- VC[10:1] counts **half-lines** (count pulse 2·fH = 31.468 kHz).

| | field 0 | field 1 |
|---|---|---|
| Counts | 0–524 | 1–525 |
| EQUAL | 0–17 | 1–18 |
| VSYNC | 6–11 | 7–12 |
| VBLANK | 0–47 | 1–48 |
| Display starts at | 48 | 49 |

- So V-blank is 48 half-lines = 24H in each field.
- `_4h_1`…`_4h_4` decode VC2/VC3. They say which of the 4 scanlines inside a Y unit is being drawn.
  - `_4h_1` is the "4H BLK" judge, used by the `4H BLK` skip instruction.
  - All four, combined with φ1–φ4, set the bent-pattern sub-dot shift (§4.4).
- **Test pin CH3 = 1** forces H-blank off and makes VC count every clock. This is test-only.

---

## 3. CPU core (µPD777)

### 3.1 Memory

| Space | Size | Width | Notes |
|---|---|---|---|
| Program ROM | 2048 words (11-bit address) | 12-bit instructions | dumps cover 0x000–0x77F (see §7) |
| Data RAM | 128 bytes (7-bit address) | **7 bits** | address = `H<<2 | L` |
| Pattern ROM | 128 patterns × 7 rows | 7 or 8 bits per row | separate from the CPU |

### 3.2 Registers

| Reg | Width | Purpose |
|---|---|---|
| PC | 11 bits | see §3.3 |
| A1, A2, A3, A4 | 7 bits each | accumulators. A1/A2 are general purpose; A3/A4 are mostly used for 4-byte block moves |
| H | 5 bits | RAM "row" pointer (selects a 4-byte group) |
| L | 2 bits | RAM "column" pointer (byte within the group). **Many instructions also load L as a side effect (`N→L`).** |
| X4, L' | 7 / 2 bits | shadow registers swapped with H/L by `H<=>X` |
| Address stack | 3 × 11 bits | subroutine return addresses; **only 3 deep** |
| SKIP | 1 bit | when set, the next instruction is fetched and discarded (still takes 1 cycle) |
| STB | 4 bits | input strobe shift register |
| DISP, GPE, KIE, SME | 1 bit each | display enable, gun port enable, key input enable, (SME: "HCL" source for `K→M`) |
| MODE | 7 bits | `r b h p R G B`: reverb, brightness, hue, black/prio, background RGB |
| FLS, FRS | 7 bits each | sound channel pitch registers |

**Design Note view [DN p.13–22, p.47–54]:**
- **Program ROM** is physically 128 × 15 pages × 12 bits.
  - Only 127 words per page are reachable: the polynomial counter never produces 7Fh. That gives
    127 × 15 = 1905 words, 22,860 bits.
  - **There is no page 15.** That's why every dump is 0x780 words (0xF00 bytes in MAME's
    big-endian format) and the 7Fh column is always 000.
- **Data RAM** is 32 × 4 × 7 bits = 896 bits, addressed by H[5:1] and L[2:1].
  - H = 00h–18h hold the 25 sprite entries (§4.2).
  - H = 19h–1Fh are general-purpose. Games use them for flags, counters and the score.
  - `VBLK` clears every ySUB bit in a single clock. This is done in hardware by the RAM array,
    not by a loop.
- **Register files:** A1–A4 and X3, X4, X1', A1', which are the registers involved in `H<=>X`.
- **ALU:** 7-bit parallel. Its control lines are SUB, AND, OR and 0→B, and carry is active-low.

`M` in mnemonics means `RAM[H<<2 | L]`. `MA` means the 4-byte group `RAM[H<<2 .. H<<2+3]`,
which `A=>MA`, `MA=>A` and `MA<=>A` move to or from A1–A4.

### 3.3 Program counter — polynomial counter!

The low 7 bits of the PC are **not a binary counter**. They form a 7-bit LFSR **[both]**:

```
next_low7 = ((pc << 1) | (1 ^ bit6(pc) ^ bit5(pc))) & 0x7F
pc        = (pc & 0x780) | next_low7
```

- It cycles through 127 states; 0x7F is never reached from the normal sequence.
- **It never carries into the page bits.** Code runs around within one 128-word page.
  The pages are bits 7–10 (16 pages). Leaving a page requires an explicit jump.
- Bit 10 ("A11" in NEC's 1-based numbering) splits ROM into two halves. Changing it takes
  `N→A11`. `JP` keeps the current half and `JS` forces half 0.
- Reset: PC = 0. Address 0 must be a NOP. PD777 forces `rom[0] = 0`, and MAME starts with
  SKIP = 1 for the same reason.

**Address counter and stack Verilog [DN p.74–77].** These confirm the model above and settle the
stack-edge cases:

```
feedb = ~(pc[6] ^ pc[7])            // 1-based bits, i.e. bits 5,6 0-based
normal : pc[7:2] <= pc[6:1]; pc[1] <= feedb
n->A11 : pc[11] <= opcode[1]; low 7 bits advance as normal
JP     : pc[10:1] <= opcode[10:1]               (A11 kept)
JS     : pc[11] <= 0; pc[10:1] <= opcode[10:1];
         stk1 <= {pc[11:8], pc[6:1], feedb}  (the *next* address); stk2 <= stk1; stk3 <= stk2
SRE    : pc <= stk1; stk1 <= stk2; stk2 <= stk3  (stk3 unchanged)
```

- **Stack overflow:** a 4th `JS` pushes the oldest return address out of stk3, and it is lost.
- **Stack underflow:** stk3 is never cleared, so popping past the bottom keeps returning the
  stk3 value.
- **Reset:** ACL forces a `JS` with the ROM output held at zero. That sets PC = 000 and A11 = 0,
  and fills the stack with 001, the LFSR successor of 000.
- `SRE+1` (return and skip) isn't in this module. It is presumably the same pop followed by a
  skip.

**Consequence for tools:** "sequential" code in the ROM image is stored in LFSR order, not linear
order. An assembler must place instructions at successive LFSR addresses, and a disassembler must
walk them that way. asm777 and PD777's disassembler already do this.

### 3.4 Instruction set (12-bit opcodes)

NEC bit numbering is 1-based (`K[7:1]` = low 7 bits). Mnemonics follow the asm777 assembler, which
follows Oguchi's "µPD777 Instruction Table". In this table, `n` = 2-bit value loaded into L,
`k` = immediate.

| Opcode(s) | Mnemonic (asm777 style) | Operation |
|---|---|---|
| 000 | `NOP` | |
| 004 | `GPL` | skip if gun port latch = 1 (PD777 also writes a status to M) |
| 008 | `H=>NRM` | write H to the line buffer register (queue sprite H for display) |
| 018 | `H<=>X` | swap H↔X4 and L↔L' (also clears X3, X1', A1' according to the docs; meaning unknown) |
| 020 | `SRE` | return from subroutine |
| 028/029 | `n=>STB` | shift STB left by 1 and insert n |
| 030–03C / 070–07C | `PDn J` / `PDn /J` | skip if PD1–4 input = 1 / = 0 (not implemented in MAME; PD777 writes a value to M) |
| 049 | `4H BLK` | skip if in the 4H horizontal blank |
| 04A | `VBLK` | skip if in vertical blank; also clears bit 0 of byte 3 of every sprite entry 0x00–0x18 |
| 04C | `GPSW/` | skip if GP&SW/ input = 1 (unimplemented in both) |
| 054 | `A=>MA` | A1..A4 → M[H][0..3] |
| 058 | `MA=>A` | M[H][0..3] → A1..A4 |
| 05C | `MA<=>A` | exchange |
| 060 | `SRE+1` | return and skip |
| 080–0FF | `M-k` (judge) | skip if M − k borrows |
| 100–17F | `M+k=>M, n=>L` | k is 5 bits, n = bits 5–6. Skip on carry. **MAME has an unresolved hack about when L is loaded here.** |
| 180–1FF | `M-k=>M, n=>L` | skip on borrow |
| 200–2FF | compare/test | `0010 rr i R oo nn`. rr ∈ {A1, A2, M, H}, R ∈ {A1, A2}, oo ∈ {AND = 0, EQ = 2, SUB = 3}, i inverts the condition, n→L. Skip on zero / equal / borrow (or their inverse). oo = 1 is a different group (see below). |
| 300–303 | `n=>L` | |
| 308/348/388 | `A1/A2/M=>FLS, 0=>L` | sound channel L |
| 309/349/389 | `A1/A2/M=>FRS, 1=>L` | sound channel R |
| 30A/30B, 34A/34B, 38A/38B | `A1/A2/M=>MODE, 1n=>L` | |
| 310, 340 | `A2=>A1`, `A1=>A2` (+n→L) | |
| 318, 358, 398 | shift A1 / A2 / M right by 1 (+n→L) | |
| 31C, 34C | `A1-A2=>A2`, `A2-A1=>A1` | skip on borrow |
| 320–37F | ALU A1/A2 with A1/A2 | `0011 0r1R oo nn`. oo: AND, ADD, OR, SUB (SUB skips on borrow) |
| 380/390 | `A1/A2=>M` | |
| 384/394 | `M<=>A1/A2` | |
| 38C/39C | `M=>A1/A2` | |
| 3A0–3BF | ALU M with A1/A2 → M | ADD skips on carry, SUB on borrow |
| 3C0/3D0 | `A1/A2=>H` | |
| 3CC/3DC | `H=>A1/A2` | |
| 3E0–3FF | ALU H with A1/A2 → H | 5-bit |
| 400/401 | `n=>A11` | select ROM half |
| 402/403 | `JPM` | jump to `(M[4:0] << 2) | 0b10 | n` and set A11 = n, L = 0. Jump table via RAM. **Unimplemented in MAME, implemented in PD777.** |
| 440–47F | `d=>D, g=>G, k=>K, s=>S, n=>A11` | set DISP/GPE/KIE/SME and A11 |
| 480–4BF | `H-k=>H` | skip on borrow |
| 4C0–4FF | `H+k=>H` | skip on carry per DN/MAME; **PD777 disables the skip** (see below) |
| 500–57F | `k=>M` | if KIE = 1, store KIN (key input) instead; if SME = 1, store HCL |
| 580–5FF | `k=>L,H` | L = k[6:5], H = k[4:0] |
| 600–7FF | `k=>A1/A2/A3/A4` | |
| 800–BFF | `JP addr` | jump within the current ROM half (A11 kept) |
| C00–FFF | `JS addr` | call: push return address, A11 = 0 |

All arithmetic is 7-bit (5-bit for H). "Borrow" or "carry" means bit 7 (bit 5 for H) is set after
the operation.

The authoritative table is in Oguchi's *777 Design Note* **[DN p.23–31]**, which MAME's source
comments quote line by line. The table above agrees with it, with one discrepancy:

- **Add skip (CAJ).** The DN marks these ADDs as CAJ, "skip on carry":
  - 324/334/364/374: `A1/A2 + A1/A2`
  - 3E4/3F4: `H + A1/A2 → H`

  **Neither MAME nor PD777 skips** on those forms. PD777 even copies the "CAJ" label into its
  comments, but its code leaves the skip out. Since PD777 runs real games, follow it.
- **`H+k=>H` (4C0–4FF).** The DN and MAME both say "skip on carry". PD777 disables that skip with
  a compile-time `#define PATCH_BattleVader_ScoreSpriteSetting 1`.
  - The define applies to **every game**, not only Battle Vader.
  - Its comment says that skipping at Battle Vader `21F 4C1` leaves A1 undefined and garbles the
    score sprites.
  - So the documented behaviour breaks at least one real game. Possible explanations:
    1. µPD774 differs.
    2. H+k doesn't skip on any chip.
    3. Something upstream is mis-modelled.
  - **Open question.** Test each choice against all 11 games.

  So PD777 skips only on `M+k`, `M+A1/A2` and SUB/compare.

---

## 4. Video

### 4.1 Model

There is **no framebuffer and no tilemap**. Everything on screen except the background colour is a
sprite ("object"), and sprites are built line by line:

1. Up to **25 sprite entries** live in RAM groups 0x00–0x18 (4 bytes each = 100 bytes of the 128).
2. During each 4-scanline row, the program executes `H=>NRM` for each sprite that should appear on
   the **next** row. This writes the sprite index into a **line buffer register**.
   - PD777 allows **12 entries per line buffer**.
   - There are two line buffers. They swap at each 4H boundary, so one is displayed while the CPU
     fills the other.
3. The hardware reads each queued sprite's 4 bytes from RAM and draws its pattern row.

**Line buffer details [DN p.85–90].**
- There are two banks, `lba` and `lbb`. Each is 12 stages × 5 bits and stores H[5:1] only, not the
  sprite data.
- The bank that receives `H=>NRM` is chosen by `_4h` (VC4). While one bank is displayed, the other
  is written.
- **Each bank is a shift register.** Every `H=>NRM` shifts the bank by one and puts H at the end.
  - If more than 12 entries are written in one 4H, the oldest ones fall off the far end.
  - The display bank is read by shifting with recirculation, so its contents are preserved.
- The software must write up to 12 entries within 4H. The DN says 360 clocks; 4 × 91 = 364.
- The hardware then fetches each queued sprite's RAM group and pattern row in real time.

So the CPU spends most of every frame waiting on `4H BLK` and pushing `H=>NRM`. With 91 cycles per
line, about 364 instructions per row are available for the game.

The `4H BLK` and `VBLK` instructions clear bit 0 of byte 3 (ySUB) of every sprite. PD777 also does
this at each 4H boundary ("seems to be cleared at 4H").

### 4.2 Sprite entry format (RAM group 0x00–0x18) [both]

```
byte 0:  y y y y y y p     y = Y position (6 bits, dot rows 0–59), p = PRIO
byte 1:  x x x x x x x     X position (dots)
byte 2:  t t t t t t t     pattern number 0x00–0x7F
byte 3:  Y Y Y R G B S     YYY = pattern row offset, RGB = colour, S = ySUB
```

PD777 computes the pattern row as `(YYY − S + (currentRow − y)) mod 7`. That is how
"Y repeat"/scrolling-within-pattern works.

**Design Note confirmation [DN p.73, p.81–82]:**
- Byte 3 is the A4 layout: A4[7:5] = y[3:1], A4[4] = R, A4[3] = G, A4[2] = B, A4[1] = ySUB.
  Coordinates are X[7:1] = 0–90, Y[6:1] = 0–59 and y[3:1] = 0–7.
- **ySUB table:** `y' = (y − ySUB) mod 8`, a 3-bit wrap, so y = 000 with ySUB = 1 gives 111. y'
  goes to the pattern ROM address.
- **Pattern ROM address = {PTN[7:1], y'[3:1]}.**
  - The dump sequence reads only rows y = 1–7 of each pattern. Row 0 is never read, so it
    presumably produces nothing.
  - This needs reconciling with PD777's "mod 7" model before writing the renderer.
- **MODE register [DN p.73]**, 1-based bits:
  - 7 = REV (reverb sound)
  - 6 = BRIGHTNESS (1 = high)
  - 5 = HUE (1 = dense)
  - 4 = BLACK/PRIO (1 = black-and-white enabled)
  - 3 = BG R, 2 = BG G, 1 = BG B

### 4.3 Patterns

| Range | Size | Kind |
|---|---|---|
| 0x00–0x6F | 7×7 | normal; some groups are wired as "bent" per cartridge (§4.4) |
| 0x70–0x7F | 8×7 | **X-repeat**: tiles horizontally from x−1 to a fixed end column chosen by `pattern & 3`: 69, 77, 85 or 91 (PD777 values) |

- Patterns `0x?7` and `0x?F` do not exist and are never drawn. There are 112 real patterns:
  98 7×7 and 14 8×7.
- **Pattern number layout [DN p.7–8]:** P6..P3 (the high 4 bits) select a column 0x0–0xF, and
  P2..P0 select a row 0–6, so pattern = column×8 + row. That is why `0x?7` and `0x?F` don't exist.
  The default allocation for the µPD777C/778C is:
  - columns 0–5 (0x00–0x2F): normal
  - columns 6–C (0x30–0x67): bent
  - column D (0x68–0x6F): Y-repeat
  - column E (0x70–0x77): XY-repeat
  - column F (0x78–0x7F): X-repeat
- **The bent and X-repeat decoders are mask-programmable [DN p.7–8].** The note says the number of
  bent patterns and their ROM addresses can be changed by altering the decoder hardware. Each
  chip can therefore differ, which confirms PD777's per-game bent table. These settings are not in
  the pattern ROM dump.
- **Y-repeat is done in software [DN p.7–8].** The note says the number and addresses of Y-repeat
  patterns are set by software, which also allows patterns that repeat in both X and Y. Its
  flowchart tests `M-68`/`M-78` and jumps. The hardware only has the row offset (`YYY`/ySUB) in
  byte 3.
- **X-repeat [DN p.3, p.7, p.10]:** the start X comes from software; the end X is fixed by
  pattern bits P1..P0, giving **64, 72, 80 or 88**. That is the design note's coordinate frame, and
  PD777 adds an offset to get 69/77/85/91. **Only one X-repeat pattern per scanline** is possible.
  The 8×7 X-repeat source patterns are fixed to the 14 entries in columns E and F.

### 4.4 "Bent" mode

A bent pattern skews each dot by one dot-width over its 4 scanlines, giving diagonal edges. This is
the "300×240 effective resolution" trick. Odd and even pattern numbers bend in opposite
directions **[PD777]**. The DN agrees: PTN[1] picks the slant direction, and overlapping a 60h/61h
pair makes the UFO shape **[DN p.47–50]**.

**How bent works in hardware [DN p.61, p.78–84].**
- Bent patterns go through their own parallel-to-serial registers, `psrabp` and `psrabp01`.
- Their start timing is shifted on each of the 4 scanlines of a 4H group. The shift is set by
  `_4h_1`…`_4h_4` together with clock phases φ1–φ4.
- So each scanline moves by **one clock phase, ¼ dot**. That is where the "4× horizontal
  resolution" comes from.
- An emulator needs a 4× horizontal sub-dot grid (364 sub-dots per line), at least for bent
  sprites.

Some interactions, like a bent sprite overlapping others, are still only
approximated in PD777, according to its "@todo" comments.

### 4.5 Priority and colour

- PRIO = 0 sprites are drawn first, in order 0x00 → 0x18. PRIO = 1 sprites are drawn on top, in
  reverse order 0x18 → 0x00 **[PD777]**.
- PD777 allows **at most 5 overlapping sprites** at the same dot.
- **The DN explains the 5-sprite limit [DN p.78–84].**
  - Pattern rows are loaded in parallel into 11-stage shift registers (7 + 5 − 1). The load uses
    one of 5 delays, a one-hot `dly[4:0]` taken from the sprite's X.
  - So up to 5 sprites can overlap, including several at the same X.
  - There are separate shift registers for PRIO, bent, bent-0/1 and for R, G, B.
  - **Merge rule** (my reading of the Verilog): a newly loaded sprite pixel replaces what is
    already in the register, unless that existing pixel came from a PRIO = 1 sprite. Otherwise the
    old pixel shifts through unchanged.
  - Load order therefore matters. That matches PD777 drawing PRIO = 0 sprites first and PRIO = 1
    sprites last, in reverse.
- **DN sprite colours [DN p.18]**, as additive R G B:
  - 000 black, 001 blue, 010 green, 011 cyan, 100 red, 101 magenta, 110 yellow, 111 white.
  - This is the natural additive order. PD777's table swaps 011 and 101, so check PD777's bit
    naming before copying it.
- Sprite colour = PRIO:RGB (8 colours × 2). RGB = 000 means transparent (background shows).
- Background colour = MODE bits: brightness, hue, black/prio, RGB. 64 combinations, but only about
  16 distinct colours. BG RGB = 000 with p = 0 is a blue-cyan, not black. `p` = 1 gives black or
  white variants.
- The **background colour can be changed mid-frame** by writing MODE (raster effect; Monster
  Mansion uses it).
- **The Design Note has the full colour tables [DN p.1–2, p.5–6].**
  - The background shows when the sprite outputs R, G, B and PRIO are all 0.
  - With BLACK/PRIO = 0, BG RGB 000–111 gives blue-cyan, red, green, yellow, blue, cyan, magenta
    and orange.
  - With BLACK/PRIO = 1, the same RGB values give black, red, green, yellow, blue, cyan, magenta
    and white.
  - HUE selects saturation, light (淡) or deep (濃). BRIGHTNESS selects luminance, bright (明) or
    grey (灰).
  - HUE and BRIGHTNESS also affect sprite colours.
  - Analogue output levels: sync +3.0 V, black +2.6 V, grey +1.9 V, bright +1.5 V. The chroma
    level is set by deep = open, light = 3 kΩ, burst = 1 kΩ, X = GND. The RF encoder is a
    µPC626C.
  - Note that the RGB bit order on these pages doesn't match MAME/PD777's naming (BG "001" is
    blue there). This needs checking against the schematics.
- **Exact RGB palette values are still unknown**, because the hardware outputs analogue luma and
  chroma levels rather than RGB. PD777's tables were tuned by eye and have "@todo" notes.
  MAME uses a placeholder.

### 4.6 Palette from *777 to YUV System Design* [YUV p.2, p.10, p.17–18]

Oguchi built a board that turns the chip's own outputs into component YUV, and recorded the 8
videos in `refs/videos/` with it. This is the best palette source so far.

- **The chip has colour-difference outputs.** Pin 11 R-Y, pin 12 B-Y and pin 10 REF (+1 V) carry
  the sprite/background R, G, B as 0/1/2 V levels:

  | R G B | B-Y | R-Y |
  |---|---|---|
  | 111 | 0 V | +2 V |
  | 110 | 0 V | +1 V |
  | 101 | +2 V | +2 V |
  | 100 | +1 V | +2 V |
  | 011 | +1 V | 0 V |
  | 010 | 0 V | 0 V |
  | 001 | +2 V | +1 V |
  | 000 | +2 V | 0 V |

  Pins 16 and 17 are labelled R(I-3) and G(I-2).
- **Shipped chips:**
  - Objects (sprites) are always **Bright** (video +1.5 V) with **Thick** chroma.
  - The background is always **Gray** (+1.9 V) with Thick chroma.
  - "Thin" chroma was never used for display, only for the colour burst. So shipped chips show at
    most 8 object colours and 8 background colours.
  - White/gray (RGB 111) uses the achroma level.
- **Oguchi's RGB palette.** This is his reconstruction for the YUV board, not a measurement:
  - **Objects:** each channel is 0x00 or 0xFF, so pure red, yellow, green, cyan, blue, magenta,
    white and black.
  - **Background:** each channel is 0x00 or 0xB1 (177), the darker version of the same 8 colours.
  - Thin chroma (unused) would raise the zero channels to 0x7B, giving orange, pale yellow and so on.
  - The DAC behind it: bright = 255, gray = 177, thin offset = 123, from resistors 270/390/560 Ω
    into an op-amp.
  - **Use this as the emulator's default palette.**
- **Open question:** this doesn't explain the DN p.1–2 background names, such as blue-cyan for
  000 and orange for 111 when BLACK/PRIO = 0, or the MODE HUE bit. Check them against the videos.
- **The videos** are 1280×720 recordings of 8 games (all except New Baseball, Monster Block and
  Elevator Panic). They are the reference for colour and for checking the emulator visually.

---

## 5. Sound [PD777]

- Two square-wave channels, FLS and FRS, mixed to mono on the real hardware.
- Each 7-bit register divides the line frequency: **f = 15734 / (N − 1) Hz**, and N = 0 or 1 is
  silence.
- MODE bit 6 (`r`) turns on a "reverberated sound effect". PD777 implements it; details not yet
  studied. The DN calls it MODE[7] in 1-based numbering. It works "in conformity to the REV input"
  pin.
- **The DN sound generator [DN p.91–95]:**
  - Each channel has a 7-bit down-counter, clocked by the vertical counter's count pulse. That
    pulse is half-line rate, 2·fH.
  - When the counter reaches 1, the output toggles and the counter reloads from FLS/FRS.
  - So one half-cycle is N−1 pulses, and **f = 2fH / (2(N−1)) = fH/(N−1) = 15734/(N−1) Hz**. This
    matches PD777.
  - N = 1 forces the output high, which is silence. The game writes `01→M`, then `M→FLS`/`M→FRS`.
  - Reset (ACL) clears both counters.
  - The two square waves are mixed onto the single SOUND pin.
  - The DN's frequency table rows 24h→787 Hz and 3Ch→450 Hz don't fit the formula. They look like
    the values for 15h and 24h. The 02h, 03h, 0Bh and 7Fh rows do fit.
- PD777 plays FRS quieter than FLS (a tuning choice).
- MAME has no sound.

---

## 6. Input

### 6.1 Controls (console)

The console manual names these controls: START, SELECT, **AUX.** (補助ボタン, "used by some
cassettes"; it is the "Option" key on A8/B11), lever switch 1 (L/R), lever switch 2 (L/R), PUSH1–4,
a 5-position COURSE slide, four control dials (the paddles), and a light-gun CONNECTOR.

The Cassette Vision Jr. has one lever, a cross of four PUSH keys, no dials, no COURSE switch and no
gun connector. Its manual says every Cassette Vision cassette works on it **except Big Sports 12 and
New Baseball**. Other sources say "8 of 11". Baseball, which needs COURSE and a dial, is the
disputed case. [Jr manual p.1, p.4]

### 6.2 How the chip reads them [PD777, asm777 docs]

- The console wires the controls into a matrix on cartridge pins **A8–A12** (strobe side) and
  **B9–B15** (return side).
- Each cartridge PCB wires A8–A12 to the chip's **S1–S4** strobe outputs and B9–B15 to **K1–K7** in
  its own way. **The mapping differs per game**, and emulators need a per-game key map.
- The program shifts a strobe pattern into STB with `n=>STB`, sets KIE = 1, and runs `k=>M`, which
  stores KIN (the K1–K7 bits for the active strobes) into M.

Default matrix (from the NekkoRis homebrew source; K1..K7 per strobe line):

```
A08: START  L1L  L1R  SEL  AUX  -    -
A09: -      L2L  L2R  -    -    -    -
A10: -      -    -    -    -    P4   P3
A11: -      -    -    -    -    P2   P1
A12: LL     L    C    R    RR   -    -     (course switch)
```

- `PD1`–`PD4` are skip-on-input instructions, likely paddle/pot comparators **[guess]**.
- `GPL`/`GPSW/` are for the light gun. **Big Sports 12, games 9–12 ("Gun I–IV"), use it**, with the
  separately sold System 10 gun plugged into the console's CONNECTOR. [BS12 leaflet; console manual p.2]

### 6.3 Real wiring per game [YUV p.2, p.21–23]

**Console key matrix:** cartridge pins A8–A12 are the scan outputs and B9–B15 the key inputs.

| Key in | A12 | A11 | A10 | A9 | A8 |
|---|---|---|---|---|---|
| B9 | – | Push 1 | Push 3 | – | – |
| B10 | – | Push 2 | Push 4 | – | – |
| B11 | Slide 5 | – | – | – | Option |
| B12 | Slide 4 | – | – | – | Select |
| B13 | Slide 3 | – | – | Toggle 1 L | Toggle 2 L |
| B14 | Slide 2 | – | – | Toggle 1 R | Toggle 2 R |
| B15 | Slide 1 | – | – | – | Start |

**How each cartridge wires those ports to chip pins.** The paddle columns are B5 = upper right,
B4 = lower right, B3 = lower left, B2 = upper left.

| Game | A12 | A11 | A10 | A9 | A8 | B5 | B4 | B3 | B2 | B9 | B10 | B11 | B12 | B13 | B14 | B15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 777-005 Yosaku | – | S2 | S2 | S1 | S1 | – | – | – | – | K7 | K6 | – | K4 | K3 | K2 | K1 |
| 778 Baseball | S2 | – | S2 | – | S1 | – | PD1 | – | – | K7 | K6 | K5 | K4 | K3 | K2 | K1 |
| 777-007 Galaxian | – | S1 | S1 | S1 | S1 | – | – | – | – | K6 | K6 | K5 | K4 | K3 | K2 | K1 |
| 777(-004) Big Sports 12 | – | – | – | – | S1 | PD4 | PD3 | PD2 | PD1 | – | – | – | K4 | – | – | K1 |
| 774 Battle Vader | – | S2 | S2 | S1 | S1 | – | – | – | – | K7 | K6 | – | K4 | K3 | K2 | K1 |
| 777-008 Pakpak Monster | – | S1 | S2 | – | S1 | – | – | – | – | K2 | K3 | – | K4 | – | – | K1 |
| 777-009 Monster Mansion | – | S2 | S2 | S1 | S1 | – | – | – | – | K7 | K6 | K5 | K4 | K3 | K2 | K1 |
| 777-010 Astro Command | – | S2 | S2 | S1 | S1 | – | – | – | – | K7 | K6 | K5 | K4 | K3 | K2 | K1 |

Notes on the wiring:
- All S and K pins are active-low (S1/, K1/ and so on).
- On Galaxian, B9 and B10 both go to K6, so Push 1 and Push 3 read as the same key.
- **PD1–PD4 are the paddles.** Big Sports 12 uses all four: red and blue players, each with a
  long and a short paddle. Baseball uses only the lower-right paddle, for the outfielders.
  - Oguchi's board reads each paddle as a 50 kΩ pot plus an RC network on the PD pin. So `PDn J`
    probably tests whether an RC timing has elapsed; it's a comparator. **[guess]**
- **Controls per game:**
  - Start is "game start" in every game. Select is "game select" except in Baseball.
  - The slide switch is used only by Baseball, for the pitch curve: 1 left curve (ball zone),
    2 left curve (strike zone), 3 straight, 4 right curve (strike zone), 5 right curve (ball zone).
  - The rest:

  | Game | Toggles | Pushes |
  |---|---|---|
  | Yosaku | move L/R | jump, axe |
  | Galaxian | move | beam |
  | Battle Vader | move | missile |
  | Pakpak Monster | — | Push 1/2 move L/R, Push 3/4 move U/D |
  | Monster Mansion | move L/R | Push 1/3 up/jump, Push 2/4 down |
  | Astro Command | lever left = up, right = down | Push 1/3 missile (2 in flight), Push 2/4 speed up (hold) |
  | Baseball | batting (either direction) | Push 3 slow ball, Push 4 fast ball |
  | New Baseball | left = swing, right = bunt | Push 3 slow, Push 4 fast; COURSE; dial = outfield |
  | Monster Block | — | Push 1–4 = left, right, up, down (move, kick, break) |
  | Elevator Panic | move L/R | any Push = jump |
  | Big Sports 12 | — | four dials = rackets 1–4; gun for games 9–12 |

  The rows added from the English leaflet translations are in `manuals/english/`.

- Baseball (µPD778) has an external **reverberation circuit** (two transistors) driven from the
  REV pin. That is the "reverb" MODE bit.
- The **light gun** goes to GP/ and GP&SW/. Only Big Sports 12, games 9–12, uses it. The YUV table
  above doesn't show the gun pins: that wiring is on the console side, through the CONNECTOR jack.
- **Chip pin-out (42-pin DIP):**
  - 1–6 K1/–K6/, 9 K7/
  - 10 REF, 11 R-Y, 12 B-Y, 13 CHROMA, 14 VIDEO
  - 16 R(I-3), 17 G(I-2), 18 REV, 19 SOUND, 20 AC/ (reset), 21 GND
  - 23 S1/, 24 S2/, 25 S3/, 26 S4/
  - 27 CH4, 28 CH6, 29 CH3, 30 CH2, 31 CH1
  - 32 GP&SW/, 33 GP/, 34–37 PD4–PD1, 41 VDD, 42 CLOCK
  - The rest are NC.
- Oguchi's board makes the 3.579545 MHz clock by dividing a 14.31818 MHz oscillator by 4.

---

## 7. ROM dumps and file formats

### 7.1 MAME software list (`hash/cassvisn_cart.xml`)

Each game has two files:

- `prg`: **0xF00 bytes**, 16-bit **big-endian** words, 0x780 words in **ROM address order**
  (addresses 0x000–0x77F). Each word holds a 12-bit opcode.
  - **Each page's 7Fh slot is 0xFFFF** (unprogrammed). Oguchi's dumps show 000 there, so a
    dump converted with 0 at 7Fh fails the CRC. Write 0xFFFF there to match MAME.
  - 0x780–0x7FF are not in the dump. PD777 fills them with 0 and sets 0x7FF to 0xFFFF.
- `pat`: **0x4D0 bytes**, a raw bitstream, MSB first. Each of the 128 patterns is 7 rows ×
  11 bits = 77 bits, so pattern n starts at bit `77·n`. 7×7 patterns use bits 4–10 of each row;
  8×7 use bits 3–10. That matches how the ROM was read out over 11 data lines.

| MAME name | Title | Year | Chip / mask | prg CRC32 | pat CRC32 |
|---|---|---|---|---|---|
| yosaku | Kikori no Yosaku | 1981 | µPD777C-005 | f917d2f0 | bf085553 |
| baseball | Baseball | 1981 | µPD778C | 34127969 | 603fa141 |
| galaxian | Galaxian | 1981 | µPD777C-007 | 538c13d3 | d343eca4 |
| bigspt12 | Big Sports 12 | 1982 | µPD777C-004 | 030fc0d2 | 7df5eb39 |
| btlvader | Battle Vader | 1982 | µPD774C | 2bbe734f | 5efbc1f4 |
| pakpak | PakPak Monster | 1982 | µPD777C-008 | 254127d5 | e17f5d04 |
| nbasebal | New Baseball | 1982 | µPD777C-002 | 65dae0cb | 434209f8 |
| monstrmn | Monster Mansion | 1982 | µPD777C-009 | e453a00c | 75deffbd |
| astrocmd | Astro Command | 1982 | µPD777C-010 | 2691f5ce | 8b0c00bd |
| monstrbk | Monster Block | 1984 | µPD777C-013 | 81903844 | abf87caa |
| elvpanic | Elevator Panic | 1984 | µPD777C-015 | 709002f2 | 51654eb2 |

**All 11 are in `carts/raw/`, verified against these CRCs and the SHA-1s** (2026-12-19). See
`carts/raw/README.md`. Use these CRCs to verify dumps. PD777 identifies games by a checksum of their own (`romSetup.cpp`,
ID1–ID12) and uses it to select the key map and bent table.

### 7.2 Homebrew formats (PD777supplement)

- **`.bin777`** (asm777 output): header with magic `_CassetteVision_`, version `0001`,
  KeyMapA[8] (A8–A12 → S1–S4), KeyMapB[8] (B9–B15 → K value) and a UTF-8 title. Then pairs of
  little-endian u16 `(address, code)`.
- **`.ptn777`** (ptn777 output, 0x340 bytes): magic `*CassetteVision*`, version `0000`, a bent
  group list (start pattern numbers, 0xFF terminated) at +0x20, then 686 bytes of 7×7 rows
  (`x0123456`) and 98 bytes of 8×7 rows at +0x30.

These formats solve the "per-cart wiring" problem for homebrew by carrying the key map and bent
groups with the game. **Our emulator should accept these formats, plus MAME's.**

### 7.3 Chip test modes and how the dumps were made [DN p.67–68, p.96–108]

The test pins CH1–CH6 select test functions:

| CH2 CH1 | Function |
|---|---|
| 00 | normal |
| 01 | **feed** program code into the CPU through K1/–K7/, GP/ and PD4–PD1 (12 bits) |
| 10 | **dump** program ROM out on those pins |
| 11 | reset the prescaler |

- With CH1 = 1, CH6, CH4 and CH3 select a data RAM dump or a pattern ROM dump on S4/–S1/ and R, G,
  B. "B = CROMA".
- External pattern-ROM *feed* was never implemented. These functions were for LSI testing, not
  for an external ROM emulator, so **real chips cannot run homebrew this way**.
- **Program dump.** Feed `JP xxx`, plus `1→A11` for the upper half. The chip then runs freely
  through all 127 LFSR addresses of the page, putting each word on the pins.
- **Pattern dump.**
  - Feed `NN→A3` (PTN) and `NN→A4` (y in A4[7:5]).
  - Each word comes out serially on R as **11 bits: "000" then bits 7–0, MSB first**. This is
    where MAME's 11-bit-per-row `pat` format comes from.
  - Only rows y = 1–7 are dumped for each PTN 00–7F.
- `PA.txt` and the C++ sources `rom_dump.cpp` and `dump_analysis.cpp` are the actual dump rig.
  They are listed on Oguchi's LSI products page; we have `dump_analysis` in `refs/`.
- **DN p.102–108 reproduces the Astro Command (µPD777-010) program and pattern ROM dumps in full.**
  That is a second independent source to cross-check our PDF→MAME converter.
  - The pattern pages show the actual shapes, including the X-repeat bars at 78h–7Eh.
  - The 7×7 matrix uses bits 6–0. The 8×7 matrix (PTN 70h–7Eh) uses bits 7–0.

### 7.4 Annotated firmware: *777 Flowchart* [FC p.N]

`refs/777 Flowchart.pdf` is 33 pages. Page 1 is a ROM map and pages 2–32 are handwritten
flowcharts, numbered 1/31–31/31.

- **What it is.** Tetsuji Oguchi's original firmware for the **first µPD777**, delivered to Epoch
  in March 1978 for the experimental **SUPER 10** console.
  - The same firmware shipped later as the **µPD777C-004, Big Sports 12**.
  - It uses 1678 of 1905 words (88%): 935 words of subroutines and 743 of main routine.
  - The page 1 ROM map lists every routine by ROM page and size.
- **Almost every flowchart box shows its ROM address and 12-bit opcode.** Spot checks against
  `rom-dumps/Big_Sports_12_Program_ROM_Contents.pdf` all match: 001 440, 003 59F, 007 501, 00F 388,
  03E 481, 07C 85F, 3ED 580, 43C 600, 69C F28 and 6A0 38A.
- **This makes it a commented source listing for one complete commercial game.** It's ideal for
  three things:
  1. Checking a disassembler.
  2. Single-stepping the emulator.
  3. Learning the idioms homebrew needs, such as display loops, `H<=>X` use, VBLK waits and
     `JPM` jump tables.
- **Useful routines:**

  | Routine | Page | What it shows |
  |---|---|---|
  | POWER ON | FC 18/31 | initialisation: clears RAM with `A→MA`, silences both sound channels with `01→M; M→FLS/FRS` |
  | VBLK J | FC 17/31 | the frame wait loop |
  | DSP E | FC 17/31 | display |
  | Y.RP | FC 17/31 | the **software Y-repeat** for patterns 68–6E, 72 and 76, confirming DN p.7–8 |
  | KEY J | FC 18/31 | key scan using `KE`, `M→A1`, comparisons and a `JPM` jump table |
  | MODE writes | FC 4/31, 31/31 | background colour changes via `M→MODE` |

- **Secret code [FC 30/31, "BENT PAT. CH"].** Big Sports 12 has a hidden input sequence. It runs
  `CH SET`, which puts bent-pattern demo sprites on screen: tank, jet plane, car, ship, missile and
  UFO, using patterns 30–3B and 60/61. Oguchi labels each one with its colour.
  - This makes a **good bent-mode test case**.
  - Oguchi's labels pair the M3 (A4) values with "N"/"P" and colour names:

    | M3 | Label |
    |---|---|
    | 08 | N red |
    | 0D | P yellow |
    | 06 | N cyan |
    | 02 | N blue |
    | 0E | N white |
    | 0B | P magenta |
    | 09 | "P red (two colors)" |

  - Decoding M3 as `yyy R G B s`:
    - The colours match **R = bit 3, G = bit 2, B = bit 1** (0-based), which is the additive order
      on DN p.18.
    - **"P" corresponds to bit 0 being set.** The DN calls that bit ySUB, so P/N may be what that
      bit means for bent patterns. Unresolved, see §8.

---

## 8. Known unknowns

- µPD774/µPD778 differences from µPD777.
- Exact palette RGB values.
- Exact bent-mode rendering rules when sprites overlap.
- Behaviour of `M+k=>M, n=>L` (MAME hack: L is only loaded on carry?).
- ~~Stack overflow and underflow~~: answered in §3.3 (overflow drops the oldest entry; underflow
  repeats stk3). The PC can never reach 0x7F through the LFSR. What a `JP` to xx7F does is still
  unknown, since no ROM word exists there.
- CAJ/no-skip for `A+A`, `H+A` and especially `H+k` (§3.4).
- Pattern row 0 vs PD777's mod-7 row model (§4.2).
- What M3 bit 0 (ySUB) means for bent sprites: Oguchi labels it "P" or "N", e.g. "P red (two
  colors)" (§7.4).
- DN background-colour bit order vs the MODE[3:1] = R G B naming (§4.5).
- `H<=>X` side effects on "X3, X1', A1'".
- PD1–PD4, GPL, GPSW/ semantics. SME/HCL.
- Reverb effect implementation; exact sound mixing levels.
- ~~Line buffer capacity~~: 12 per 4H line, confirmed by the DN. There are 25 sprite entries in
  RAM in total.
- Whether H-blank columns 0–15 can display anything.

---

## 9. Sources

- MAME `src/devices/cpu/upd777/upd777.cpp`, `upd777dasm.cpp`, `src/mame/epoch/cassvisn.cpp`,
  `hash/cassvisn_cart.xml` (BSD-3-Clause), https://github.com/mamedev/mame
- PD777 emulator (MIT, 2024): https://github.com/W88DodPECuThLOl/PD777 (core in `source/core/`,
  with libretro and wasm front ends)
- PD777supplement (MIT): https://github.com/W88DodPECuThLOl/PD777supplement (asm777 assembler,
  ptn777 pattern converter, NekkoRis homebrew game)
- Tetsuji Oguchi (chip designer) documents, index page: https://www.oguchi-rd.com/LSI%20products.php
  - *777 Design Note* (instruction table, >10 MB): https://www.oguchi-rd.com/777/777%20Design%20Note.pdf
  - *Anatomy of Cassette Vision*: https://www.oguchi-rd.com/777/Anatomy%20of%20Cassette%20Vision.pdf
  - *777 Flowchart*: https://oura.oguchi-rd.com/777/777%20Flowchart.pdf
  - ROM dump PDFs, for example Battle Vader program ROM:
    https://www.oguchi-rd.com/777/ROM%20Dump/774%20Battle%20Vader/Program%20ROM/Battle%20Vader%20Program%20ROM%20Contents.pdf
  - The owner's copies are in `documents/reference/` (ROM dumps in its `rom-dumps/`), which isn't committed. The Design Note is
    108 pages with no text layer. Pages 1–12 are scanned handwritten notes, mostly in Japanese. The
    rest is typeset English: the instruction table, block diagrams, truth tables, Verilog for
    every block, and the Astro Command dump. **All 108 pages have been read**, and findings are
    tagged **[DN p.N]**.
  - *777 to YUV System Design* (23 pp, has text), read in full and tagged **[YUV p.N]**:
    https://www.oguchi-rd.com/777/777%20to%20YUV/777%20to%20YUV%20System%20Design.pdf.
    The game videos are in the same folder and are copied to its `videos/`.
  - The DN p.108 list of related PDFs includes *777 Logic Schematics*, *Mask Layout*,
    *Die Micrograph* and *777 to YUV System Design*. *777 Flowchart* is there too (§7.4). It is hosted at
    https://oura.oguchi-rd.com/777/777%20Flowchart.pdf.
- Nicole Express, "The Epoch Cassette Vision: Definitely Not a Pong Console in a Trenchcoat" (2024):
  https://nicole.express/2024/cassette-a-nova.html
- Sean Riddle decap: https://seanriddledecap.blogspot.com/2018/01/blog-post.html
- Original Epoch manuals and cassette inlays, Internet Archive item `EpochCassetteVisionManual`:
  https://archive.org/details/EpochCassetteVisionManual. The scans are in `manuals/original/`.
  English translations (Markdown in `manuals/src/`, PDF in `manuals/english/`, rebuilt
  with `manuals/render.py`) cover all 11 game leaflets, the console manual (two printings),
  the Cassette Vision Jr. manual and the System 10 gun manual. Each PDF ends with the original
  scans, their Japanese text replaced with English (`manuals/english/scans/`, made by
  `manuals/overlay.py`; see `manuals/README.md`). The archive item gives no licence
  and the material is © Epoch. The translations are for documentation and preservation.
