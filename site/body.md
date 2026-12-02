Six voices at fixed intervals — dry, two octaves down, one octave down,
a fifth up, one and two octaves up — each with its own level and stereo pan,
plus input gain, a polyphonic attack envelope and a resonant multimode filter
with an envelope follower.

The pitch shifting is the TONE3000/MOD correlation-spliced shifter, one
instance per voice at ratios 0.25, 0.5, 2^(7/12), 2 and 4, crossfading between
grains at a correlation peak rather than a fixed period. The dry path and the
five voices share the input gain, attack, filter, spread, freeze and pan, and
the output is stereo.

FOCUS changes the geometry of the +1 and +2 voices and gates the warp and
freeze controls, DETUNE widens the upper octaves, and SPREAD offsets the left
and right voices. An expression pedal can be mapped to volume, warp, filter,
freeze or filter-envelope amount, and the MIDI CC map follows the POG3's
controller layout.

## Deviations

The original's algorithms are proprietary; this is a recreation in spirit.
Global attack and an output-loop freeze are choices rather than traced
behaviour, and the filter, detune and spread ranges are estimates. The README
lists them.
