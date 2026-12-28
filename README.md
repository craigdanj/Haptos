# Haptos

A 3D-printable 25-key USB MIDI keyboard with velocity-sensitive keys, eight
knobs, patch buttons and a small screen, built around a Teensy 4.0.

![Haptos from above, below, the front and the top](docs/haptos.png)

**Untested prototype.** Nobody has printed or built one yet. The firmware
passes its tests on a simulated keyboard, but has not been compiled for or run
on a real Teensy.

## What it has

- 25 piano-style keys, C3 to C5, read by magnets and Hall sensors
- Eight knobs, sending CC 20 to 27
- Eight patch buttons and a patch dial, sending program changes 1 to 128
- Octave buttons, four octaves each way
- A small screen for the patch, MIDI channel and touch

It uses ready-made boards and hand wiring, so no custom circuit board is needed.

## What's here

| Folder | What it holds |
|---|---|
| [`firmware/`](firmware) | The Teensy program, how to load it and its tests |
| [`design/`](design) | The 3D design's source, in Partdown, with the shopping list and assembly steps in `build_it.tab.txt` |
