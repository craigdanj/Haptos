#pragma once
#include "Arduino.h"
// I2C with an SH1106 screen on it: 132 columns of memory, the glass shows 2 to 129.
struct WireBus {
  int address = 0; std::vector<uint8_t> bytes;
  void begin() {}
  void setClock(int) {}
  void beginTransmission(int a) { address = a; bytes.clear(); }
  void write(uint8_t b) { bytes.push_back(b); }
  void write(const uint8_t* p, size_t n) { bytes.insert(bytes.end(), p, p + n); if (bytes.size() > 32) abort(); }
  int endTransmission() {
    const int us = int((bytes.size() + 1) * 9 / 0.4);
    pass(us);
    if (us > world.longestWait) world.longestWait = us;
    if (!world.screenFitted || address != 0x3C) return 2;
    if (bytes.empty()) return 0;
    if (bytes[0] == 0x40) {
      for (size_t i = 1; i < bytes.size(); i++) if (world.column < 132) world.glass[world.page][world.column++] = bytes[i];
    } else for (size_t i = 1; i < bytes.size(); i++) {
      const uint8_t c = bytes[i];
      if (c == 0xD5 || c == 0xA8 || c == 0xD3 || c == 0xAD || c == 0xDA || c == 0x81 || c == 0xD9 || c == 0xDB) i++;
      else if (c >= 0xB0 && c <= 0xB7) world.page = c & 7;
      else if (c < 0x10) world.column = (world.column & 0xF0) | c;
      else if (c < 0x20) world.column = (world.column & 0x0F) | (c & 15) << 4;
      else if (c == 0xAF) world.lit = true;
      else if (c == 0xAE) world.lit = false;
    }
    return 0;
  }
};
extern WireBus Wire;
