# AI status

**Version 1.0 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (25th December 2026).

Read this first. It is for whoever picks the project up.

## What it is

An emulator of Epoch's Cassette Vision (µPD777), for the Olimex ESP32-P4-PC and for the PC with SDL3, with an assembler and other tools for writing new cartridges. Phases 0 to 4 of the plan are done, and most of 6 (`plans.md`). Next is comparing it with PD777 and the videos.

It follows the reference design, `/aux/systems/common/reference.md`.

## Where things are

| | |
| --- | --- |
| `source/cassvision` | The application : options, menu, settings |
| `source/components/upd777`, `cvvideo`, `cvsound`, `cassvision` | The machine, in plain C. The tools use it too |
| `source/components/console` | The machine on the display, with its controls, at the right speed |
| The other components | The X16's |
| `source/tools` | `cvasm`, `cvdis` and `cvrun` |
| `source/carts` | What each game needs beside its ROM |
| `hardware.md` | How the chip and console work, and where that was found |
| `disks/carts` | The 11 games. Committed : the owner decided so, on 25th December 2026 |
| `documents/reference`, and the rest of `disks` | The dumps, manuals, papers and videos. Not committed |

## Working rules

- **The board is shared.** Use it only when the owner says so for that time. `make compile` is always all right.
- Build for the PC and the board, and run `tests.md`, before each commit.
- **Commit at the end of each stage, and push it.** It is https://github.com/esp32-systems/cassette-vision. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- Change a document in the same commit as what it describes. Take things out of `todo.md` when they are done.
- The chip's own names are used for its instructions, as in the Design Note.

## Known traps

- The program counter is a shift register that never leaves its page, so code isn't in the order of its addresses.
- Many instructions set L as well. One that is skipped still takes a cycle.
- Which patterns slant, and how the controls are wired, are in each cartridge, and not in its dump.
- **The gun sees what the last picture drawn had**, so a frame that isn't drawn has to be worked out all the same (`console_machine.c`).
- Address 0 is always a `NOP`, as Baseball's dump has $FFF there.

## History

What follows was written as it was done, on 19th December 2026. Names of files and keys in it are those of the time. "The dumps may go into the public repo" was the owner's decision then, and again on 25th December, for the games.

### Current state (2026-12-19)

#### Phases 1-4 progress (2026-12-19)

- **CPU** (`library/upd777`): one instruction table, `upd777_table.c`, generated from the Design
  Note's table, drives the decoder, the disassembler and cvasm. Quirks are QURK flags. The stack
  is the DN's 3-entry shift model. The unit tests in `upd777/test` (`make -C source/library/upd777/test`)
  pass all 329 checks.
- **Tools** (`source/tools`, `make` puts them in `bin/`):
  - `cvasm` uses asm777's syntax plus directives for every cart chunk. On asm777's demo it gives
    the same 358 words as asm777.
  - `cvdis` disassembles a whole cart to source. All 11 carts disassemble and reassemble
    byte-identical (`make test`).
  - `cvrun` runs a cart headless, with scripted keys, screenshots (PPM), traces and WAV output.
- **Video** (`cvvideo`): PD777's line-buffer renderer on a quarter-dot grid. Background MODE is
  kept per row. The palette is PD777's.
- **Sound** (`cvsound`): two square waves, plus PD777's reverb decay.
- **Machine** (`cassvision`): the key matrix, paddles, gun latch and the `.cvc` reader. Address 0
  is forced to NOP, as in PD777, because Baseball's dump has FFF there.
- **All 11 games boot and draw plausible screens** (cvrun, 10 s after START).
- **Front end** (`apps/cassvision`): a cart menu, controls by d-pad mode, and the µPD777 debugger
  (`upd777/debugger`, F-keys as in the c65).
  - Runtime only: `-cart`, `-fields` and `-shot`.
  - Builds with `make emulator`. `make compile` uses 26% of RAM and 13% of flash.
  - Uploaded to the board 2026-12-19, with the user's go-ahead; not yet seen running there.
