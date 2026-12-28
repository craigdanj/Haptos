// Firmware for Haptos, a 25-key MIDI keyboard, for a Teensy 4.0.
//
// Arduino IDE: choose Tools > Board > Teensy 4.0 and
// Tools > USB Type > Serial + MIDI, then press Upload. It needs no libraries
// beyond the ones that come with Teensy support. Settings are in Config.h.

#include <EEPROM.h>
#include <Wire.h>

#include "Config.h"
#include "Controls.h"
#include "Keys.h"
#include "Screen.h"

#ifndef USB_MIDI_SERIAL
#error "Choose Tools > USB Type > Serial + MIDI, then upload again."
#endif

// ---- What is remembered when it is unplugged --------------------------------

struct Settings {
  uint32_t version;
  uint8_t channel;  // 1 to 16
  uint8_t touch;
  KeyCalibration keys[KEY_COUNT];
  uint32_t check;
};
// Declared up here because the Arduino IDE adds declarations of every function
// below this point, and one of them uses it.
enum class Menu : uint8_t { PATCH, CHANNEL, TOUCH };

constexpr uint32_t SETTINGS_VERSION = 0x4D4B4201;
Settings settings;

uint32_t checkOf(const Settings& s) {
  uint32_t sum = 2166136261u ^ s.version ^ uint32_t(s.channel) << 8 ^ s.touch;
  for (const KeyCalibration& key : s.keys) sum = ((sum ^ key.rest) * 16777619u ^ uint16_t(key.swing)) * 16777619u;
  return sum;
}

void loadSettings() {
  EEPROM.get(0, settings);
  if (settings.version == SETTINGS_VERSION && settings.check == checkOf(settings) && settings.channel >= 1 &&
      settings.channel <= 16 && settings.touch <= uint8_t(Touch::FIXED)) return;
  settings = Settings();
  settings.version = SETTINGS_VERSION;
  settings.channel = 1;
  settings.touch = uint8_t(Touch::NORMAL);
}

void saveSettings() {
  settings.check = checkOf(settings);
  EEPROM.put(0, settings);  // writes only the bytes that changed
}

// ---- State ------------------------------------------------------------------

Keys keys;
Screen screen;
Dial dial;
Button dialPush, octaveDown, octaveUp, patchButton[8];
Knob knob[8];

Menu menu = Menu::PATCH;
uint32_t menuMs = 0;

int patch = 0;  // 0 to 127
bool patchWaiting = false;
uint32_t patchMs = 0;

int octave = 0;
// The note and channel each key is sounding, so a note always stops, even if the
// octave or channel changes while the key is down. Channel 0 is silent.
struct Sounding { uint8_t note, channel; } sounding[KEY_COUNT];

int shownKnob = -1;
uint32_t shownKnobMs = 0;

bool calibrating = false;
bool redraw = true;
bool testing = false;
uint32_t testMs = 0, scans = 0;

constexpr int MUX_CHANNELS = 16;
uint16_t reading[2][MUX_CHANNELS];
int dialClicks = 0;

// ---- Reading the sensors and knobs ------------------------------------------

void selectChannel(int channel) {
  for (int bit = 0; bit < 4; bit++) digitalWriteFast(PIN_MUX_SELECT[bit], channel >> bit & 1);
}

uint16_t keyReading(int key) { return reading[key / MUX_CHANNELS][key % MUX_CHANNELS]; }

void useKeyReading(int key, uint16_t value, uint32_t us) {
  if (calibrating) {
    keys.calibrationSample(key, value);
    return;
  }
  const KeyEvent event = keys.sample(key, value, us);
  if (event.type == KeyEvent::ON) {
    const int note = LOWEST_NOTE + key + 12 * octave;
    if (note < 0 || note > 127) return;
    sounding[key] = {uint8_t(note), settings.channel};
    usbMIDI.sendNoteOn(note, event.velocity, settings.channel);
  } else if (event.type == KeyEvent::OFF && sounding[key].channel) {
    usbMIDI.sendNoteOff(sounding[key].note, 0, sounding[key].channel);
    sounding[key].channel = 0;
  }
}

