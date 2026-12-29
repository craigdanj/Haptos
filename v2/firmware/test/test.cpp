// Runs the real sketch on a simulated keyboard. See run.sh.
#include "Arduino.h"
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
World world; MidiPort usbMIDI; SerialPort Serial;
#include "Wire.h"
#include "EEPROM.h"
WireBus Wire; EepromStore EEPROM;
#include "build/arduino.cpp"  // the sketch, as the Arduino IDE prepares it

static int faults = 0;
#define CHECK(x, ...) do { if (!(x)) { faults++; printf("    FAILED line %d: %s  ", __LINE__, #x); printf("" __VA_ARGS__); puts(""); } } while (0)

static void run(double ms) { const double end = world.us + ms * 1000; while (world.us < end) loop(); }
static void clear() { world.sent.clear(); }
static int count(char t) { int n = 0; for (auto& m : world.sent) n += m.type == t; return n; }
static double now() { return world.us / 1000; }

// One key: starts at t0 ms, takes `down` ms to reach the bottom, stays, and comes up.
struct Stroke { int key; double t0, down, hold, up; double depth = 1; double from = 0; };
static std::vector<Stroke> strokes;
static double pressOf(int k) {
  double p = 0;
  for (auto& s : strokes) if (s.key == k) {
    const double t = now() - s.t0;
    if (t < 0) continue;
    if (t < s.down) p = s.from + (s.depth - s.from) * t / s.down;
    else if (t < s.down + s.hold) p = s.depth;
    else if (t < s.down + s.hold + s.up) p = s.depth * (1 - (t - s.down - s.hold) / s.up);
    else p = 0;
  }
  return p;
}
static void vary(int seed) {  // real sensors, magnets and glue differ
  srand(seed);
  for (int k = 0; k < 61; k++) {
    world.quiet[k] = 0.94 + rand() % 161 / 1000.0;
    world.gain[k] = (seed % 2 ? -1 : 1) * 0.011 * (0.75 + rand() % 51 / 100.0);
  }
}
static void tap(int pin, double ms = 60) {  // with contact bounce
  const double t = now();
  world.tick = [=] { const double x = now() - t; world.low[pin] = x < ms && !(x > 0.4 && x < 0.9) && !(x > 1.5 && x < 1.8); };
  run(ms + 40); world.tick = [] {};
}
static void turn(int clicks, double msPerClick) {  // A leads B clockwise
  static const int CW[4][2] = {{1, 0}, {1, 1}, {0, 1}, {0, 0}};
  for (int c = 0; c < abs(clicks); c++) for (int q = 0; q < 4; q++) {
    const int* s = clicks > 0 ? CW[q] : CW[(6 - q) % 4];
    const double t = now(); const bool a = q == 3 ? 0 : s[0], b = q == 3 ? 0 : s[1];
    const bool wasA = world.low[6], wasB = world.low[7];
    world.tick = [=] { const bool bounce = now() - t > .1 && now() - t < .25; world.low[6] = bounce ? wasA : a; world.low[7] = bounce ? wasB : b; };
    run(msPerClick / 4);
  }
  world.tick = [] {}; world.low[6] = world.low[7] = 0;
}
static void picture(const char* name) {
  run(200);
  char path[200]; snprintf(path, sizeof path, "build/%s.pbm", name);
  FILE* f = fopen(path, "w"); fprintf(f, "P1\n128 64\n");
  for (int y = 0; y < 64; y++) { for (int x = 0; x < 128; x++) fprintf(f, "%d ", world.glass[y / 8][x + 2] >> y % 8 & 1); fputs("\n", f); }
  fclose(f);
}
static void calibrate(int skip = -1) {
  strokes.clear(); world.press = pressOf;
  const double start = now(); world.low[8] = 1; bool held = true; world.tick = [&] { if (held && now() > start + 900) { world.low[8] = 0; held = false; } };
  setup(); world.tick = [] {};
  run(100);
  for (int k = 0; k < 61; k++) if (k != skip) strokes.push_back({k, now() + 50 + k * 100, 40, 30, 20});
  run(4500); picture("calibrating"); run(2500);
  CHECK(world.sent.size() == 1, "calibration sent %zu messages", world.sent.size());
  tap(8); run(1500); clear(); strokes.clear();
  world.low[8] = 0; run(300); CHECK(world.sent.empty() && menu == Menu::PATCH, "the push that saves did something else");
}
static void play(int k, double down, double hold = 60, double up = 40) { strokes.push_back({k, now() + 20, down, hold, up}); run(20 + down + hold + up + 30); }
static int velocity(int k, double down) { clear(); play(k, down); for (auto& m : world.sent) if (m.type == 'N') return m.b; return -1; }

