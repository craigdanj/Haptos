// Everything you are likely to change is in this file.
#pragma once
#include <stdint.h>

// ---- What it sends ---------------------------------------------------------

// The MIDI note of the lowest key with the octave at 0. 36 is C2 (60 is middle C, C4).
constexpr int LOWEST_NOTE = 36;

// The control number (CC) each knob and fader sends, left to right. The MIDI
// standard gives none of these a meaning, so they do nothing until you choose
// what they control, with MIDI learn in the synth or music program.
constexpr uint8_t KNOB_CC[8] = {20, 21, 22, 23, 24, 25, 26, 27};
constexpr uint8_t FADER_CC[8] = {102, 103, 104, 105, 106, 107, 108, 109};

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

// The gap from the magnet to the chip inside the sensor with the key up, and how
// far the magnet comes down, in millimeters. They follow the 3D design.
constexpr float WHITE_GAP_MM = 6.65f, WHITE_TRAVEL_MM = 3.63f;
constexpr float BLACK_GAP_MM = 7.65f, BLACK_TRAVEL_MM = 4.53f;

// ---- If something is wired or made differently ------------------------------

constexpr bool DIAL_REVERSED = false;       // the dial counts the wrong way
constexpr bool KNOBS_REVERSED = false;      // all the knobs work backwards
constexpr bool FADERS_REVERSED = false;     // all the faders work upside down
constexpr bool SCREEN_IS_SSD1306 = false;   // picture shifted 2 dots sideways, or garbage at the edge
constexpr bool SCREEN_UPSIDE_DOWN = false;

// ---- Pins, as in the Build it steps -----------------------------------------

constexpr uint8_t PIN_MUX_SELECT[4] = {2, 3, 4, 5};         // S0 to S3 of all five multiplexers
constexpr uint8_t PIN_KEY_MUX[4] = {14, 15, 16, 17};        // SIG of 1 to 4: keys 1-16, 17-32, 33-48, 49-61
constexpr uint8_t PIN_CONTROL_MUX = 22;                     // SIG of 5: knobs 1-8, then faders 1-8
constexpr uint8_t PIN_DIAL_A = 6;
constexpr uint8_t PIN_DIAL_B = 7;
constexpr uint8_t PIN_DIAL_PUSH = 8;
constexpr uint8_t PIN_BUTTON[8] = {9, 10, 11, 12, 20, 21, 23, 1};
// The screen uses the Teensy's own I2C pins: SDA 18, SCL 19.
