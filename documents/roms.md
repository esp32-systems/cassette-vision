# ROMs

The Cassette Vision has no ROM of its own. Its whole computer, a µPD777, was in each cartridge, so a cartridge is all there is. Epoch's 11 games are included : in `disks/carts`, and in `carts` in each download.

## Where they go

**Anywhere on the SD card**, though it looks in `/carts` first. On the PC the "SD card" is the `-storage` directory.

A cartridge is a `.cvc` file. It has the program, the patterns, how the controls are wired, and how to play (`cartformat.md`).

## Making them

They are made already. This is for making them again.

Dumps of the 11 games are in MAME's format, a `.prg` and a `.pat` for each. `source/carts` has the rest that each needs. Its `.bent` file, of which patterns slant, is one line for each, `<pattern> <1 or 2>`.

```
make carts                                         from documents/reference/cartridges, into disks/carts
python3 source/scripts/cvcart.py all <directory>   from another directory
```

`source/scripts/pd777cpp.py` makes all three from the `rom.cpp` of a PD777 emulator.

`source/samples/hello/hello.cvc` is this project's own.

## Whose are they?

They are Epoch's, and aren't under this project's licence. Nothing was found that gives leave to publish them. The owner says that they were extracted from text documents, and decided that they can be included, and published (25th December 2026). Tetsuji Oguchi, who designed the chip, has the contents of 8 of them on his site, www.oguchi-rd.com.