static void everyKey() {
  setup(); CHECK(world.sent.empty(), "sent something at power-up"); run(300); picture("patch");
  double worst = 0;
  for (int k = 0; k < 61; k++) {
    clear(); play(k, 20);
    CHECK(world.sent.size() == 2 && count('N') == 1 && count('F') == 1, "key %d sent %zu", k + 1, world.sent.size());
    if (world.sent.size() == 2) {
      CHECK(world.sent[0].a == 36 + k && world.sent[1].a == 36 + k && world.sent[0].channel == 1);
      const double due = strokes.back().t0 + 0.6 * 20; worst = fmax(worst, fabs(world.sent[0].ms - due));
    }
  }
  CHECK(worst < 3, "%.2f ms from due", worst);
  printf("    notes start within %.2f ms of the 60%% point\n", worst);
}
static void velocities() {
  setup(); double error = 0;
  for (int k : {0, 1, 15, 16, 30, 47, 48, 58, 60}) {
    int last = 128;
    for (double ms : {3., 5., 8., 12., 20., 35., 60., 90., 120., 200.}) {
      const int v = velocity(k, ms), want = int(1.5 + 126 * fmin(1, fmax(0, log(ms / 120) / log(5. / 120))));
      CHECK(v >= 1 && v <= 127 && v <= last + 4, "key %d %.0f ms gave %d after %d", k + 1, ms, v, last);
      last = v; error = fmax(error, fabs(v - want));
      if (k == 30) printf("    %3.0f ms press: %3d (ideal %3d)\n", ms, v, want);
    }
  }
  CHECK(error <= 14, "off by %.0f", error); printf("    furthest from ideal on nine keys: %.0f of 127\n", error);
}
static void quiet() {
  setup();
  for (int k = 0; k < 61; k++) if (k % 2 == 0) strokes.push_back({k, now() + 10, 15, 20000, 30});
  world.noise = 8; run(20000);
  CHECK(count('N') == 31 && count('F') == 0, "%d on, %d off", count('N'), count('F'));
  run(2000); CHECK(count('N') == 31 && count('F') == 31); clear();
  // Everything warms up: readings drift by 60 in 3 minutes.
  const double t = now(); double base[61]; memcpy(base, world.quiet, sizeof base);
  world.tick = [&] { for (int k = 0; k < 61; k++) world.quiet[k] = base[k] + 0.05 * fmin(1, (now() - t) / 180000); };
  run(180000); CHECK(world.sent.empty(), "%zu messages while idle", world.sent.size());
  const int v = velocity(7, 20); CHECK(v > 50 && v < 85, "velocity %d after drift", v);
}
static void repeats() {
  setup(); const double t = now() + 20;
  strokes = {{12, t, 15, 30, 40}};  // comes up only to 30%, then down again
  world.press = [=](int k) { if (k != 12) return 0.0; const double x = now() - t; if (x < 0) return 0.0; if (x > 600) return 0.0;
    const double c = fmod(x, 100); return x < 15 ? x / 15 : c < 50 ? 1.0 : c < 75 ? 1 - .7 * (c - 50) / 25 : .3 + .7 * (c - 75) / 25; };
  run(800);
  CHECK(count('N') == 6 || count('N') == 7, "%d notes", count('N')); CHECK(count('N') == count('F'));
  for (auto& m : world.sent) if (m.type == 'N') CHECK(m.b > 20, "velocity %d", m.b);
  // Resting a finger part-way down must not make the next hit soft.
  clear(); const double r = now();
  world.press = [=](int k) { const double x = now() - r; return k != 5 ? 0.0 : x < 1000 ? .3 : x < 1010 ? .3 + .07 * (x - 1000) : x < 1100 ? 1.0 : 0.0; };
  run(1200); CHECK(count('N') == 1); if (count('N')) CHECK(world.sent[0].b > 60, "velocity %d", world.sent[0].b);
  clear(); const double q = now();
  world.press = [=](int k) { return k == 5 ? .3 : 0.0; }; run(200); shownControl = 2; shownControlMs = millis(); redraw = true; run(500);
  int same = 0; for (int i = 0; i < 1024; i++) same += world.glass[i / 128][i % 128 + 2] != 0; CHECK(same > 200, "the screen must still update: %d", same); (void)q;
}
static void tapDial() { tap(8); }
static void octaves() {
  setup(); tapDial(); CHECK(menu == Menu::OCTAVE);
  strokes.push_back({0, now() + 10, 15, 700, 20}); run(60); turn(1, 40); run(800);
  CHECK(world.sent.size() == 2 && world.sent[0].a == 36 && world.sent[1].a == 36, "held note must stop as it began");
  clear(); play(0, 15); CHECK(world.sent[0].a == 48); picture("octave");
  turn(9, 20); clear(); play(60, 15); CHECK(world.sent[0].a == 120, "%d", world.sent[0].a); play(0, 15); CHECK(world.sent[2].a == 60);
  picture("octave-top");
  turn(-12, 20); clear(); play(0, 15); CHECK(world.sent[0].a == 0, "%d", world.sent[0].a); play(60, 15); CHECK(world.sent[2].a == 60);
  picture("octave-bottom");
  CHECK(count('P') == 0, "the octave menu changed the patch");
  run(7000); CHECK(menu == Menu::PATCH); clear(); play(12, 15); CHECK(world.sent[0].a == 12, "the octave stays when the menu closes");
}
// Holding the dial for a second stops every note, whatever the menu shows.
static void stopAll() {
  setup();
  strokes.push_back({3, now() + 5, 15, 3000, 20}); strokes.push_back({40, now() + 5, 15, 3000, 20}); run(60);
  tapDial(); tapDial(); turn(4, 40);  // the channel changes while the notes sound
  clear(); world.low[8] = 1; run(900); CHECK(world.sent.empty(), "too soon"); run(200);
  CHECK(count('F') == 2 && count('C') == 1 && world.sent.back().a == 123 && world.sent.back().b == 0);
  for (auto& m : world.sent) if (m.type == 'F') CHECK((m.a == 39 || m.a == 76) && m.channel == 1, "note %d channel %d", m.a, m.channel);
  picture("stopped"); run(3000); CHECK(count('C') == 1, "sent once a hold");
  world.low[8] = 0; run(100); CHECK(menu == Menu::CHANNEL, "letting go moved the menu"); run(1000);
  CHECK(count('F') == 2, "a stopped note was stopped twice"); clear(); play(3, 15); CHECK(world.sent.size() == 2 && world.sent[0].a == 39 && world.sent[0].channel == 5);
}
static void patches() {
  setup(); const int pins[] = {9, 10, 11, 12, 20, 21, 23, 1};
  for (int i = 0; i < 8; i++) { clear(); tap(pins[i]); CHECK(world.sent.size() == 1 && world.sent[0].type == 'P' && world.sent[0].a == i, "button %d", i + 1); }
  for (double speed : {120., 40., 12.}) {
    clear(); turn(5, speed); run(300); CHECK(world.sent.back().a == 12, "%.0f ms clicks: %d", speed, world.sent.back().a);
    if (speed < 100) CHECK(count('P') == 1, "%d changes sent while turning", count('P'));
    clear(); turn(-5, speed); run(300); CHECK(world.sent.back().a == 7, "%d", world.sent.back().a);
  }
  turn(4, 40); run(300); clear(); tap(9); CHECK(world.sent[0].a == 8, "buttons stay in the dial's group");
  turn(-30, 20); run(300); CHECK(world.sent.back().a == 0); turn(140, 12); run(300); CHECK(world.sent.back().a == 127, "%d", world.sent.back().a);
  picture("patch128"); CHECK(count('N') == 0);
}
static void controls() {
  setup(); run(1000); CHECK(world.sent.empty(), "knobs or faders sent at power-up");
  for (int i = 0; i < 16; i++) {
    double& at = i < 8 ? world.knob[i] : world.fader[i - 8]; const int cc = i < 8 ? 20 + i : 102 + i - 8;
    clear(); const double t = now(); world.tick = [&] { at = .5 + .5 * fmin(1, (now() - t) / 300); }; run(500);
    CHECK(!world.sent.empty() && world.sent.back().a == cc && world.sent.back().b == 127, "control %d", i + 1);
    for (auto& m : world.sent) CHECK(m.type == 'C' && m.a == cc);
    if (i == 2 || i == 12) { world.tick = [&] { at = .66; }; run(300); picture(i < 8 ? "knob" : "fader"); }
    const double u = now(); const double from = at; world.tick = [&] { at = from * (1 - fmin(1, (now() - u) / 300)); }; run(500);
    CHECK(world.sent.back().b == 0);
    // A sudden move must arrive soon: 90% of the way within 80 ms.
    clear(); world.tick = [&] { at = 1; }; run(80); CHECK(!world.sent.empty() && world.sent.back().b >= 114, "control %d is slow: %d", i + 1, world.sent.empty() ? -1 : world.sent.back().b);
    world.tick = [&] { at = 0; }; run(500);
  }
  world.tick = [] {}; world.noise = 12;
  for (double at = .1; at < .95; at += .013) { for (double& k : world.knob) k = at; for (double& f : world.fader) f = at; run(300); clear(); run(1000); int n[128] = {}; for (auto& m : world.sent) CHECK(++n[m.a] < 2, "CC %d flickers at %.3f", m.a, at); }
  CHECK(count('N') == 0);
}
static void ccNumbers() {  // all different, and all left undefined by the MIDI standard
  bool used[128] = {};
  for (int i = 0; i < 16; i++) {
    const int c = i < 8 ? KNOB_CC[i] : FADER_CC[i - 8];
    CHECK(!used[c], "CC %d twice", c); used[c] = true;
    CHECK(c == 3 || c == 9 || c == 14 || c == 15 || (c >= 20 && c <= 31) || (c >= 85 && c <= 87) || c == 89 || c == 90 || (c >= 102 && c <= 119), "CC %d means something", c);
  }
}
static void menus() {
  setup(); tap(8); tap(8); picture("channel"); turn(4, 40); run(50); clear(); play(0, 15); CHECK(world.sent[0].channel == 5);
  run(100); tap(8); picture("touch"); turn(2, 40); clear(); const int v = velocity(0, 90); CHECK(v == 100, "fixed touch gave %d", v);
  turn(-3, 40); picture("touch-light"); run(7000); picture("menu-closed"); CHECK(count('P') == 0);
  memset((void*)&settings, 0, sizeof settings); loadSettings(); CHECK(settings.channel == 5 && settings.touch == 0, "%d %d", settings.channel, settings.touch);
}
static void brokenWires() {
  world.cut[4] = world.cut[16] = world.cut[33] = world.cut[60] = true; setup(); CHECK(!keys.working(4) && !keys.working(16) && !keys.working(33) && !keys.working(60) && keys.working(5) && keys.working(59));
  world.serialIn = "t"; run(700); CHECK(world.serialOut.find("NO SENSOR") != std::string::npos);
  FILE* f = fopen("build/serial.txt", "w"); fputs(world.serialOut.c_str(), f); fclose(f);
  for (int k = 0; k < 61; k++) if (!world.cut[k]) { clear(); play(k, 20); CHECK(count('N') == 1 && count('F') == 1, "key %d", k + 1); }
  clear(); run(3000); CHECK(world.sent.empty());
}
static void noPower() { world.sensorPower = false; setup(); picture("x"); run(3000); CHECK(world.sent.empty()); clear(); tap(9); CHECK(count('P') == 1); }
static void noScreen() { world.screenFitted = false; setup(); play(3, 20); CHECK(count('N') == 1 && count('F') == 1); }
static void heldAtStart() {
  strokes.push_back({6, -100, 1, 1500 , 20}); setup(); run(2000); clear(); play(6, 20); CHECK(count('N') == 1 && count('F') == 1, "%d on %d off", count('N'), count('F'));
}
static void uncalibrated() {  // still playable, with rougher velocity
  memset(world.eeprom, 0xFF, sizeof world.eeprom); setup();
  for (int k = 0; k < 61; k++) { clear(); play(k, 20); CHECK(count('N') == 1 && count('F') == 1, "key %d: %d on, %d off", k + 1, count('N'), count('F')); }
}
static void timing() {
  setup();
  for (double us : {12., 20.}) {
    world.readUs = us; world.longestWait = 0; const uint32_t before = scans; const double t = now(); run(1000);
    printf("    %.0f scans a second, if each reading takes %.0f us\n", (scans - before) * 1000 / (now() - t), us);
    CHECK(world.longestWait < 600, "screen held the keys up for %d us", world.longestWait);
  }
  // Velocity must hold up even if the readings are that slow.
  for (int k : {0, 60}) for (double ms : {5., 12., 35., 90.}) {
    const int v = velocity(k, ms), want = int(1.5 + 126 * fmin(1, fmax(0, log(ms / 120) / log(5. / 120))));
    CHECK(abs(v - want) <= 20, "key %d %.0f ms gave %d, not %d", k + 1, ms, v, want);
  }
}
// The least and most sensitive sensors, and the lowest and highest voltages with no
// field, that TI's data sheet allows, each with the magnets both ways up. The most
// sensitive ones run out of range before the key is fully down.
struct Corner { double quiet, gain, lowest; };
static const Corner CORNERS[] = {{.9, -.005, .2}, {.9, .005, .2}, {1.15, -.005, .2}, {1.15, .005, .2}, {.9, -.0175, .2}, {.9, -.0175, .06},
  {1.15, -.0175, .2}, {.9, .0175, .2}, {1.15, .0175, .2}, {1.02, -.011, .2}, {1.02, .011, .2}};
