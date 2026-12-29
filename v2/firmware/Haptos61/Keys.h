// Turns 61 magnet readings into notes with velocity. No Arduino code in here,
// so the tests can run it on a computer.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "Config.h"

constexpr int KEY_COUNT = 61;

inline bool isBlackKey(int key) {
  const int n = key % 12;
  return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

// One key's sensor: its reading with the key up, and how far that moves when the
// key goes fully down. The swing's sign depends on which way up the magnet is.
// A swing of 0 means the key has not been calibrated.
struct KeyCalibration {
  uint16_t rest;
  int16_t swing;
};

// A magnet's field grows steeply as it nears the sensor, so the reading is far
// from proportional to the key's position. This table undoes that.
class MagnetCurve {
 public:
  void build(float restGapMm, float travelMm) {
    const float atRest = field(restGapMm);
    const float range = field(restGapMm - travelMm) - atRest;
    for (int i = 0; i <= STEPS; i++) {
      const float wanted = float(i) / STEPS;
      float low = 0, high = 1;
      for (int n = 0; n < 20; n++) {
        const float middle = (low + high) / 2;
        if ((field(restGapMm - middle * travelMm) - atRest) / range < wanted) low = middle;
        else high = middle;
      }
      table[i] = (low + high) / 2;
    }
  }

  // From the share of the full swing to the share of the full travel.
  float position(float share) const {
    if (share <= 0) return share;
    if (share >= 1) return 1;
    const float x = share * STEPS;
    const int i = int(x);
    return table[i] + (table[i + 1] - table[i]) * (x - i);
  }

 private:
  static constexpr int STEPS = 64;
  float table[STEPS + 1];

  // On the axis of a disc magnet 4 mm across and 2 mm thick.
  static float field(float gap) {
    return (gap + 2) / sqrtf(4 + (gap + 2) * (gap + 2)) - gap / sqrtf(4 + gap * gap);
  }
};

struct KeyEvent {
  enum Type : uint8_t { NONE, ON, OFF } type;
  uint8_t velocity;
};

enum class Touch : uint8_t { LIGHT, NORMAL, FIRM, FIXED };

class Keys {
 public:
  Touch touch = Touch::NORMAL;

  // Readings are 0 to 4095 for 0 to 3.3 V. The sensor is a TI DRV5053OA, which
  // gives 0.90 to 1.15 V with no magnet near and 5 to 17.5 mV per mT, 11 typically.
  // The magnet of a key that is up moves it by up to 0.2 V more, either way. A
  // reading outside this range with the key up means a wiring fault.
  static constexpr int REST_MIN = 750, REST_MAX = 1800;
  // Even with its key held down a sensor gives more than this, about 0.05 V.
  static constexpr int WIRE_MIN = 60;
  // Expected swing, used until the keyboard is calibrated.
  static constexpr int DEFAULT_SWING = 640;
  // A smaller swing than this in calibration does not count as a full press. The
  // least sensitive sensor with a weak magnet swings about 240.
  static constexpr int SMALLEST_SWING = 160;

  // rest: each sensor's reading just now. connected: whether anything drives it.
  void begin(const uint16_t rest[KEY_COUNT], const bool connected[KEY_COUNT],
             const KeyCalibration saved[KEY_COUNT]) {
    whiteCurve.build(WHITE_GAP_MM, WHITE_TRAVEL_MM);
    blackCurve.build(BLACK_GAP_MM, BLACK_TRAVEL_MM);
    moving = 0;
    for (int k = 0; k < KEY_COUNT; k++) {
      Key& key = keys[k];
      key = Key();
      // A key held down at power-up reads anywhere along its saved swing.
      const int up = saved[k].rest, down = up + saved[k].swing;
      const bool inSwing = saved[k].swing != 0 && rest[k] > (up < down ? up : down) - 80 &&
                           rest[k] < (up < down ? down : up) + 80;
      key.working = connected[k] && ((rest[k] >= REST_MIN && rest[k] <= REST_MAX) || inSwing);
      key.swing = saved[k].swing;
      key.rest = rest[k];
      // Far from the saved value: someone is holding the key down at power-up.
      if (key.swing != 0 && abs(int(rest[k]) - int(saved[k].rest)) > 80) key.rest = saved[k].rest;
    }
  }

  bool working(int k) const { return keys[k].working; }
  bool isCalibrated(int k) const { return keys[k].swing != 0; }
  float position(int k) const { return keys[k].lastPosition; }

  // True while any key is part-way down, when timing matters most.
  bool anyMoving() const { return moving > 0; }

  // Call with every reading of every key, and the time it was taken.
  KeyEvent sample(int k, uint16_t reading, uint32_t us) {
    KeyEvent event = {KeyEvent::NONE, 0};
    Key& key = keys[k];
    if (!key.working) return event;

    const float moved = float(reading) - key.rest;
    // Before calibration the magnet could be either way up.
    const float share = key.swing != 0 ? moved / key.swing : fabsf(moved) / DEFAULT_SWING;
    const float now = (isBlackKey(k) ? blackCurve : whiteCurve).position(share);
    const State before = key.state;

    // Note when the key passes each speed mark on its way down.
    for (int i = 0; i < MARKS; i++) {
      if (now >= MARK[i] && key.lastPosition < MARK[i]) key.passedUs[i] = crossing(key, now, us, MARK[i]);
    }

    if (key.state == UP && now >= PRESS_START) {
      key.state = PRESSING;
    } else if (key.state == UP && fabsf(share) < 0.04f) {
      // Follow slow drift from warmth, over about 20 seconds.
      key.rest += moved * fminf(float(us - key.lastUs) / 20e6f, 0.01f);
    }

    if (key.state == PRESSING) {
      if (now >= PRESS_ON) {
        event = {KeyEvent::ON, velocityFor(travelMs(key, crossing(key, now, us, PRESS_ON)))};
        key.state = DOWN;
      } else if (now < PRESS_START - 0.05f) {
        key.state = UP;
      }
    } else if (key.state == DOWN && now <= PRESS_OFF) {
      event.type = KeyEvent::OFF;
      // The same note can play again without the key coming all the way up.
      key.state = PRESSING;
    }

    moving += (key.state == PRESSING) - (before == PRESSING);
    key.lastPosition = now;
    key.lastUs = us;
    return event;
  }

  // ---- Calibration: press every key fully once ----

  void startCalibration(const uint16_t rest[KEY_COUNT]) {
    for (int k = 0; k < KEY_COUNT; k++) {
      keys[k].calRest = rest[k];
      keys[k].calLast = keys[k].calPeak = 0;
    }
  }

  void calibrationSample(int k, uint16_t reading) {
    Key& key = keys[k];
    const int moved = int(reading) - key.calRest;
    // Take the smaller of two readings in a row, so one glitch cannot count.
    const int steady = (moved > 0) != (key.calLast > 0) ? 0 : (abs(moved) < abs(key.calLast) ? moved : key.calLast);
    if (abs(steady) > abs(key.calPeak)) key.calPeak = steady;
    key.calLast = moved;
  }

  bool calibrationDone(int k) const { return abs(keys[k].calPeak) >= SMALLEST_SWING; }

  // Keeps the old values of any key that was not pressed fully.
  void finishCalibration(KeyCalibration saved[KEY_COUNT]) const {
    for (int k = 0; k < KEY_COUNT; k++) {
      if (calibrationDone(k)) saved[k] = {uint16_t(keys[k].calRest), int16_t(keys[k].calPeak)};
    }
  }

 private:
  enum State : uint8_t { UP, PRESSING, DOWN };
  static constexpr int MARKS = 3;
  static constexpr float MARK[MARKS] = {PRESS_START, (PRESS_START + PRESS_OFF) / 2, PRESS_OFF};
  struct Key {
    bool working = false;
    State state = UP;
    int swing = 0;
    float rest = 0;
    float lastPosition = 0;
    uint32_t lastUs = 0, passedUs[MARKS] = {};
    int calRest = 0, calLast = 0, calPeak = 0;
  };

  Key keys[KEY_COUNT];
  MagnetCurve whiteCurve, blackCurve;
  int moving = 0;

  // When the key passed a position, estimated between the last two readings.
  static uint32_t crossing(const Key& key, float now, uint32_t us, float at) {
    if (now <= key.lastPosition || at <= key.lastPosition) return us;
    return key.lastUs + uint32_t(float(us - key.lastUs) * (at - key.lastPosition) / (now - key.lastPosition));
  }

  // How long the whole travel would take at the key's speed. Timed from the mark
  // that gives the fastest answer, since a finger may have rested on the way.
  static float travelMs(const Key& key, uint32_t onUs) {
    float best = 1e9f;
    for (int i = 0; i < MARKS; i++) best = fminf(best, float(onUs - key.passedUs[i]) / 1000.0f / (PRESS_ON - MARK[i]));
    return best;
  }

  // ms: how long the whole travel would take at the measured speed.
  uint8_t velocityFor(float ms) const {
    if (touch == Touch::FIXED) return 100;
    const float x = logf(fmaxf(ms, 0.01f) / SLOWEST_MS) / logf(FASTEST_MS / SLOWEST_MS);
    const float bend = touch == Touch::LIGHT ? 0.6f : touch == Touch::FIRM ? 1.6f : 1.0f;
    return uint8_t(1.5f + 126 * powf(fminf(fmaxf(x, 0), 1), bend));
  }
};
