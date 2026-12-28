// Everything you are likely to change is in this file.
#pragma once
#include <stdint.h>

// ---- What it sends ---------------------------------------------------------

// The MIDI note of the lowest key with the octave at 0. 48 is C3 (60 is middle C).
constexpr int LOWEST_NOTE = 48;

// The control number (CC) each knob sends, left to right. 20 to 27 mean nothing
// in the MIDI standard, so they never clash. Use MIDI learn in the synth.
constexpr uint8_t KNOB_CC[8] = {20, 21, 22, 23, 24, 25, 26, 27};

// Names the screen shows for the first patches. These are only labels: the synth
// decides what each patch number plays. "" shows PATCH and its number.
// Up to 10 letters each, for example "WARM TINE". You can add more than 8.
constexpr const char* PATCH_NAMES[] = {"", "", "", "", "", "", "", ""};

// ---- How the keys feel -----------------------------------------------------

// Where in a key's travel things happen: 0 is up, 1 is fully down.
constexpr float PRESS_START = 0.20f;  // the speed measurement starts here
constexpr float PRESS_ON = 0.60f;     // the note plays here
constexpr float PRESS_OFF = 0.40f;    // the note stops here on the way up

// A key pressed all the way in this many milliseconds plays at 127, or at 1.
constexpr float FASTEST_MS = 5.0f;
constexpr float SLOWEST_MS = 120.0f;

// ---- If something is wired or made differently ------------------------------

constexpr bool DIAL_REVERSED = false;       // the patch dial counts the wrong way
constexpr bool KNOBS_REVERSED = false;      // all the knobs work backwards
constexpr bool SCREEN_IS_SSD1306 = false;   // picture shifted 2 dots sideways, or garbage at the edge
constexpr bool SCREEN_UPSIDE_DOWN = false;

// ---- Pins, as in the Build it steps -----------------------------------------

constexpr uint8_t PIN_MUX_SELECT[4] = {2, 3, 4, 5};  // S0 to S3 of both multiplexers
constexpr uint8_t PIN_MUX_1 = 14;                    // SIG of multiplexer 1: keys 1 to 16
constexpr uint8_t PIN_MUX_2 = 15;                    // SIG of multiplexer 2: keys 17 to 25, knobs 1 to 7
constexpr uint8_t PIN_KNOB_8 = 16;
constexpr uint8_t PIN_DIAL_A = 6;
constexpr uint8_t PIN_DIAL_B = 7;
constexpr uint8_t PIN_DIAL_PUSH = 8;
constexpr uint8_t PIN_PATCH_BUTTON[8] = {9, 10, 11, 12, 17, 20, 21, 22};
constexpr uint8_t PIN_OCTAVE_DOWN = 23;
constexpr uint8_t PIN_OCTAVE_UP = 1;
// The screen uses the Teensy's own I2C pins: SDA 18, SCL 19.
