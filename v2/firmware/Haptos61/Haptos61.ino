// Firmware for Haptos 61, a 61-key MIDI keyboard, for a Teensy 4.0.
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
enum class Menu : uint8_t { PATCH, OCTAVE, CHANNEL, TOUCH };

static_assert(sizeof(Settings) <= 1080, "The Teensy 4.0 remembers 1080 bytes");

constexpr uint32_t SETTINGS_VERSION = 0x48363101;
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
Button dialPush, button[8];
Slider control[16];  // knobs 1 to 8, then faders 1 to 8

Menu menu = Menu::PATCH;
uint32_t menuMs = 0;

int patch = 0;  // 0 to 127
bool patchWaiting = false;
uint32_t patchMs = 0;

// The dial acts when it is let go, because holding it down stops every note.
uint32_t dialDownMs = 0;
bool dialHeld = false;
constexpr uint32_t HOLD_MS = 1000;

int octave = 0;
// As far as the octave can move with every key still a MIDI note, 0 to 127.
constexpr int LOWEST_OCTAVE = -(LOWEST_NOTE / 12);
constexpr int HIGHEST_OCTAVE = (127 - LOWEST_NOTE - (KEY_COUNT - 1)) / 12;
static_assert(LOWEST_NOTE >= 0 && LOWEST_NOTE + KEY_COUNT <= 128, "Every key must be a MIDI note");
// The note and channel each key is sounding, so a note always stops, even if the
// octave or channel changes while the key is down. Channel 0 is silent.
struct Sounding { uint8_t note, channel; } sounding[KEY_COUNT];

int shownControl = -1;
uint32_t shownControlMs = 0;
bool showStopped = false;
uint32_t stoppedMs = 0;

bool calibrating = false;
bool redraw = true;
bool testing = false;
uint32_t testMs = 0, scans = 0;

constexpr int MUX_CHANNELS = 16;
uint16_t keyReading[KEY_COUNT], controlReading[MUX_CHANNELS];
int dialClicks = 0;

// ---- Reading the sensors, knobs and faders ----------------------------------

void selectChannel(int channel) {
  for (int bit = 0; bit < 4; bit++) digitalWriteFast(PIN_MUX_SELECT[bit], channel >> bit & 1);
}

void useKeyReading(int key, uint16_t value, uint32_t us) {
  if (calibrating) {
    keys.calibrationSample(key, value);
    return;
  }
  const KeyEvent event = keys.sample(key, value, us);
  if (event.type == KeyEvent::ON) {
    const int note = LOWEST_NOTE + key + 12 * octave;
    sounding[key] = {uint8_t(note), settings.channel};
    usbMIDI.sendNoteOn(note, event.velocity, settings.channel);
  } else if (event.type == KeyEvent::OFF && sounding[key].channel) {
    usbMIDI.sendNoteOff(sounding[key].note, 0, sounding[key].channel);
    sounding[key].channel = 0;
  }
}

// Reads every key, and half of the knobs and faders, which can wait their turn.
void scan() {
  for (int channel = 0; channel < MUX_CHANNELS; channel++) {
    selectChannel(channel);
    delayMicroseconds(8);  // lets the voltages settle
    for (int key = channel; key < KEY_COUNT; key += MUX_CHANNELS) {
      const uint32_t us = micros();
      keyReading[key] = uint16_t(analogRead(PIN_KEY_MUX[key / MUX_CHANNELS]));
      useKeyReading(key, keyReading[key], us);
    }
    if ((channel + scans) % 2 == 0) controlReading[channel] = uint16_t(analogRead(PIN_CONTROL_MUX));
    // The dial's contacts change quickly, so look at them 16 times a scan.
    dialClicks += dial.update(digitalReadFast(PIN_DIAL_A), digitalReadFast(PIN_DIAL_B));
  }
  scans++;
}

// Averages every sensor with the keys at rest, over about 60 ms.
void readRest(uint16_t rest[KEY_COUNT]) {
  uint32_t sum[KEY_COUNT] = {};
  constexpr int TIMES = 64;
  for (int n = 0; n < TIMES; n++) {
    for (int channel = 0; channel < MUX_CHANNELS; channel++) {
      selectChannel(channel);
      delayMicroseconds(8);
      for (int key = channel; key < KEY_COUNT; key += MUX_CHANNELS) {
        sum[key] += uint32_t(analogRead(PIN_KEY_MUX[key / MUX_CHANNELS]));
      }
    }
  }
  for (int k = 0; k < KEY_COUNT; k++) rest[k] = uint16_t(sum[k] / TIMES);
}

