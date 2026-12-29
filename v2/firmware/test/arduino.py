"""Prepares the sketch as the Arduino IDE does: it declares every function just
before the first one, which fails if a type they use comes later."""
import re
source = open("../Haptos61/Haptos61.ino").read()
heads = [m for m in re.finditer(r"^([A-Za-z_][\w:<>& *]*?\b\w+\([^;{}]*\)) \{$", source, re.M)]
declared = "".join(m.group(1) + ";\n" for m in heads)
first = heads[0].start()
line = source[:first].count("\n") + 1
name = '"Haptos61.ino"'
open("build/arduino.cpp", "w").write(f"#line 1 {name}\n{source[:first]}{declared}#line {line} {name}\n{source[first:]}")
print(len(heads), "functions declared")
