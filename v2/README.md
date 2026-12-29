# Haptos 61

Version 2 of Haptos: a slim 61-key USB MIDI keyboard with eight faders, eight
knobs, a block of eight pad buttons, a small screen and a patch dial.

![Haptos 61, seen from the front left](docs/haptos-61.jpg)

**Untested prototype.** Nobody has printed or built one yet. The fits, strength
and circuit are worked out on a computer, and the firmware has only run on a
simulated keyboard. Have someone who knows the work check the design before you
rely on it.

## At a glance

| | |
|---|---|
| Keys | 61, C2 to C7, standard piano spacing (23.5 mm), velocity-sensitive |
| Controls | 8 faders (45 mm travel), 8 knobs, 8 pad buttons, 1 patch dial, 1.3 inch screen |
| Size | About 865 x 217 x 45 mm, plus feet |
| Weight | About 2.7 kg, of which about 2.1 kg is PLA |
| Power and data | One USB cable, about 300 mA by calculation |
| Board | Teensy 4.0, with five 16-channel multiplexer boards. No custom circuit board |

## The controls

![The dial, the knobs in two rows of four, and the pad buttons beside them](docs/haptos-61-controls.jpg)

From left to right: the faders, the screen, the orange dial, the knobs in two
rows of four, and the buttons in two rows of four beside them, like a drum pad.
Knobs and buttons 1 to 4 are the back row, and 5 to 8 the front.

| Control | What it sends |
|---|---|
| Keys | Notes with velocity |
| Faders 1 to 8 | CC 102 to 109 |
| Knobs 1 to 8 | CC 20 to 27 |
| Buttons 1 to 8 | A program change, within the dial's current group of 8 |
| Turn the dial | Steps through patches 1 to 128 |
| Push the dial | Octave, MIDI channel, touch, then back |
| Hold the dial for a second | Stops every note |

It isn't tied to any one synth. Link the knobs and faders to whatever you like
with your synth's MIDI learn. The buttons look like drum pads but are on/off
switches, so they don't sense how hard you hit them.

![Haptos 61 from above](docs/haptos-61-top.jpg)

## How it's made

![The inside, with the deck and controls taken off](docs/haptos-61-inside.jpg)

- **Case:** five printed sections slide onto one aluminum tube that runs the
  full length. The deck is screwed on from underneath, so no screws show on top.
- **Keys:** each one turns on a steel rod and has a spring. A magnet under the
  key moves towards a Hall sensor, which gives the key's position and speed.
- **Printing:** every part fits a 220 mm bed, but the largest are about 216 mm,
  so it's a tight fit, and a 256 mm bed is easier. The black keys need supports. You can also have the same
  parts made by a printing service.

![Haptos 61 from the right, showing its wedge shape](docs/haptos-61-side.jpg)

### Before you print everything

The sizes of the button switches, screen and fader levers come partly from
memory. Buy those first, measure them, and test-print one key, one button cap
and one fader cap.

It's a lot of handwork: 61 keys and 61 sensors to fit and wire.

### What to buy

| Count | Part |
|---|---|
| 1 | Teensy 4.0 |
| 5 | CD74HC4067 16-channel multiplexer board |
| 61 | TI DRV5053OAQLPG Hall sensor (TO-92) |
| 61 | Neodymium disc magnet, 4 x 2 mm, N35 |
| 61 | Compression spring, 0.5 mm wire, 5 mm outside, 15 mm long |
| 8 | Bourns PTA4543-2015CPB103 fader, 45 mm travel, 10k linear |
| 8 | 9 mm potentiometer, 10k linear, M7 bushing, 6 mm round shaft |
| 8 | Kailh Choc v1 low-profile switch, linear red |
| 1 | EC11 rotary encoder with push switch, 15 mm D shaft |
| 1 | 1.3 inch SH1106 OLED screen, 128 x 64, I2C |
| 4 | Double-sided perfboard, 40 x 60 mm |
| 5 | 0.1 uF ceramic capacitor |
| 1 | 100 uF capacitor, 10 V or more |
| 1 | Aluminum square tube, 15 x 15 x 1.5 mm, cut to 851 mm |
| 1 | Aluminum flat bar, 15 x 2 mm, cut to 851.6 mm |
| 2 | Steel rod, 3 mm, cut to 425 mm |
| 44 | M3 heat-set insert, 4 mm long |
| 40 | M3 x 8 button head screw |
| 4 | M3 x 8 countersunk screw |
| 12 | M3 x 12 socket head bolt |
| 12 | M3 nut |
| 16 | M2 x 6 pan head screw for plastic |
| 20 | Self-adhesive rubber foot, 12 x 3.5 mm |
| 1 | Micro-B USB cable that carries data |
| About 50 m | 28 AWG stranded wire, in 8 colors |
| 2 m | 24 AWG stranded wire, 1 m red and 1 m black |
| 1 each | Self-adhesive felt: an A4 sheet 1.5 mm thick, an A5 sheet 1 mm thick |
| 0.9 m | Thin double-sided tape, 12 mm wide |

You'll also need about 2.1 kg of filament, pin headers, heat-shrink tubing,
super glue gel, a hot glue stick, and gray, orange and white acrylic paint.

### Putting it together

The 41 steps for printing, wiring and assembly are in
[`design/build_it.tab.txt`](design/build_it.tab.txt), and the
[firmware guide](firmware/README.md) has the pin table. Two things to watch:

- **Power:** only the key sensors run from the Teensy's 5V pin. The multiplexer
  boards, knobs, faders and screen run from its 3.3V pin.
- **White keys:** they have only about 1 mm to spare as they hook in, so don't
  force them.

## What has been checked

Estimates from a stress solver, for parts printed in PLA. The target was a
safety factor of 2.

| Test | Load | Safety factor |
|---|---|---|
| A fist on a white key | 80 N (about 8 kg) | 2.1 |
| Leaning on the knob panel | 100 N (about 10 kg) | 2.5 |
| A hard button press | 50 N (about 5 kg) | 6.1 |

- **Thin margin:** the same solver says a badly printed white key could break at
  about 73 N.
- **Not tested for strength:** the black keys, the case and the other panels.
- **Fit:** no parts collide at rest, or when each key and control moves on its own.
- **Firmware:** it passes its tests on a simulated keyboard. It has not been
  compiled for a Teensy.

## What's here

| Folder | What it holds |
|---|---|
| [`firmware/`](firmware) | The Teensy program, its pin table, how to load and calibrate it, and its tests |
| [`design/`](design) | The 3D design's source, in Partdown, with the shopping list and assembly steps in `build_it.tab.txt` |
| [`docs/`](docs) | The renders on this page |
