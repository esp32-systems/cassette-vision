# Plans

## Following the reference design (25th December 2026)

The owner asked for each system to be brought up to `common/reference.md`.

- [x] The first commit, without what isn't ours to publish
- [x] The layout, the build, and the shared parts
- [x] Print Screen, Scroll Lock, Ctrl-F12 and Ctrl-Escape
- [x] The menu, settings and options
- [x] `control.py`, and tests of every cartridge
- [x] The documents, `LICENSE`, `NOTICE`, and GitHub's build
- [x] 48 runs compared, before and after, on the PC
- [x] Built for the board
- [ ] Tried on the board, and its speed measured

### Put off till later

- **May the 8 dumps that Tetsuji Oguchi has published be in the repository ?** The owner said so on 19th December, but the reference design says that games never are. They are left out until that is settled.

---

What follows is the first plan, from 19th December 2026. Phases 0 to 4 are done, and the tools of phase 6. Names of files and keys in it are those of the time.

## Cassette Vision Emulator — Plan

Goal: a clean, documented emulator of the Epoch Cassette Vision (µPD777), aimed at **homebrew
development**, that also runs the commercial dumps for validation. Hardware facts are in
`hardware.md`, the cartridge file format in `cartformat.md`, progress and open questions in
`aistatus.md`.

### Guiding decisions

- **A twin implementation, like `c65-emulator`** (`/aux/claude/c65-emulator`). One set of C
  library code runs in two places:
  - **The board:** the Olimex **ESP32-P4-PC**, with HDMI 1280×720, USB keyboard and gamepads, the
    ES8311 audio jack and an SD card. Built with PlatformIO and ESP-IDF.
  - **The PC:** an **SDL3** window. The runtime replaces the board's hardware parts.
- **Same layout, conventions and tools as the c65 emulator:**
  - C, laid out as `source/{environment,library,runtime,apps,scripts}`.
  - Library parts as `<part>/include/<part>_module.h` and `<part>/src`.
  - Top-level `make` builds for the board and `make emulators` builds for the PC.
  - Per-app `make run`, `make upload` and `make serial`.
- **Shared code:** the c65's hardware parts (common, display, usb, keyboard, hid, sound,
  storage, control), its environment and its runtime are **copied**. They can be factored into
  a shared repository later, if both projects keep changing them.
