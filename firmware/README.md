# Haptos firmware

For a Teensy 4.0, wired as in the design's Build it steps.

## Load it

1. Install the Arduino IDE, then add Teensy support: in Settings, paste
   `https://www.pjrc.com/teensy/package_teensy_index.json` into "Additional boards manager URLs",
   and install "Teensy" from the Boards Manager.
2. Open `Haptos/Haptos.ino`.
3. Choose Tools > Board > Teensy 4.0, and Tools > USB Type > Serial + MIDI.
4. Press Upload. The first time, you may need to press the white button on the Teensy.

It needs no extra libraries.

## Calibrate the keys once

The first time you power it up, keep your hands off the keys. It plays before it is calibrated, but
loud and soft will be uneven.

1. Hold the patch dial down while you plug the keyboard in, then let go.
2. Keep off the keys for two seconds.
3. Press each key all the way down once. The screen counts them.
4. Push the dial to save.

Do it again if you change a magnet, a sensor or the felt.

## What the controls do

| Control | What it does |
|---|---|
| Keys | Notes with velocity, C3 (48) to C5 (72) |
| Octave - and + | Move the keys by an octave, up to 4 each way. Both together: back to 0, and stop every note |
| Patch buttons 1 to 8 | Send a program change, within the dial's current group of 8 |
| Patch dial | Steps through all 128 patches, and sends the change when it stops |
| Push the dial | Goes to MIDI channel, then touch (light, normal, firm, fixed), then back. Turn to change. Both are remembered |
| Knobs 1 to 8 | Send CC 20 to 27. Use MIDI learn in the synth to choose what they control |

Patch names, CC numbers, the lowest note and the key feel are all in `Config.h`.

## Check the wiring

Open Tools > Serial Monitor and send `t`. It shows every key, knob and button twice a second.
A key with a broken signal wire says `NO SENSOR`, and stays silent so it cannot play by itself.
If the dial, the knobs or the screen work backwards, there is a switch for each in `Config.h`.

## Test it without a keyboard

`test/run.sh` runs the real program on a simulated keyboard, wired as the Build it steps say. It
cannot check the electronics: real sensors, magnets and timing still need trying.
