# Console

`source/components/console`

The machine on the display, with the board's or PC's controls and sound, at the right speed.

## Usage

```c
CONInitialise();
CONInsertCartridge("/carts/galaxian.cvc");          // It is reset. NULL takes it out
bool ran = CONUpdate();                             // Call it all the time : it runs a field when one is due
```

`console_module.h` has the rest.

## Details

- **The picture** : a dot is 12 pixels square, so the 75 dots shown are 900 of the display's 1280, and the 60 rows are all 720 lines. Only lines that have changed are drawn.
- **A field that is late** is run but not drawn. If the game has a gun its picture is worked out all the same.
- **A cartridge that can't be read** leaves the one that was in.

## Files

| File in `src/` | |
| --- | --- |
| `console_machine.c` | Cartridges, sound, running a field |
| `console_run.c` | Fields at the right speed, pausing |
| `console_display.c` | The picture, and the gun's sight |
| `console_controls.c` | The keyboard, gamepads and mouse, and what `control.py` holds |
| `console_profile.c` | A clock, for `control.py cores` |
