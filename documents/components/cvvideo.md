# Cassette Vision video

`source/components/cvvideo`

The raster, the sprites sent to each row, and the picture made from them, in plain C.

## Usage

`CVVStep()` moves the raster on by a cycle, and says if a row, a field or a frame has ended. `CVVAddSprite()` is the chip's `H=>NRM`. `CVVRenderRow()` gives the colours of a row of the last frame : 4 lines of 364 quarter dots.

## Details

- **A row** has 12 sprites at most, and 5 on top of each other at a dot.
- **Slanted patterns** move a quarter of a dot each line.
- **`CVVRenderRow()` also notes what was hit**, for the gun, so it must be called for each new frame of a game that has one.