void scan() {
  for (int channel = 0; channel < MUX_CHANNELS; channel++) {
    selectChannel(channel);
    delayMicroseconds(8);  // lets the voltages settle
    const uint32_t us = micros();
    reading[0][channel] = uint16_t(analogRead(PIN_MUX_1));
    reading[1][channel] = uint16_t(analogRead(PIN_MUX_2));
    useKeyReading(channel, reading[0][channel], us);
    if (channel + MUX_CHANNELS < KEY_COUNT) useKeyReading(channel + MUX_CHANNELS, reading[1][channel], us);
    // The dial's contacts change quickly, so look at them 16 times a scan.
    dialClicks += dial.update(digitalReadFast(PIN_DIAL_A), digitalReadFast(PIN_DIAL_B));
  }
  scans++;
}

// Averages every sensor with the keys at rest, over about 40 ms.
void readRest(uint16_t rest[KEY_COUNT]) {
  uint32_t sum[KEY_COUNT] = {};
  constexpr int TIMES = 64;
  for (int n = 0; n < TIMES; n++) {
    for (int channel = 0; channel < MUX_CHANNELS; channel++) {
      selectChannel(channel);
      delayMicroseconds(8);
      sum[channel] += uint32_t(analogRead(PIN_MUX_1));
      if (channel + MUX_CHANNELS < KEY_COUNT) sum[channel + MUX_CHANNELS] += uint32_t(analogRead(PIN_MUX_2));
    }
  }
  for (int k = 0; k < KEY_COUNT; k++) rest[k] = uint16_t(sum[k] / TIMES);
}

// A sensor holds its voltage against the Teensy's weak pull-down resistor. A
// wire that is not connected cannot, and falls towards 0.
void findSensors(bool connected[KEY_COUNT]) {
  pinMode(PIN_MUX_1, INPUT_PULLDOWN);
  pinMode(PIN_MUX_2, INPUT_PULLDOWN);
  for (int k = 0; k < KEY_COUNT; k++) {
    selectChannel(k % MUX_CHANNELS);
    delayMicroseconds(200);
    connected[k] = analogRead(k < MUX_CHANNELS ? PIN_MUX_1 : PIN_MUX_2) > Keys::REST_MIN / 2;
  }
  pinMode(PIN_MUX_1, INPUT_DISABLE);
  pinMode(PIN_MUX_2, INPUT_DISABLE);
}

// ---- What the controls do ---------------------------------------------------

void sendPatch() {
  usbMIDI.sendProgramChange(patch, settings.channel);
  patchWaiting = false;
}

void setMenu(Menu to) {
  if (menu != Menu::PATCH && to != menu) saveSettings();
  menu = to;
  menuMs = millis();
  redraw = true;
}

void turnDial(int clicks) {
  if (DIAL_REVERSED) clicks = -clicks;
  menuMs = millis();
  redraw = true;
  shownKnob = -1;
  if (menu == Menu::CHANNEL) {
    settings.channel = uint8_t(constrain(settings.channel + clicks, 1, 16));
  } else if (menu == Menu::TOUCH) {
    settings.touch = uint8_t(constrain(settings.touch + clicks, 0, int(Touch::FIXED)));
    keys.touch = Touch(settings.touch);
  } else {
    const int to = constrain(patch + clicks, 0, 127);
    if (to == patch) return;
    patch = to;
    // Wait until the dial stops, so the synth does not load every patch on the way.
    patchWaiting = true;
    patchMs = millis();
  }
}

// Stops everything, for a note that hangs in the synth.
void silence() {
  for (Sounding& s : sounding) {
    if (s.channel) usbMIDI.sendNoteOff(s.note, 0, s.channel);
    s.channel = 0;
  }
  usbMIDI.sendControlChange(123, 0, settings.channel);  // all notes off
}

void changeOctave(int by) {
  octave = constrain(octave + by, -4, 4);
  redraw = true;
}

void updateButtons(uint32_t ms) {
  const bool down = octaveDown.update(!digitalReadFast(PIN_OCTAVE_DOWN), ms);
  const bool up = octaveUp.update(!digitalReadFast(PIN_OCTAVE_UP), ms);
  if ((down || up) && octaveDown.down && octaveUp.down) {  // both together
    octave = 0;
    silence();
    redraw = true;
  } else if (down) {
    changeOctave(-1);
  } else if (up) {
    changeOctave(1);
  }

  for (int i = 0; i < 8; i++) {
    if (!patchButton[i].update(!digitalReadFast(PIN_PATCH_BUTTON[i]), ms)) continue;
    patch = patch / 8 * 8 + i;  // the buttons pick within the dial's group of 8
    shownKnob = -1;
    sendPatch();
    setMenu(Menu::PATCH);
  }

  if (dialPush.update(!digitalReadFast(PIN_DIAL_PUSH), ms)) {
    shownKnob = -1;
    setMenu(menu == Menu::PATCH ? Menu::CHANNEL : menu == Menu::CHANNEL ? Menu::TOUCH : Menu::PATCH);
  }
}