// A sensor holds its voltage against the Teensy's weak pull-down resistor, about
// 100k. A wire that is not connected cannot, and falls to 0. Never pull up here:
// 3.3 V is more than the sensors' output pins may be given.
void findSensors(bool connected[KEY_COUNT]) {
  for (const uint8_t pin : PIN_KEY_MUX) pinMode(pin, INPUT_PULLDOWN);
  for (int k = 0; k < KEY_COUNT; k++) {
    selectChannel(k % MUX_CHANNELS);
    delayMicroseconds(200);
    connected[k] = analogRead(PIN_KEY_MUX[k / MUX_CHANNELS]) > Keys::WIRE_MIN;
  }
  for (const uint8_t pin : PIN_KEY_MUX) pinMode(pin, INPUT_DISABLE);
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
  shownControl = -1;
  showStopped = false;
  if (menu == Menu::OCTAVE) {
    octave = constrain(octave + clicks, LOWEST_OCTAVE, HIGHEST_OCTAVE);
  } else if (menu == Menu::CHANNEL) {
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

void updateButtons(uint32_t ms) {
  for (int i = 0; i < 8; i++) {
    if (!button[i].update(!digitalReadFast(PIN_BUTTON[i]), ms)) continue;
    patch = patch / 8 * 8 + i;  // the buttons pick within the dial's group of 8
    shownControl = -1;
    showStopped = false;
    sendPatch();
    setMenu(Menu::PATCH);
  }

  const bool wasDown = dialPush.down;
  if (dialPush.update(!digitalReadFast(PIN_DIAL_PUSH), ms)) {
    dialDownMs = ms;
    dialHeld = false;
  } else if (dialPush.down && !dialHeld && ms - dialDownMs >= HOLD_MS) {
    dialHeld = true;
    silence();
    shownControl = -1;
    showStopped = redraw = true;
    stoppedMs = ms;
  } else if (wasDown && !dialPush.down && !dialHeld) {
    shownControl = -1;
    showStopped = false;
    setMenu(menu == Menu::TOUCH ? Menu::PATCH : Menu(uint8_t(menu) + 1));
  }
}

void updateControls(uint32_t ms) {
  for (int i = 0; i < 16; i++) {
    if ((i + scans) % 2 == 0) continue;  // not read in the scan that just ended
    const bool isFader = i >= 8;
    uint16_t value = controlReading[i];
    if (isFader ? FADERS_REVERSED : KNOBS_REVERSED) value = 4095 - value;
    if (!control[i].update(value)) continue;
    usbMIDI.sendControlChange(isFader ? FADER_CC[i - 8] : KNOB_CC[i], control[i].value, settings.channel);
    shownControl = i;
    shownControlMs = ms;
    redraw = true;
  }
}

// ---- The screen -------------------------------------------------------------

void drawStatus() {
  static const char* const NOTE_NAMES[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  char line[24];
  screen.clear();
  screen.text(0, 0, menu == Menu::PATCH ? "PATCH" : menu == Menu::OCTAVE ? "OCTAVE" : menu == Menu::CHANNEL ? "MIDI CHANNEL" : "TOUCH");
  if (menu == Menu::PATCH) {
    snprintf(line, sizeof line, "CH%d OCT%+d", settings.channel, octave);
    screen.textRight(128, 0, line);
  }

  if (showStopped) {
    screen.text(0, 24, "NOTES OFF", 2);
    return;
  }

  if (shownControl >= 0) {
    const int value = control[shownControl].value;
    snprintf(line, sizeof line, "%s %d", shownControl < 8 ? "KNOB" : "FADER", shownControl % 8 + 1);
    screen.text(0, 16, line, 2);
    snprintf(line, sizeof line, "%d", value);
    screen.textRight(128, 16, line, 2);
    screen.box(0, 40, 128, 1);
    screen.box(0, 51, 128, 1);
    screen.box(0, 40, 1, 12);
    screen.box(127, 40, 1, 12);
    screen.box(2, 42, value * 124 / 127, 8);
    return;
  }

  if (menu == Menu::TOUCH) {
    static const char* const NAMES[] = {"LIGHT", "NORMAL", "FIRM", "FIXED"};
    screen.text(0, 24, NAMES[settings.touch], 3);
  } else if (menu == Menu::OCTAVE) {
    snprintf(line, sizeof line, octave ? "%+d" : "%d", octave);
    screen.text(0, 13, line, 4);
    const int low = LOWEST_NOTE + 12 * octave;  // C4 is middle C
    snprintf(line, sizeof line, "%s%d TO %s%d", NOTE_NAMES[low % 12], low / 12 - 1,
             NOTE_NAMES[(low + KEY_COUNT - 1) % 12], (low + KEY_COUNT - 1) / 12 - 1);
    screen.text(0, 48, line, 2);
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
  dialPush.down = dialHeld = false;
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
  dialHeld = true;  // letting go of this push does nothing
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
    Serial.printf("key %2d: %4u %3d%%%s%s", k + 1, keyReading[k], int(keys.position(k) * 100),
                  keys.working(k) ? "" : " NO SENSOR", k % 5 == 4 || k == KEY_COUNT - 1 ? "\n" : "   ");
  }
  for (int i = 0; i < 16; i++) {
    Serial.printf("%s %d: %3d%s", i < 8 ? "knob" : "fader", i % 8 + 1, control[i].value, i % 8 == 7 ? "\n" : "   ");
  }
  Serial.printf("buttons:");
  for (int i = 0; i < 8; i++) Serial.printf(" %d", button[i].down);
  Serial.printf("  dial push: %d\n", dialPush.down);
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
  if (faults == KEY_COUNT) message("NO SENSORS FOUND", "CHECK 5V AND GROUND");
  else if (faults) message("CHECK THESE KEYS", line);
  else if (uncalibrated) message("NOT CALIBRATED YET", "SEE README");
  else return;
  delay(3000);
}

void setup() {
  for (const uint8_t pin : PIN_MUX_SELECT) pinMode(pin, OUTPUT);
  for (const uint8_t pin : PIN_BUTTON) pinMode(pin, INPUT_PULLUP);
  for (const uint8_t pin : {PIN_DIAL_A, PIN_DIAL_B, PIN_DIAL_PUSH}) pinMode(pin, INPUT_PULLUP);
  pinMode(PIN_CONTROL_MUX, INPUT_DISABLE);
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
    updateControls(ms);
    if (patchWaiting && ms - patchMs >= 150) sendPatch();
    if (menu != Menu::PATCH && ms - menuMs > 6000) setMenu(Menu::PATCH);
    if (shownControl >= 0 && ms - shownControlMs > 1500) {
      shownControl = -1;
      redraw = true;
    }
    if (showStopped && ms - stoppedMs > 1500) {
      showStopped = false;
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
