// A small driver for a 128 x 64 I2C OLED with an SH1106 or SSD1306 chip.
// It sends the picture in small pieces between key scans, because sending it all
// at once would freeze the keys for about 25 ms.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <string.h>

#include "Config.h"
#include "Font.h"

class Screen {
 public:
  static constexpr int WIDTH = 128, HEIGHT = 64;
  bool found = false;

  void begin() {
    Wire.begin();
    Wire.setClock(400000);
    for (const uint8_t tryAddress : {0x3C, 0x3D}) {
      Wire.beginTransmission(tryAddress);
      if (Wire.endTransmission() == 0) {
        address = tryAddress;
        found = true;
        break;
      }
    }
    if (!found) return;  // the keyboard still plays without its screen
    const uint8_t across = SCREEN_UPSIDE_DOWN ? 0xA0 : 0xA1, down = SCREEN_UPSIDE_DOWN ? 0xC0 : 0xC8;
    const uint8_t setup[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, across, down,
                             0xDA, 0x12, 0x81, 0x90, 0xD9, 0x22, 0xDB, 0x35, 0xA4, 0xA6};
    command(setup, sizeof setup);
    // Each chip has its own way to switch on the screen's power.
    const uint8_t powerSh1106[] = {0xAD, 0x8B}, powerSsd1306[] = {0x8D, 0x14, 0x20, 0x02};
    if (SCREEN_IS_SSD1306) command(powerSsd1306, sizeof powerSsd1306);
    else command(powerSh1106, sizeof powerSh1106);
    memset(shown, 0xFF, sizeof shown);  // unknown, so every piece is sent
    clear();
    while (sendPiece()) {}
    const uint8_t on = 0xAF;
    command(&on, 1);
  }

  void clear() { memset(picture, 0, sizeof picture); }

  void box(int x, int y, int w, int h) {
    for (int i = x; i < x + w; i++) {
      for (int j = y; j < y + h; j++) dot(i, j);
    }
  }

  // Letters are 5 x 7 dots times size, with 1 between them.
  void text(int x, int y, const char* s, int size = 1) {
    for (; *s; s++, x += 6 * size) {
      const char c = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;
      if (c < ' ' || c > '_') continue;
      for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 7; j++) {
          if (FONT[c - ' '][i] >> j & 1) box(x + i * size, y + j * size, size, size);
        }
      }
    }
  }

  static int textWidth(const char* s, int size = 1) { return int(strlen(s)) * 6 * size - size; }

  void textRight(int right, int y, const char* s, int size = 1) { text(right - textWidth(s, size), y, s, size); }

  // Sends one changed piece, in about half a millisecond. False if all is shown.
  bool sendPiece() {
    if (!found) return false;
    for (int n = 0; n < PIECES; n++) {
      const int piece = next;
      next = (next + 1) % PIECES;
      const int at = piece * PIECE;
      if (memcmp(picture + at, shown + at, PIECE) == 0) continue;
      const int column = at % WIDTH + (SCREEN_IS_SSD1306 ? 0 : 2);
      const uint8_t place[] = {uint8_t(0xB0 | at / WIDTH), uint8_t(column & 15), uint8_t(0x10 | column >> 4)};
      command(place, sizeof place);
      Wire.beginTransmission(address);
      Wire.write(0x40);
      Wire.write(picture + at, PIECE);
      Wire.endTransmission();
      memcpy(shown + at, picture + at, PIECE);
      return true;
    }
    return false;
  }

 private:
  static constexpr int PIECE = 16, PIECES = WIDTH * HEIGHT / 8 / PIECE;
  uint8_t address = 0;
  int next = 0;
  uint8_t picture[WIDTH * HEIGHT / 8] = {}, shown[WIDTH * HEIGHT / 8] = {};

  void dot(int x, int y) {
    if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT) picture[y / 8 * WIDTH + x] |= uint8_t(1 << y % 8);
  }

  void command(const uint8_t* bytes, size_t count) {
    Wire.beginTransmission(address);
    Wire.write(0x00);
    Wire.write(bytes, count);
    Wire.endTransmission();
  }
};