static void corner(const Corner& c) {
  for (int k = 0; k < 61; k++) { world.quiet[k] = c.quiet; world.gain[k] = c.gain; }
  world.lowest = c.lowest; world.noise = 6; world.press = pressOf; setup();
  for (int k = 0; k < 61; k++) { clear(); play(k, 20); CHECK(count('N') == 1 && count('F') == 1, "key %d before calibration: %d on, %d off", k + 1, count('N'), count('F')); }
  clear(); calibrate(); int least = 9999, most = 0; double error = 0;
  for (int k = 0; k < 61; k++) { const int s = abs(settings.keys[k].swing); least = s < least ? s : least; most = s > most ? s : most; CHECK(keys.working(k), "key %d", k + 1); }
  CHECK(least > Keys::SMALLEST_SWING * 5 / 4, "swing only %d", least);
  for (int k = 0; k < 61; k++) { clear(); play(k, 20); CHECK(count('N') == 1 && count('F') == 1, "key %d: %d on, %d off", k + 1, count('N'), count('F')); }
  for (int k : {0, 1, 60}) { int last = 128; for (double ms : {5., 8., 12., 20., 35., 60., 90., 120.}) {
    const int v = velocity(k, ms), want = int(1.5 + 126 * fmin(1, fmax(0, log(ms / 120) / log(5. / 120)))); error = fmax(error, fabs(v - want));
    CHECK(v <= last + 6, "key %d %.0f ms gave %d after %d", k + 1, ms, v, last); last = v; } }
  clear(); run(20000); CHECK(world.sent.empty(), "%zu messages while idle", world.sent.size());
  strokes.clear(); for (int k = 0; k < 61; k += 5) strokes.push_back({k, now() - 100, 1, 2500, 20});  // held at power-up
  setup(); for (int k = 0; k < 61; k++) CHECK(keys.working(k), "held key %d called broken at %.0f", k + 1, hallVolts(k) / 3.3 * 4095);
  run(4000); clear(); play(5, 20); CHECK(count('N') == 1 && count('F') == 1);
  printf("    rest %.2f V, %+5.1f mV/mT: swing %d to %d counts, velocity within %.0f\n", c.quiet, c.gain * 1000, least, most, error);
  CHECK(error <= (fabs(c.gain) > .015 ? 20 : 12), "velocity off by %.0f", error);
}