void updateKnobs(uint32_t ms) {
  for (int i = 0; i < 8; i++) {
    uint16_t value = i < 7 ? reading[1][9 + i] : uint16_t(analogRead(PIN_KNOB_8));
    if (KNOBS_REVERSED) value = 4095 - value;
    if (!knob[i].update(value)) continue;
    usbMIDI.sendControlChange(KNOB_CC[i], knob[i].value, settings.channel);
    shownKnob = i;
    shownKnobMs = ms;
    redraw = true;
  }
}

// ---- The screen -------------------------------------------------------------

void drawStatus() {
  char line[24];
  screen.clear();
  screen.text(0, 0, menu == Menu::PATCH ? "PATCH" : menu == Menu::CHANNEL ? "MIDI CHANNEL" : "TOUCH");
  if (menu == Menu::PATCH) {
    snprintf(line, sizeof line, "CH%d OCT%+d", settings.channel, octave);
    screen.textRight(128, 0, line);
  }

  if (shownKnob >= 0) {
    snprintf(line, sizeof line, "KNOB %d", shownKnob + 1);
    screen.text(0, 16, line, 2);
    snprintf(line, sizeof line, "%d", knob[shownKnob].value);
    screen.textRight(128, 16, line, 2);
    screen.box(0, 40, 128, 1);
    screen.box(0, 51, 128, 1);
    screen.box(0, 40, 1, 12);
    screen.box(127, 40, 1, 12);
    screen.box(2, 42, knob[shownKnob].value * 124 / 127, 8);
    return;
  }

  if (menu == Menu::TOUCH) {
    static const char* const NAMES[] = {"LIGHT", "NORMAL", "FIRM", "FIXED"};
    screen.text(0, 24, NAMES[settings.touch], 3);
  } else if (menu == Menu::CHANNEL) {
    snprintf(line, sizeof line, "%d", settings.channel);
    screen.text(0, 20, line, 4);
  } else {
    snprintf(line, sizeof line, "%02d", patch + 1);
    screen.text(0, 13, line, 4);
    const char* name = patch < int(sizeof PATCH_NAMES / sizeof *PATCH_NAMES) ? PATCH_NAMES[patch] : "";
    if (!*name) snprintf(line, sizeof line, "PATCH %d", patch + 1);
    screen.text(0, 48, *name ? name : line, 2);
  }
}

void drawCalibration() {
  char line[24];
  int done = 0, missing = -1;
  for (int k = 0; k < KEY_COUNT; k++) {
    if (keys.calibrationDone(k)) done++;
    else if (missing < 0) missing = k;
  }
  screen.clear();
  screen.text(0, 0, "PRESS EACH KEY FULLY");
  snprintf(line, sizeof line, "%d/%d", done, KEY_COUNT);
  screen.text(0, 14, line, 3);
  if (missing >= 0) snprintf(line, sizeof line, "NEXT IS KEY %d", missing + 1);
  else snprintf(line, sizeof line, "ALL DONE");
  screen.text(0, 44, line);
  screen.text(0, 56, "PUSH DIAL TO SAVE");
}

// Shows two lines at once, before the main loop has started.
void message(const char* top, const char* bottom) {
  screen.clear();
  screen.text(0, 16, top);
  screen.text(0, 32, bottom);
  while (screen.sendPiece()) {}
}

// ---- Calibration ------------------------------------------------------------

void startCalibration() {
  silence();
  message("CALIBRATING", "LET GO OF ALL KEYS");
  while (!digitalReadFast(PIN_DIAL_PUSH)) delay(10);
  delay(1500);
  uint16_t rest[KEY_COUNT];
  readRest(rest);
  keys.startCalibration(rest);
  dialPush.down = false;
  calibrating = redraw = true;
}

void startKeys() {
  uint16_t rest[KEY_COUNT];
  bool connected[KEY_COUNT];
  findSensors(connected);
  readRest(rest);
  keys.touch = Touch(settings.touch);
  keys.begin(rest, connected, settings.keys);
}

