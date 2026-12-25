# The `.cvc` cartridge file

One file holds everything the emulator needs to run a Cassette Vision cartridge: the program, the
patterns, which patterns are bent, how the cartridge wires the console's controls to the chip, and
any behaviour that differs between chips. The emulator keeps no tables of its own, keyed by
checksum, and needs no side files. The same file runs on the board (from the SD card) and on the
PC.

`source/scripts/cvcart.py` builds and shows these files (`build`, `dump`, `check`), and the
assembler (`source/tools/cvasm`) writes them. `make carts` in the top directory builds
`disks/carts/*.cvc` from the dumps and `source/carts/*.json` (`roms.md`).

All numbers are little-endian.

## Layout

A 16-byte header, then chunks.

| Offset | Size | Contents |
|---|---|---|
| 0 | 6 | `CVCART` |
| 6 | 1 | format version, 1 |
| 7 | 1 | 0 |
| 8 | 2 | number of chunks |
| 10 | 6 | 0 |

Each chunk is a 4-character tag, a 32-bit length, then that many bytes of data, then one 0 byte
if the length is odd. A reader skips chunks it doesn't know, so the format can grow without a new
version. Each tag appears at most once.

## Chunks

### `INFO` (required)

UTF-8 text, one `key=value` per line. Keys:

| Key | Meaning |
|---|---|
| `title` | The game's name, as the cart menu shows it |
| `chip` | `777`, `778`, `774` or `homebrew` |
| `part` | The mask part number, for example `uPD777C-005` |
| `year` | Year of release |
| `crc` | CRC32 (as 8 hex digits) of the `PROG` data followed by the `PATT` data |
| `author` | For homebrew |
| `source` | Where the data came from |

Only `title` is needed. Unknown keys are ignored.

### `PROG` (required)

The program ROM: 0x780 words (3840 bytes), 16 bits each, the low 12 bits used. The index is the
linear ROM address, page × 128 + offset (0x000–0x77F; there is no page 15). Each page's 7Fh slot,
which the program counter never reaches, is 0.

### `PATT` (required)

The pattern ROM: 128 patterns × 8 rows, one byte a row, 1024 bytes. Pattern `p` row `r` is at
`p × 8 + r`.

- Rows 1–7 are the seven rows read out of the chip (row 1 = the first row of MAME's `pat` data).
  Row 0 is never read out of a real chip; it is kept, as 0, so that the question in
  `development/hardware.md` §8 can be settled without changing the format.
- 7×7 patterns (00h–6Fh) use bits 6–0, bit 6 being the leftmost dot. 8×7 patterns (70h–7Fh) use
  bits 7–0, bit 7 leftmost.
- Patterns `?7h` and `?Fh` don't exist, and are all 0.

### `BENT` (required)

16 bytes, a bitmap of the patterns the chip's mask treats as bent: pattern `p` is bit `p & 7` of
byte `p >> 3`. Even patterns slant one way and odd ones the other (`development/hardware.md` §4.4).

### `XREP` (optional)

4 bytes: the column at which an X-repeat pattern (70h–7Fh) stops, for pattern bits 1–0 = 0, 1, 2
and 3, in the emulator's 0–90 column numbering. The defaults are 69, 77, 85 and 91 (PD777's
values; the Design Note's 64, 72, 80 and 88 are in its own frame).

### `KEYS` (required)

16 bytes: how the cartridge wires the console's control matrix (`development/hardware.md` §6.3) to the chip.

| Offset | Size | Contents |
|---|---|---|
| 0 | 5 | For console lines A8, A9, A10, A11, A12: the strobe that drives it, 1–4 for S1–S4, 0 for none |
| 5 | 7 | For console lines B9, B10, B11, B12, B13, B14, B15: the key input it goes to, 1–7 for K1–K7, 0 for none |
| 12 | 1 | Front-end flags, below |
| 13 | 3 | 0 |

The console's matrix, the same on every console, is

| | B15 | B14 | B13 | B12 | B11 | B10 | B9 |
|---|---|---|---|---|---|---|---|
| A8 | Start | Lever 1 left | Lever 1 right | Select | Aux | | |
| A9 | | Lever 2 left | Lever 2 right | | | | |
| A10 | | | | | | Push 4 | Push 3 |
| A11 | | | | | | Push 2 | Push 1 |
| A12 | Slide 1 | Slide 2 | Slide 3 | Slide 4 | Slide 5 | | |

When the program reads the keys (`k=>M` with KIE = 1), each console line A*n* whose strobe is
active (its STB bit is 0) contributes the key inputs of the controls held down in its row.

The front-end flags say how a joystick or the arrow keys should drive the game. They change
nothing in the machine.

| Bits | Meaning |
|---|---|
| 1–0 | The d-pad: 0, left/right are lever 1; 1, left/right are lever 1, up is Push 1 + Push 3 and down is Push 2 + Push 4; 2, left/right are Push 1/Push 2 and up/down are Push 3/Push 4 |
| 2 | The game uses the slide switch |
| 3 | The game uses the light gun |

### `PADL` (optional)

4 bytes, for the chip's paddle inputs PD1–PD4: which of the console's dials drives it. 0 none,
1 upper left (B2), 2 lower left (B3), 3 lower right (B4), 4 upper right (B5). If the chunk is
missing, no paddles are used.

### `QURK` (optional)

A 32-bit set of flags, for behaviour that differs between the documented chip and what the games
need (`development/hardware.md` §3.4). If the chunk is missing, all are 0, which is the Design Note's chip.

| Bit | Name | Meaning when set |
|---|---|---|
| 0 | `HK_NOSKIP` | `H+k=>H` (4C0–4FF) never skips. PD777 does this for every game, for Battle Vader's score. |
| 1 | `MA1_LSB` | `M=A1` with the "not equal" sense and n = 0 (2A8) ignores bit 0. PD777 does this, so that the Y-repeat search finds PRIO = 1 sprites. |
| 2 | `A2A1_MOVE` | `A2-A1=>A1` (34C–34F) loads A1 from A2 and never skips. PD777 does this, for Battle Vader's and Pakpak Monster's collision tests. |
| 3 | `ADD_SKIP` | The register adds the Design Note marks CAJ (324, 334, 364, 374, 3E4, 3F4 forms) skip on carry. Neither PD777 nor MAME does. |
| 4 | `HA_7BIT` | `H=A1`, `H-A1` (2C8–2CF, 2E8–2EF, 2CC, 2EC) compare H with all 7 bits of A1, not the low 5. PD777 does this. |

The commercial games are built with bits 0, 1, 2 and 4 set, which is how PD777 runs them.

### `NOTE` (optional)

UTF-8 text: how to play, shown by the cart menu.

## Checking a file

`cvcart.py check <file>` reads every chunk, checks the sizes and the `crc` in `INFO`, and prints
what it finds.
