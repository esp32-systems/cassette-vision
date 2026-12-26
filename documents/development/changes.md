# Changes

Newest first.

## 26th December 2026 : since version 1.0

- **The board's green LED flashes while something loads.**
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.
- **The debugger's disassembly is in lower case**, but for its hex numbers.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026 : the games

Epoch's 11 games are included, by the owner's decision, in `disks/carts` and in each download.

## 25th December 2026 : the reference design

It now follows `common/reference.md`. No game's memory or picture changed (`../validation.md`).

- **The repository's first commit.** It had no games, manuals or papers in it.
- **Layout** : `source/cassvision` is the application, and `disks/` the PC's storage. What each cartridge needs beside its ROM is in `source/carts`, and the tools are built into `build/tools`.
- **The shared parts** (common, display, USB, HID, keyboard, sound, storage, network, the build and the runtime) are the X16's.
- **The `console` component** is new : the machine's speed, its controls, its picture and its cartridges, which were in the application.
- **The menu** is new, on Print Screen or F12, and looks like the others'. It opens at the list of cartridges when none is in. Escape no longer leaves a game.
- **The debugger** is on Scroll Lock, instead of being turned on by the Windows key and stopped with F6.
- **Ctrl-F12** is turbo, and Ctrl-Escape resets.
- **Options** : `-fields` is `-frames`, `-shot` is `-screenshot` (a PPM file, not BMP), and `-fast` is `-speed 0`. `-start`, `-random` and `-dump` are new.
- **`control.py`** : `run <file>` is `play`, and `run` runs some frames. `load` is `cart`, `press` and `hold` are both `hold`, `slide` is `course`, `ram` is `peek`, and `setreg` is `regs a1=12`. Addresses are always in hex. Several commands can't be given at once. New ones are `key`, `menu`, `speed`, `bench` and `cores`.
- **A frame that is late** is run but not drawn.
