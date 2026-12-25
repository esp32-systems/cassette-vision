# Cassette Vision

`source/components/cassvision`

The machine : the chip, its raster and sound, the console's controls, and reading a `.cvc` file. It is plain C, with nothing of the board or PC in it, so the tools use it too.

## Usage

```c
CVMLoad(&machine,data,size,error,sizeof(error));    // A .cvc file. It is reset too
CVMSetControls(&machine,&controls);
bool picture = CVMRunField(&machine);               // A 60th of a second
CVVRenderRow(&machine.video,row,cells);
```

## Files

| File in `src/` | |
| --- | --- |
| `machine.c` | A cycle, a field, the key matrix, the paddles and the gun |
| `cvcart.c` | Reading and writing `.cvc` files (`cartformat.md`) |
