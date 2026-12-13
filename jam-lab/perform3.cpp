// Scripted performances for Jam 3.0: tap pads, move knob and slider, record notes as CSV
// (ms, note, velocity, layer) and the player's phrase choices as a log.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include "jam3.h"

struct Act { double beat; int offMs; char type; int a, b; double dur; };
// type: 'p' press pad a (1-based), 'r' release pad a, 'k' knob a (0-127), 's' slider a,
//       'K' knob ramp a->b over dur beats, 'S' slider ramp, 'e' end

static FILE* gOut; static FILE* gLog; static jam3::Engine* gE; static uint32_t gNow;
static int gOn[128]; static long gNotes; static int gMaxPoly, gPoly;
static void outFn(uint8_t n, uint8_t v) {
  fprintf(gOut, "%u,%d,%d,%d\n", gNow, n, v, v ? gE->dbgLayer : 0);
  if (v) { gNotes++; if (!gOn[n]) gPoly++; gOn[n] = 1; if (gPoly > gMaxPoly) gMaxPoly = gPoly; }
  else { if (gOn[n]) gPoly--; gOn[n] = 0; }
}
static void logFn(const char* s) { fprintf(gLog, "%s\n", s); }

static std::string tag() { return std::string("jam-") + jam3::VERSION + "-"; }

int run(const char* name, int style, int key, double bpm, const std::vector<Act>& acts, uint32_t seed) {
  jam3::Engine e; gE = &e; e.out = outFn; e.log = logFn; e.seed(seed); e.setKey(key); e.setStyle(style);
  std::string base = tag() + name;
  gOut = fopen((base + ".csv").c_str(), "w");
  gLog = fopen((base + ".log").c_str(), "w");
  fprintf(gLog, "%s  %s, key %d, %.0f BPM\n", base.c_str(), style == jam3::FUNK ? "funk" : "neo-soul", key, bpm);
  gNotes = 0; gMaxPoly = 0; gPoly = 0; memset(gOn, 0, sizeof gOn);
  double beatMs = 60000.0 / bpm, stepMs = beatMs / 4;
  double endBeat = 0; for (auto& a : acts) if (a.type == 'e') endBeat = a.beat;
  int knob = 30, slider = 40;
  std::vector<bool> done(acts.size(), false);
  uint32_t si = 0;
  for (uint32_t ms = 0; ms < (endBeat * beatMs + 3000); ms++) {
    gNow = ms;
    for (size_t i = 0; i < acts.size(); i++) {
      const Act& a = acts[i];
      double t0 = a.beat * beatMs + a.offMs;
      if (a.type == 'K' || a.type == 'S') {
        double t1 = t0 + a.dur * beatMs;
        if (ms >= t0 && ms <= t1) {
          int v = (int)(a.a + (a.b - a.a) * (ms - t0) / (t1 - t0));
          if (a.type == 'K') knob = v; else slider = v;
        }
        continue;
      }
      if (done[i] || ms < t0) continue;
      done[i] = true;
      if (a.type == 'k') knob = a.a;
      if (a.type == 's') slider = a.a;
      e.setControls(knob, slider);
      if (a.type == 'p') e.pressPad(a.a - 1, ms);
      if (a.type == 'r') e.releasePad(a.a - 1, ms);
    }
    e.setControls(knob, slider);
    if (ms == (uint32_t)(endBeat * beatMs)) e.stop(ms);
    if (ms >= (uint32_t)(si * stepMs)) { e.step(si, ms, (float)stepMs); si++; }
    e.service(ms);
  }
  fclose(gOut); fclose(gLog);
  int hanging = 0; for (int i = 0; i < 128; i++) hanging += gOn[i];
  printf("%-30s notes %5ld  maxPoly %2d  hanging %d  maxQueue %u dropped %u\n", base.c_str(), gNotes, gMaxPoly, hanging, e.maxQueue, e.dropped);
  return 0;
}

static std::vector<Act> A;
// a tap: pressed a little early (the way a person does) and let go 200 ms later
static void T(double bar, int pad) { int off = -40 - rand() % 40; A.push_back({bar * 4, off, 'p', pad, 0, 0}); A.push_back({bar * 4, off + 200, 'r', pad, 0, 0}); }
static void Kn(double bar, int v) { A.push_back({bar * 4, 0, 'k', v, 0, 0}); }
static void Sl(double bar, int v) { A.push_back({bar * 4, 0, 's', v, 0, 0}); }
static void KR(double bar, int a, int b, double bars) { A.push_back({bar * 4, 0, 'K', a, b, bars * 4}); }
static void SR(double bar, int a, int b, double bars) { A.push_back({bar * 4, 0, 'S', a, b, bars * 4}); }
static void End(double bar) { A.push_back({bar * 4, 0, 'e', 0, 0, 0}); }

int main(int argc, char** argv) {
  srand(7);
  uint32_t seed = argc > 1 ? atoi(argv[1]) : 11;

  // 1. Neo-soul long take, Eb, 80 BPM: knob in the middle, a few home changes and moves,
  //    knob up to counter-melody and lead in the middle, back down at the end.
  A.clear(); Kn(0, 64); Sl(0, 45);
  T(0, 1);                    // home: Ebmaj9
  T(20, 12);                  // fill pad
  T(24, 6);                   // home: Cm9
  KR(32, 64, 96, 4);          // up into the counter-melody zone
  T(36, 4);                   // home: Abmaj9
  KR(44, 96, 112, 2);         // lead
  T(48, 1);
  T(55.5, 10);                // turnaround
  KR(56, 112, 60, 4); SR(56, 45, 30, 6);
  End(64);
  run("neosoul-take", jam3::NEOSOUL, 3, 80, A, seed);

  // 2. Neo-soul, calm and hands off: knob low, slider low, one chord, 32 bars.
  A.clear(); Kn(0, 22); Sl(0, 25); T(0, 2); End(32);
  run("neosoul-calm", jam3::NEOSOUL, 3, 80, A, seed + 1);

  // 3. Funk long take, C, 100 BPM.
  A.clear(); Kn(0, 60); Sl(0, 68);
  T(0, 1);                    // home: C9
  T(16, 12);                  // fill
  T(24, 2);                   // home: Dm vamp
  SR(30, 68, 95, 4);
  T(40, 9);                   // surprise
  T(48, 1);
  T(56, 11);                  // walk-up
  SR(58, 95, 55, 4);
  End(64);
  run("funk-take", jam3::FUNK, 0, 100, A, seed + 2);

  // 4. Funk, hands off on one chord with the knob high: does it keep moving by itself?
  A.clear(); Kn(0, 100); Sl(0, 60); T(0, 1); End(32);
  run("funk-solo", jam3::FUNK, 0, 100, A, seed + 3);
  return 0;
}
