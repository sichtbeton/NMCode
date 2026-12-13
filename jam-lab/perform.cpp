// Scripted performances for jam2: press pads, move knob and slider, record notes as CSV.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include "jam2.h"

struct Act { double beat; int offMs; char type; int a, b; double dur; };
// type: 'p' press pad a (1-based), 'r' release pad a, 'k' knob a (0-127), 's' slider a,
//       'K' knob ramp a->b over dur beats, 'S' slider ramp, 'e' end

static FILE* gOut; static jam2::Engine* gE; static uint32_t gNow; static int gOn[128]; static long gNotes; static int gMaxPoly, gPoly;
static void outFn(uint8_t n, uint8_t v) {
  fprintf(gOut, "%u,%d,%d,%d\n", gNow, n, v, v ? gE->dbgLayer : 0);
  if (v) { gNotes++; if (!gOn[n]) gPoly++; gOn[n] = 1; if (gPoly > gMaxPoly) gMaxPoly = gPoly; }
  else { if (gOn[n]) gPoly--; gOn[n] = 0; }
}

int run(const char* name, int style, int key, double bpm, const std::vector<Act>& acts, uint32_t seed) {
  jam2::Engine e; gE = &e; e.out = outFn; e.seed(seed); e.setKey(key); e.setStyle(style); e.stopOnRelease = true;
  std::string fn = std::string(name) + ".csv";
  gOut = fopen(fn.c_str(), "w"); gNotes = 0; gMaxPoly = 0; gPoly = 0; memset(gOn, 0, sizeof gOn);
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
  fclose(gOut);
  int hanging = 0; for (int i = 0; i < 128; i++) hanging += gOn[i];
  printf("%-28s notes %5ld  maxPoly %2d  hanging %d  maxQueue %u dropped %u\n", name, gNotes, gMaxPoly, hanging, e.maxQueue, e.dropped);
  return 0;
}

// helpers to write scripts
static std::vector<Act> A;
static void P(double bar, int pad, int off = 0) { A.push_back({bar * 4, off, 'p', pad, 0, 0}); }
static void Kn(double bar, int v) { A.push_back({bar * 4, 0, 'k', v, 0, 0}); }
static void Sl(double bar, int v) { A.push_back({bar * 4, 0, 's', v, 0, 0}); }
static void KR(double bar, int a, int b, double bars) { A.push_back({bar * 4, 0, 'K', a, b, bars * 4}); }
static void SR(double bar, int a, int b, double bars) { A.push_back({bar * 4, 0, 'S', a, b, bars * 4}); }
static void End(double bar) { A.push_back({bar * 4, 0, 'e', 0, 0, 0}); }
// press a chord pad a little early, the way a person does (anticipation)
static void Pe(double bar, int pad) { P(bar, pad, -60 - rand() % 40); }

int main(int argc, char** argv) {
  srand(7);
  uint32_t seed = argc > 1 ? atoi(argv[1]) : 11;
  // neo-soul, Eb, 80 BPM ---------------------------------------------------------
  // IV - iii - ii - I, two bars each, twice
  auto nsProg = [](double start) {
    int pads[4] = {4, 3, 2, 1};
    for (int r = 0; r < 2; r++) for (int i = 0; i < 4; i++) Pe(start + r * 8 + i * 2, pads[i]);
  };
  A.clear(); Kn(0, 10); Sl(0, 22); nsProg(0); End(16);
  run("ns1_plain_soft", jam2::NEOSOUL, 3, 80, A, seed);
  A.clear(); Kn(0, 112); Sl(0, 60); nsProg(0); End(16);
  run("ns2_full_lead", jam2::NEOSOUL, 3, 80, A, seed);
  A.clear(); Kn(0, 88); Sl(0, 45); nsProg(0); End(16);
  run("ns3_counter_melody", jam2::NEOSOUL, 3, 80, A, seed);

  // a jam: starts plain and soft, knob and slider come up, moves used along the way
  A.clear(); Kn(0, 12); Sl(0, 18);
  Pe(0, 1); Pe(2, 6); Pe(4, 4); Pe(6, 9);          // I  vi  IV  (surprise)
  Pe(8, 1); P(9.5, 11);                            // I, walk-up into IV
  KR(8, 12, 92, 8); SR(8, 18, 55, 8);
  Pe(10, 4); Pe(11, 3); Pe(12, 2); P(13, 12);      // IV iii ii + fill
  Pe(14, 5); P(15, 10);                            // V, turnaround -> I
  KR(16, 92, 118, 4); SR(16, 55, 75, 4);
  Pe(16, 1); Pe(18, 6); Pe(20, 4); Pe(21, 3); Pe(22, 2); Pe(23, 9); Pe(24, 1);
  SR(24, 75, 20, 2); KR(24, 118, 20, 2);
  End(28);
  run("ns4_jam", jam2::NEOSOUL, 3, 80, A, seed);

  // funk, C, 100 BPM -----------------------------------------------------------------
  A.clear(); Kn(0, 30); Sl(0, 62);
  for (int r = 0; r < 4; r++) { Pe(r * 4, 1); Pe(r * 4 + 2, 4); }
  End(16);
  run("fk1_groove", jam2::FUNK, 0, 100, A, seed);

  A.clear(); Kn(0, 20); Sl(0, 40);
  Pe(0, 2); Pe(2, 5); Pe(4, 2); Pe(6, 5);          // ii - V vamp
  SR(4, 40, 80, 4); KR(4, 20, 60, 4);
  Pe(8, 1); P(9, 9); Pe(10, 1); P(11.5, 11);        // I9, surprise, I9, walk-up into IV
  Pe(12, 4); P(13, 12); Pe(14, 5); P(15, 10);       // IV, fill, V, turnaround
  KR(16, 60, 116, 4); SR(16, 80, 110, 4);
  Pe(16, 1); Pe(18, 4); Pe(20, 1); Pe(22, 9); Pe(23, 5);
  SR(24, 110, 50, 2);
  Pe(24, 1); End(28);
  run("fk2_jam", jam2::FUNK, 0, 100, A, seed);
  return 0;
}