- **Reference implementation: PD777** (https://github.com/W88DodPECuThLOl/PD777, MIT). It runs
  the commercial games. MAME is a secondary cross-check: it is flagged not working, has no sound
  and only placeholder video. Ours is a new C implementation. Borrowing from PD777 with
  attribution is allowed.
- **Lockstep:** one CPU instruction per tick, with the raster advancing in step (91 ticks per
  line). The hardware is beam-locked, so this is the simplest correct design. The real chip runs
  at only 1.43 MHz, so the ESP32-P4 has plenty of headroom.
- **One cartridge file, `.cvc`** (`cartformat.md`). It carries program, patterns, bent bitmap,
  key wiring, paddles and quirks, so the emulator needs no per-game tables. MAME `prg`/`pat` and
  `.bin777`/`.ptn777` are imported by `cvcart.py`. The emulator could load them directly for
  development, but that is optional.
- **Platform isolation:** the machine parts (CPU, video, sound, cartridge) use only the library's
  module interfaces, as the C65 parts do.

### Architecture

```
source/
  environment/   from c65: system/board/emulator.make, board/ (PlatformIO, sdkconfig), cmake
  library/
    common display usb keyboard hid sound storage control      <- from c65
    upd777/      CPU core: registers, LFSR PC, stack, opcodes, disassembler, debugger
    cvvideo/     raster counters, line buffers, sprite/bent rasteriser, MODE colours
    cvsound/     FLS/FRS counters and reverb, an SNDSOURCEFUNCTION
    cassvision/  the machine: .cvc loading, key matrix from USB keys/pads, paddles, frame loop
  runtime/       from c65: SDL3 stand-ins for common, display, usb, sound, storage
  apps/          cassvision (the emulator), hello, testcpu
  scripts/       from c65: control.py, bin2c.py. Ours: cvcart.py, dumppdf.py
carts/           per-game JSON (wiring, bent, quirks) and built .cvc files
```

- **Display:** 60 Y units × 4 scanlines = 240 lines, ×3 = **720**.
  - A dot is 12×12 pixels, so the dots are square.
  - The 75 visible dots are 900 pixels wide, centred, and the borders show the background.
  - A bent quarter-dot is exactly 3 pixels.
  - The picture is drawn one 4H row at a time through the c65's row buffer, and only rows that
    changed are redrawn.
- **Input:** a USB keyboard and gamepads map to the CV controls: two toggles, Push 1–4, Start,
  Select, the 5-position slide and 4 paddles (from analogue axes or the mouse).
- **Sound:** FLS/FRS square waves are generated at 48 kHz in the sound source callback.

### Phases

#### Phase 0 — Groundwork
- ~~Language and build~~: decided. C, twin build, SDL3 and the ESP32-P4-PC.
- Make the directory a git repository and bring in the c65 skeleton: environment, runtime,
  scripts, hardware library parts and a `hello` app. `make emulators` and `make` (board) must
  build with no C65 parts left in.
- Write `cartformat.md` and `cvcart.py` (`build`, `dump`).
- Write `dumppdf.py`, which turns Oguchi's dump PDFs into MAME `prg`/`pat`. Check the output
  against the CRCs in `hardware.md` §7.1, then build `.cvc` files for the 8 games. Cross-check
  Astro Command against DN p.102–108, and Big Sports 12 against the Flowchart.
- Build PD777 (or its libretro core) on Linux to use as a reference oracle.

#### Phase 1 — CPU core (`upd777`)
- Registers, 7-bit RAM, 3-deep stack (DN semantics), LFSR program counter, skip flag.
- A decoder for the full opcode map (`hardware.md` §3.4), with quirk flags from the cart.
- A disassembler that walks each page in LFSR order.
- `testcpu`: unit tests for each instruction group, including the LFSR sequence and skip timing.
- A trace mode that gives a per-instruction log, for diffing against a patched PD777.
- A `.cvc` loader.

#### Phase 2 — Raster and video (`cvvideo`)
- Counters: 91 × 525 half-lines, VBLK, 4H. Line buffers as 12-entry shift registers, and
  `H=>NRM`.
- The sprite rasteriser: 7×7 and 8×7 X-repeat patterns, y'/ySUB, PRIO merging and the 5-overlap
  limit.
- The MODE background, including changes mid-frame. Oguchi's palette (`hardware.md` §4.6).
- Bent mode last, using 3-pixel quarter-dots.

#### Phase 3 — Input and sound (`cassvision`, `cvsound`)
- The STB/KIN matrix from the cart's KEYS chunk. Paddles via PD1–PD4.
- Two square channels and the reverb.

#### Phase 4 — Front end (both twins)
- A cart menu over the screen, like the c65's disk menu. It also offers reset.
- A debugger in the c65 style: registers, LFSR disassembly, RAM as a sprite table, line buffers,
  step and breakpoints.
- `control.py`: load a cart, reset, pause, read and write RAM, from the PC to the board over
  USB-C, or over TCP to the PC twin.

#### Phase 5 — Validation
- All 8 dumped games (and the other 3, when found) boot and play. Compare screenshots and traces
  with PD777 and with Oguchi's videos (`refs/videos/`).
- Record every disagreement in `hardware.md` §8.

#### Phase 6 — Homebrew toolchain
- An assembler, either asm777-compatible or our own with the same syntax. It must handle LFSR
  placement and page boundaries, and it outputs `.cvc`.
- A pattern converter (PNG → PATT/BENT).
- Sample programs: hello-sprite, input test, sound test, raster colour bars.
- A "programming the Cassette Vision" guide.

### Out of scope (for now)

- Running on a real Cassette Vision (mask ROM). "Hardware" here means the ESP32-P4-PC.
- Super Cassette Vision (a completely different machine: µPD7801 + EPOCH TV-1).
