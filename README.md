# cassette-vision

### Epoch Cassette Vision emulation on the ESP32-P4-PC board

This is an emulator for the Cassette Vision, a Japanese games console of 1981 whose computer, a µPD777, was in each cartridge. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard, mouse and gamepads, SD card) and, with the same code, on a PC. Its 11 games are included : `documents/roms.md` says whose they are. `documents/limits.md` says how close it is to a real one.

| | |
| :-: | --- |
| **Cartridges** | A `.cvc` file has the game, how it is wired, and how to play it. |
| **The controls** | Levers, buttons, dials, the slide switch and the gun, with the keyboard, gamepads and mouse. |
| **The menu (Print Screen)** | The cartridge, the slide switch, the speed, and how to play. |
| **The debugger (Scroll Lock)** | The registers, code disassembled, and the RAM. Step, step over, run to a breakpoint, reset. |
| **Write your own** | An assembler, a disassembler, a tool for patterns, and a guide. |

```
make -C source/cassvision run         on the PC
make -C source/cassvision upload      on the board
```

## Documents

| In `documents/` | |
| --- | --- |
| `install.md` | Putting a ready made version on the board, or on Windows |
| `roms.md` | Cartridges, and where they go |
| `usage.md` | How to build it and use it, the options, the keys, and `control.py` |
| `programming.md` | Writing a cartridge |
| `cartformat.md` | What is in a `.cvc` file |
| `limits.md` | What isn't emulated, or isn't exactly |
| `enhancements.md` | What it has that a real one doesn't |
| `validation.md` | Programs that were tried |
| `todo.md` | What is left to do |
| `components/` | A page for each part |
| `development/` | For working on it. Start with `aistatus.md` |

It is under the MIT licence (`LICENSE`), with some parts by others (`NOTICE`).
