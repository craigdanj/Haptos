// A simulated Teensy, keyboard, screen and USB port, so the real sketch can run
// on a computer. The wiring here follows the Build it steps, not Config.h, so a
// wrong pin in Config.h fails the tests.
#pragma once
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <functional>
#include <string>
#include <vector>

#define USB_MIDI_SERIAL
enum { INPUT, OUTPUT, INPUT_PULLUP, INPUT_PULLDOWN, INPUT_DISABLE };
#define constrain(x, a, b) ((x) < (a) ? (a) : (x) > (b) ? (b) : (x))

struct Message { char type; int a, b, channel; double ms; };

struct World {
  double us = 0;
  int mode[40] = {}, out[40] = {};
  bool low[40] = {};                       // contacts closed to ground
  std::function<double(int)> press = [](int) { return 0.0; };  // each key's travel, 0 to 1
  std::function<void()> tick = [] {};      // moves the controls as time passes
  double knob[8] = {.5, .5, .5, .5, .5, .5, .5, .5};
  double offset[25] = {}, strength[25];    // sensor and magnet differences
  double noise = 3;
  bool cut[25] = {};                       // a signal wire that is not connected
  bool sensorPower = true, screenFitted = true;
  double held[2] = {};                     // voltage left on a floating input
  std::vector<Message> sent;
  uint8_t glass[8][132] = {};
  bool lit = false;
  int page = 0, column = 0, longestWait = 0;
  uint8_t eeprom[1080];
  std::string serialOut, serialIn;
  World() { for (double& s : strength) s = 1; memset(eeprom, 0xFF, sizeof eeprom); }
};
extern World world;

inline void pass(double us) { world.us += us; world.tick(); }
inline uint32_t micros() { return uint32_t(world.us); }
inline uint32_t millis() { return uint32_t(world.us / 1000); }
inline void delayMicroseconds(uint32_t us) { pass(us); }
inline void delay(uint32_t ms) { while (ms--) pass(1000); }
inline void pinMode(int pin, int mode) { world.mode[pin] = mode; }
inline void digitalWriteFast(int pin, int v) { if (world.mode[pin] != OUTPUT) abort(); world.out[pin] = v; }
inline int digitalReadFast(int pin) { if (world.mode[pin] != INPUT_PULLUP) abort(); return !world.low[pin]; }
inline void analogReadResolution(int) {}
inline void analogReadAveraging(int) {}

inline double magnetGauss(double gap) {
  return 6000 * ((gap + 2) / sqrt(4 + (gap + 2) * (gap + 2)) - gap / sqrt(4 + gap * gap));
}
inline double hallReading(int k) {
  const int n = k % 12;
  const bool black = n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
  const double gap = black ? 7.65 - 4.53 * world.press(k) : 6.65 - 3.63 * world.press(k);
  double gauss = magnetGauss(gap) * world.strength[k];
  // The neighbors' magnets push the other way a little as they come down.
  if (k > 0) gauss -= 7 * world.press(k - 1);
  if (k < 24) gauss -= 7 * world.press(k + 1);
  return 2048 + world.offset[k] + gauss * 0.00092 / 3.3 * 4096;
}
inline int analogRead(int pin) {
  pass(12);
  const int c = world.out[2] | world.out[3] << 1 | world.out[4] << 2 | world.out[5] << 3;
  const double knobAt = 4095;
  double v = -1;
  if (pin == 16) v = world.knob[7] * knobAt;
  else if (pin == 14 || pin == 15) {
    const int k = pin == 14 ? c : c + 16;
    if (k >= 25) v = world.knob[k - 25] * knobAt;
    else if (world.sensorPower && !world.cut[k]) v = hallReading(k);
    if (v < 0) v = world.mode[pin] == INPUT_PULLDOWN ? 0 : world.held[pin - 14];
    world.held[pin - 14] = v;
  } else abort();
  v += world.noise * (rand() / (double)RAND_MAX * 2 - 1);
  return int(constrain(v, 0, 4095));
}

struct MidiPort {
  void put(char t, int a, int b, int ch) { world.sent.push_back({t, a, b, ch, world.us / 1000}); }
  void sendNoteOn(int n, int v, int ch) { put('N', n, v, ch); }
  void sendNoteOff(int n, int v, int ch) { put('F', n, v, ch); }
  void sendControlChange(int c, int v, int ch) { put('C', c, v, ch); }
  void sendProgramChange(int p, int ch) { put('P', p, 0, ch); }
  void send_now() {}
  bool read() { return false; }
};
extern MidiPort usbMIDI;

struct SerialPort {
  void begin(long) {}
  int available() { return int(world.serialIn.size()); }
  int read() { const int c = world.serialIn[0]; world.serialIn.erase(0, 1); return c; }
  void println(const char* s) { world.serialOut += s; world.serialOut += '\n'; }
  void printf(const char* f, ...) {
    char b[256]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); world.serialOut += b;
  }
};
extern SerialPort Serial;