static void chords() {  // ten keys at once, spread over all four multiplexers
  setup(); const int held[] = {0, 7, 15, 16, 24, 31, 32, 47, 48, 60};
  for (int n = 0; n < 5; n++) {
    clear(); for (int k : held) strokes.push_back({k, now() + 10, 8, 80, 30}); run(200);
    CHECK(count('N') == 10 && count('F') == 10, "%d on, %d off", count('N'), count('F'));
    double first = 1e9, last = 0; for (auto& m : world.sent) if (m.type == 'N') { first = fmin(first, m.ms); last = fmax(last, m.ms); CHECK(m.b > 90 && m.b < 127, "velocity %d", m.b); }
    CHECK(last - first < 3, "spread over %.1f ms", last - first);
  }
}

struct Test { const char* name; void (*body)(); };
static const Test TESTS[] = {{"every key plays its own note", everyKey}, {"velocity follows speed", velocities}, {"no false notes: noise, neighbors, warmth", quiet},
  {"fast repeats and resting fingers", repeats}, {"octave menu", octaves}, {"holding the dial stops every note", stopAll}, {"buttons and dial", patches}, {"knobs and faders", controls}, {"control numbers", ccNumbers}, {"ten-note chords", chords}, {"channel and touch menus", menus},
  {"four broken sensor wires", brokenWires}, {"no sensor power", noPower}, {"no screen", noScreen}, {"key held at power-up", heldAtStart}, {"before calibration", uncalibrated}, {"timing", timing}};