- **Still to do:**
  - `control.py` / control part;
  - gun crosshair;
  - checking against PD777 and the videos (Phase 5);
  - the PNG → pattern converter, samples and a programming guide (Phase 6);
  - plan.md and hardware.md §8 updates;
  - `make carts`.

**Phase 0 in progress.**

#### Manuals (2026-12-19, done)
- English translations of all 14 manuals and leaflets are in `documents/manuals/` (moved there
  from `refs/manuals/` at the user's request). See `manuals/README.md`.
- Each PDF in `manuals/english/` ends with the original scans, their Japanese text replaced by
  English (`english/scans/`, 40 images): 11 inlays × 2, console 8 pages, Jr 8 pages (each sideways
  spread cut in half and turned upright), gun 2 sheets.
- Pipeline: `ocrblocks.py` (Tesseract jpn, tessdata_fast) → `ocr/*.json`; hand-written
  `overlay/*.json`; `overlay.py` → `english/scans/`; `render.py` → PDFs. Every scan was checked
  by eye.

#### Phase 0 progress (2026-12-19)
- `plan.md` has been rewritten as a **twin implementation like c65-emulator**: C, SDL3 on the PC
  and the ESP32-P4-PC board, with the `.cvc` composite cart format.
- **Repository:** `git init` done, with **no commits yet** (the user hasn't asked for one).
- **Skeleton:** the c65 skeleton has been copied in:
  - environment, the SDL3 runtime, `bin2c.py`;
  - library parts common, display, usb, keyboard, hid and sound;
  - storage;
  - a `hello` app.

  The C65 parts are removed. The control link and `control.py` come back in Phase 4, rewritten
  for the CV. `cvpc.h` is the umbrella header.
- **Both builds work:** `hello` builds for the PC (`make emulator`) and for the board
  (`make compile`, SUCCESS).
  - The board's `CMakeLists.txt` sets `PROJECT_VER` so that ESP-IDF doesn't run `git describe`,
    which fails while the repository has no commits.
  - The library adds the `upd777/debugger` include only if that directory exists.
- **All 11 ROMs:** they are in `carts/raw/` in MAME format and match the MAME CRC32 and SHA-1.
  - They were extracted by `source/scripts/pd777cpp.py` from the user's "Epoch Cassette Vision
    ROMs and Emulator.zip" (PD777 `rom.cpp` files). The `.exe` files in it were neither run nor
    kept.
  - Finding: MAME's `prg` has 0xFFFF at each page's 7Fh.
  - The `.bent` lists come from the PD777 pack and are **unverified**.
- **Manuals:** none in the zip. The readme points to Gaming Alexandria's article, which has
  high-resolution scans:
  https://www.gamingalexandria.com/wp/2024/02/every-epoch-cassette-vision-game-preserved-and-emulated/
- **Phase 0 next:**
  - `cartformat.md` and `cvcart.py` (build `.cvc` from `carts/raw` plus per-game JSON);
  - per-game JSON with the wiring from `hardware.md` §6.3;
  - PD777 as an oracle.

  The dump-PDF converter matters less now: it is only a cross-check.

#### Done
- Researched the hardware and wrote `hardware.md` (CPU, opcode map, LFSR PC, RAM layout, sprite
  format, video timing, sound, input matrix, ROM formats, game list with CRCs).
- Wrote `plan.md`.
- Read the sources: MAME `upd777` core, driver and software list; PD777 emulator core
  (`PD777.cpp`, `PD777Graphics.cpp`, `GraphCommandBuffer.h`, `CRT.h`, `Registers.h`,
  `romSetup.cpp`); PD777supplement READMEs and NekkoRis source.

#### Blocked / not done
- **2026-12-19: the user supplied the 5 large PDFs.** They're now in `documents/refs/`.
  - Design Note: 108 pp, scanned with no text layer.
  - 777 Schematics: 13 pp, scanned.
  - Anatomy of Cassette Vision: 8 pp.
  - Epoch Cassette Vision Cartridge: 31 pp, has text.
  - µPD777 On-chip ROM Code Dump System Design: 31 pp, has text.
- **All 108 pages of the Design Note have been read** and folded into `hardware.md`, tagged
  [DN p.N]. Main results:
  - Clocks and raster: prescaler, HC/VC truth tables, VC counts half-lines.
  - Address counter and stack Verilog: stack overflow/underflow behaviour, reset.
  - ROM is 127 × 15 pages, no page 15.
  - Line buffer: shift registers, 12 entries.
  - ySUB/y' table, MODE bit map.
  - Bent: ¼-dot shift per scanline via φ1–φ4.
  - The 5-overlap limit and the PRIO merge rule.
  - Sound counter formula, confirmed.
  - Test and dump modes; the 11-bit pattern serial format explains MAME's `pat` layout.
  - A full Astro Command dump on DN p.102–108, for cross-checking.
- **Open issues found:**
  - CAJ skip on A+A, H+A and H+k. PD777 doesn't skip on any of them, against the DN, and turns off
    the H+k skip for every game.
  - Pattern row 0 vs PD777's mod-7 model.
  - Background-colour bit order on DN p.1–2 vs MODE R G B.
  - All are listed in `hardware.md` §8.
- **2026-12-19: the user supplied *777 to YUV System Design* and the 8 game videos.** They are in
  `refs/` and `refs/videos/`. The YUV document has been read and gave `hardware.md`:
  - §4.6: the palette, with objects at 0/FF and the background at 0/B1, plus the chip's R-Y/B-Y
    outputs.
  - §6.3: the authoritative per-game key and paddle wiring, the chip pin-out, and PD1–4 =
    paddles.
- **Not read yet:** Schematics, Anatomy, Cartridge, Dump System Design.
- **2026-12-19: the user supplied `777 Flowchart.pdf`.** It is Oguchi's hand-annotated firmware
  for the 1978 SUPER 10, which shipped as Big Sports 12. It gives addresses and opcodes for almost
  every instruction, and the spot checks match the Big Sports 12 dump.
  - Summarised in `hardware.md` §7.4.
  - Only pages 1/31, 17/31, 18/31, 30/31 and 31/31 have been looked at so far. Read the rest when
    building the disassembler, or when debugging Big Sports 12.
- 2026-12-19: deleted the duplicate `documents/Battle Vader Program ROM Contents.pdf`, at the
  user's request.
- **ROM dumps (2026-12-19):** Oguchi's dump PDFs for 8 games (Big Sports 12, Baseball, Battle
  Vader, Yosaku, Galaxian, Pakpak Monster, Monster Mansion, Astro Command) were downloaded to
  `documents/refs/rom-dumps/`, along with `refs/dump_analysis_Source_Code.pdf`. They contain
  real text, so `pdftotext -layout` gives ADR/OUT tables. Program ROM rows list addresses in
  LFSR order. **Next step:** write a converter from PDF text to the MAME prg (0xF00, big-endian)
  and pat (0x4D0) formats, then check against the CRCs in `hardware.md` §7.1.
  New Baseball, Monster Block and Elevator Panic are not on Oguchi's site.
  User decision (2026-12-19): the dumps may go into the public repo.

#### Open decisions (for the user)
1. Implementation language and build system. Recommendation: C++20 + CMake + SDL2.
2. Assembler: port asm777 (C#) so its syntax is reused, or write our own?
3. Whether the project will be a git repo (the directory is not one yet).

#### Notes to self
- Research downloads (MAME source, PD777 and PD777supplement clones) were in the session
  scratchpad, which is temporary. Clone them again from GitHub if needed.
- PD777 has a libretro core (`source/libretro`), which is probably the easiest way to build it on
  Linux as a reference oracle.
- Key gotchas to remember: the PC is a 7-bit LFSR that never leaves its page; RAM is 7-bit;
  many instructions load L as a side effect; skipped instructions still take a cycle; bent-pattern
  groups and key wiring are per cartridge and not in the dumps.
