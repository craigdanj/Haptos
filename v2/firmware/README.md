# Haptos 61 firmware

For a Teensy 4.0, wired as in the design's Build it steps.

It passes its tests on a simulated keyboard. It has not been compiled for a Teensy or run on one yet.

## Load it

1. Install the Arduino IDE, then add Teensy support: in Settings, paste
   `https://www.pjrc.com/teensy/package_teensy_index.json` into "Additional boards manager URLs",
   and install "Teensy" from the Boards Manager.
2. Open `Haptos61/Haptos61.ino`.
3. Choose Tools > Board > Teensy 4.0, and Tools > USB Type > Serial + MIDI.
4. Press Upload. The first time, you may need to press the white button on the Teensy.

It needs no extra libraries.

## Calibrate the keys once

The first time you power it up, keep your hands off the keys. It plays before it is calibrated, but
loud and soft will be uneven.

1. Hold the dial down while you plug the keyboard in, then let go.
2. Keep off the keys for two seconds.
3. Press each key all the way down once. The screen counts them, and names the next one missing.
4. Push the dial to save.

Do it again if you change a magnet, a sensor or the felt.

## What the controls do

| Control | What it does |
|---|---|
| Keys | Notes with velocity, C2 (36) to C7 (96) with the octave at 0. Middle C is C4 (60) |
| Knobs 1 to 8 | Send CC 20 to 27 |
| Faders 1 to 8 | Send CC 102 to 109 |
| Buttons 1 to 8 | Send a program change, within the dial's current group of 8 |
| Turn the dial | Steps through all 128 patches, and sends the change when it stops |
| Push the dial | Goes to octave (-3 to +2), MIDI channel, touch (light, normal, firm, fixed), then back. Turn to change |
| Hold the dial for a second | Stops every note, and shows NOTES OFF |

A menu closes by itself after six seconds. The channel and touch are remembered when you unplug it,
and the octave goes back to 0.

It works with any synth or music program that takes a MIDI keyboard. The MIDI standard gives the
knobs' and faders' numbers no meaning, so they do nothing until you link them, usually with a
feature called MIDI learn.

Patch names, CC numbers, the lowest note and the key feel are all in `Config.h`.

## Pins

| Teensy pin | Goes to |
|---|---|
| 2, 3, 4, 5 | S0, S1, S2, S3 of all five multiplexers |
| 14, 15, 16, 17 | SIG of multiplexers 1 to 4: keys 1-16, 17-32, 33-48 and 49-61, lowest first |
| 22 | SIG of multiplexer 5: knobs 1-8 on channels 0-7, faders 1-8 on 8-15 |
| 6, 7, 8 | Dial A, B and push |
| 9, 10, 11, 12, 20, 21, 23, 1 | Buttons 1 to 8 |
| 18, 19 | Screen SDA and SCL |

Buttons and dial contacts close to ground.

## The key sensors

The firmware expects a TI DRV5053OAQLPG under each key. The sensors run from the Teensy's 5V pin,
and the multiplexers, knobs, faders and screen from its 3.3V pin.

- A sensor reads about 1200 to 1300 with no magnet near, and moves by about 640 when its key goes
  down, up or down depending on which way up the magnet is. Either way works.
- Sensors vary a lot. The most sensitive ones that TI's data sheet allows run out of range just
  before the key is fully down. In the tests they still play, with loudness off by up to about 16 of 127.
- Never connect a sensor's output to 3.3 V or 5 V, or turn on a pull-up on pins 14 to 17. TI's limit
  for that output is 2.5 V.
- Another sensor needs new limits, at the top of `class Keys` in `Keys.h`.

## Check the wiring

Open Tools > Serial Monitor and send `t`. It shows every key, knob, fader and button twice a second.
A key with a broken signal wire says `NO SENSOR`, and stays silent so it cannot play by itself. A key
held down at power-up can say so too, if it has never been calibrated: let go and plug in again.
If the dial, the knobs, the faders or the screen work backwards, there is a switch for each in
`Config.h`.

## Test it without a keyboard

`test/run.sh` runs the real program on a simulated keyboard, wired as in the table above. It cannot
check the electronics: real sensors, magnets and timing still need trying.
