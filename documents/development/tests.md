# Tests

| Test | |
| --- | --- |
| `source/tests/screen/runtests.py` | Runs each cartridge with random presses, and compares the RAM, registers and picture with SHA-1s in `expected.txt`. 15 seconds. Without the games there is only the sample. `-u` writes `expected.txt` again, if they are meant to change |
| `make -C source/components/upd777/test` | The µPD777's instructions : 329 checks |
| `make -C source/tools test` | Every cartridge disassembled, assembled, and compared |

`make test` runs all three.

`cvrun` runs a cartridge without the rest of the emulator, with controls pressed when they are wanted, and can trace every instruction (`../programming.md`).
