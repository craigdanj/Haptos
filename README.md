# Haptos

3D-printable USB MIDI keyboards with velocity-sensitive keys, built around a
Teensy 4.0. They use ready-made boards and hand wiring, so there's no custom
circuit board, and they work with any synth or music program.

**Untested prototypes.** Nobody has printed or built either one yet. The
firmware passes its tests on a simulated keyboard, but has not been compiled
for or run on a real Teensy.

## Version 2: Haptos 61

![Haptos 61: a slim white 61-key keyboard with faders, knobs, pad buttons and an orange dial](v2/docs/haptos-61.jpg)

A slim, full-size 61-key keyboard.

- 61 keys, C2 to C7, with standard piano spacing
- Eight faders, sending CC 102 to 109
- Eight knobs in two rows of four, sending CC 20 to 27
- Eight buttons in two rows of four beside them, like a drum pad, sending
  program changes
- A patch dial and a small screen, which also set the octave, MIDI channel and
  touch
- About 865 x 217 x 45 mm, with no screws showing on top

![The dial, knobs and pad buttons close up](v2/docs/haptos-61-controls.jpg)

**[Read the full Haptos 61 documentation](v2/README.md)**, with more renders,
how it's made and what has been checked.

## Version 1: Haptos 25

![Version 1 from above, below, the front and the top](docs/haptos.png)

A compact 25-key keyboard.

- 25 narrower keys, C3 to C5
- Eight knobs, sending CC 20 to 27
- Eight patch buttons and a patch dial, sending program changes 1 to 128
- Octave buttons, four octaves each way
- A small screen for the patch, MIDI channel and touch

## What's here

| Folder | What it holds |
|---|---|
| [`v2/`](v2) | Haptos 61: its documentation, renders, firmware and 3D design |
| [`firmware/`](firmware) | Version 1's Teensy program, how to load it and its tests |
| [`design/`](design) | Version 1's 3D design source, in Partdown, with the shopping list and assembly steps in `build_it.tab.txt` |
