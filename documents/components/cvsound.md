# Cassette Vision sound

`source/components/cvsound`

Two square waves, in plain C. `CVSWrite()` and `CVSSetMode()` are the chip's registers, and `CVSRender()` gives samples to the sound output.

A channel is 15734 / (N - 1) Hz, and silent if N is 0 or 1. With `MODE`'s bit 6 a note dies away.
