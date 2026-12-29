#pragma once
#include "Arduino.h"
struct EepromStore {
  template <class T> void get(int at, T& v) { memcpy((void*)&v, world.eeprom + at, sizeof v); }
  template <class T> void put(int at, const T& v) { if (at + sizeof v > sizeof world.eeprom) abort(); memcpy(world.eeprom + at, &v, sizeof v); }
};
extern EepromStore EEPROM;
