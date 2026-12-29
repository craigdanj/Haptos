// Buttons, the dial, the knobs and the faders. No Arduino code in here either.
#pragma once
#include <math.h>
#include <stdint.h>

// Reacts to a press at once, then ignores the contacts' bounce for 8 ms.
class Button {
 public:
  bool down = false;

  // Returns true when the button has just been pressed.
  bool update(bool closed, uint32_t ms) {
    if (closed == down || ms - changedMs < 8) return false;
    down = closed;
    changedMs = ms;
    return down;
  }

 private:
  uint32_t changedMs = uint32_t(-1000);
};

// Counts the clicks of the dial. Both contacts are open at each click.
class Dial {
 public:
  // Returns 1 or -1 when the dial reaches the next click, or else 0.
  int update(bool a, bool b) {
    const uint8_t now = uint8_t(a << 1 | b);
    if (now == last) return 0;
    static const int8_t STEP[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    quarter += STEP[last << 2 | now];
    last = now;
    if (now != 3) return 0;
    const int click = quarter >= 2 ? 1 : quarter <= -2 ? -1 : 0;
    quarter = 0;
    return click;
  }

 private:
  uint8_t last = 3;
  int quarter = 0;
};

// Smooths a knob's or fader's 0..4095 reading into 0..127 that does not flicker.
class Slider {
 public:
  uint8_t value = 0;

  // Returns true when the value has changed. The first reading only sets it, so
  // nothing jumps at power-up.
  bool update(uint16_t reading) {
    if (!started) {
      started = true;
      smooth = reading;
      value = uint8_t(scaled());
      return false;
    }
    smooth += (reading - smooth) * 0.1f;
    const float x = scaled();
    if (x > value - 0.25f && x < value + 1.25f) return false;
    value = uint8_t(x);
    return true;
  }

 private:
  bool started = false;
  float smooth = 0;

  // 0 to just under 128. They rarely reach the very ends, so trim 1% off each.
  float scaled() const { return fminf(fmaxf((smooth - 40) / (4055 - 40), 0), 0.9999f) * 128; }
};