int main() {
  int bad = 0;
  auto* shared = (uint8_t*)mmap(0, 1080, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
  for (int seed = 1; seed <= 2; seed++) {  // the magnets one way up, then the other
    printf("Magnets %s\n", seed % 2 ? "one way up" : "the other way up"); fflush(stdout);
    if (!fork()) { vary(seed); calibrate(); for (int k = 0; k < 61; k++) CHECK(settings.keys[k].swing != 0, "key %d", k + 1); memcpy(shared, world.eeprom, 1080); fflush(stdout); _exit(faults > 0); }
    int status; wait(&status); printf("  %s calibration\n", status ? "FAIL" : "ok  "); bad += status != 0;
    for (const Test& t : TESTS) {
      fflush(stdout);
      if (!fork()) { vary(seed); memcpy(world.eeprom, shared, 1080); world.press = pressOf; t.body(); fflush(stdout); _exit(faults > 0); }
      wait(&status); printf("  %s %s\n", status ? "FAIL" : "ok  ", t.name); bad += status != 0;
    }
  }
  printf("The extremes of the sensor's data sheet\n");
  for (const Corner& c : CORNERS) {
    fflush(stdout);
    if (!fork()) { corner(c); fflush(stdout); _exit(faults > 0); }
    int status; wait(&status); printf("  %s quiet at %.2f V, %+.1f mV/mT\n", status ? "FAIL" : "ok  ", c.quiet, c.gain * 1000); bad += status != 0;
  }
  printf(bad ? "\n%d FAILED\n" : "\nAll passed\n", bad);
  return bad > 0;
}
