#!/bin/sh
# Tests the firmware on this computer, with no Teensy needed.
cd "$(dirname "$0")" && mkdir -p build && python3 arduino.py &&
c++ -std=gnu++17 -O2 -Wall -Wextra -Wno-format-security -Imock -I../Haptos61 test.cpp -o build/test && ./build/test