void runCalibration(uint32_t ms) {
  static uint32_t drawnMs = 0;
  if (ms - drawnMs >= 100) {
    drawnMs = ms;
    drawCalibration();
  }
  if (!dialPush.update(!digitalReadFast(PIN_DIAL_PUSH), ms)) return;
  keys.finishCalibration(settings.keys);
  saveSettings();
  message("SAVED", "LET GO OF ALL KEYS");
  delay(1000);
  startKeys();
  calibrating = false;
  redraw = true;
}

// ---- Testing over USB: Tools > Serial Monitor -------------------------------

void updateSerial(uint32_t ms) {
  if (Serial.available()) {
    const int c = Serial.read();
    if (c == 't') {
      testing = !testing;
      testMs = ms;
      scans = 0;
    }
    if (c == 'c' && !calibrating) startCalibration();
    if (c == '?' || c == 'h') Serial.println("t: show every reading, on or off.  c: calibrate the keys.");
  }
  if (!testing || ms - testMs < 500) return;
  Serial.printf("\n%lu scans a second\n", (unsigned long)(scans * 1000 / (ms - testMs)));
  testMs = ms;
  scans = 0;
  for (int k = 0; k < KEY_COUNT; k++) {
    Serial.printf("key %2d: %4u %3d%%%s%s", k + 1, keyReading(k), int(keys.position(k) * 100),
                  keys.working(k) ? "" : " NO SENSOR", k % 5 == 4 ? "\n" : "   ");
  }
  for (int i = 0; i < 8; i++) Serial.printf("knob %d: %3d   ", i + 1, knob[i].value);
  Serial.printf("\nbuttons:");
  for (int i = 0; i < 8; i++) Serial.printf(" %d", patchButton[i].down);
  Serial.printf("  octave: %d %d  dial push: %d\n", octaveDown.down, octaveUp.down, dialPush.down);
}

// ---- Start and run ----------------------------------------------------------

void reportKeys() {
  char line[24] = "";
  int faults = 0, uncalibrated = 0;
  for (int k = 0; k < KEY_COUNT; k++) {
    if (!keys.working(k)) {
      faults++;
      const size_t used = strlen(line);
      if (used < 17) snprintf(line + used, sizeof line - used, "%d ", k + 1);
    } else if (!keys.isCalibrated(k)) {
      uncalibrated++;
    }
  }
  if (faults == KEY_COUNT) message("NO SENSORS FOUND", "CHECK REGULATOR");
  else if (faults) message("CHECK THESE KEYS", line);
  else if (uncalibrated) message("NOT CALIBRATED YET", "SEE README");
  else return;
  delay(3000);
}

void setup() {
  for (const uint8_t pin : PIN_MUX_SELECT) pinMode(pin, OUTPUT);
  for (const uint8_t pin : PIN_PATCH_BUTTON) pinMode(pin, INPUT_PULLUP);
  for (const uint8_t pin : {PIN_DIAL_A, PIN_DIAL_B, PIN_DIAL_PUSH, PIN_OCTAVE_DOWN, PIN_OCTAVE_UP}) {
    pinMode(pin, INPUT_PULLUP);
  }
  pinMode(PIN_KNOB_8, INPUT_DISABLE);
  analogReadResolution(12);
  analogReadAveraging(4);
  Serial.begin(115200);
  delay(300);  // lets the sensors and the screen start

  loadSettings();
  screen.begin();
  if (!digitalReadFast(PIN_DIAL_PUSH)) {  // hold the dial down while plugging in
    startCalibration();
    return;
  }
  startKeys();
  reportKeys();
}

void loop() {
  scan();
  const uint32_t ms = millis();

  if (calibrating) {
    dialClicks = 0;
    runCalibration(ms);
  } else {
    updateButtons(ms);
    if (dialClicks) turnDial(dialClicks);
    dialClicks = 0;
    updateKnobs(ms);
    if (patchWaiting && ms - patchMs >= 150) sendPatch();
    if (menu != Menu::PATCH && ms - menuMs > 6000) setMenu(Menu::PATCH);
    if (shownKnob >= 0 && ms - shownKnobMs > 1500) {
      shownKnob = -1;
      redraw = true;
    }
    if (redraw && !calibrating) drawStatus();
    redraw = false;
  }

  usbMIDI.send_now();
  while (usbMIDI.read()) {}  // nothing to receive, but it must be emptied
  updateSerial(ms);
  // The screen waits while a key is on its way down, to time the press well, but
  // not for ever, since a finger may be resting on a key.
  static uint32_t screenMs = 0;
  if (!keys.anyMoving() || ms - screenMs > 30) {
    screen.sendPiece();
    screenMs = ms;
  }
}
