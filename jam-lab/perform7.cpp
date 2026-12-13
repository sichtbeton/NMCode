// perform7.cpp - Jam 7.0 test takes. Drives Noise/jam.h exactly like the firmware does: step() at
// every 16th note, service() every millisecond, the pads, knob and slider from a script.
// Writes <name>.csv (ms,note,velocity,layer for render2.py) and <name>.log (what the player decided).
//   g++ -O2 -Wall -Wextra -DJAM_LAB -I../Noise perform7.cpp -o perform7 && ./perform7 outdir [names]
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "jam.h"

struct Act { float bar; char what; float val; };   // what: p pad 1-7, r release, k knob, s slider,
                                                    // K/S glide to the next k/s, m move 0-3, y style, e key
struct Take { const char *name; int style, key; float bpm; uint32_t seed; float bars; std::vector<Act> acts; };

static FILE *csv, *lg;
static uint32_t nowMs;
static int onCount[128];
static void outL(uint8_t n, uint8_t v, uint8_t layer) {
  fprintf(csv, "%u,%u,%u,%u\n", nowMs + 200, n, v, layer);
  onCount[n] += v ? 1 : -1;
}
static void logFn(const char *s) { fprintf(lg, "%s\n", s); }
static const char *QN[] = { "maj", "min", "7", "sus", "m7b5", "dim", "alt" };
static const char *PN[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
struct Ch { uint32_t st, n; uint8_t r, q; };
static std::vector<Ch> chords;                      // what really sounded (a new section cuts the old one)
static void chordFn(uint32_t step, uint8_t len, uint8_t root, uint8_t q) {
  fprintf(lg, "      %5.2f  %s%s (%d beats)\n", step / 16.0 + 1, PN[root], QN[q], len / 4);
  while (!chords.empty() && chords.back().st >= step) chords.pop_back();
  if (!chords.empty() && chords.back().st + chords.back().n > step) chords.back().n = step - chords.back().st;
  chords.push_back({ step, len, root, q });
}

static float ctl(const Take &t, char w, float bar, float dflt) {
  float v = dflt, vb = -1; const Act *glide = 0;
  for (const Act &a : t.acts) {
    if (a.bar > bar) continue;
    if (a.what == w && a.bar >= vb) { v = a.val; vb = a.bar; glide = 0; }
    if (a.what == (char)(w - 32) && a.bar >= vb) glide = &a;
  }
  if (glide) {                                      // glide from the last value to the next one
    for (const Act &a : t.acts) if (a.what == w && a.bar > bar) {
      float f = (bar - glide->bar) / (a.bar - glide->bar);
      return v + (a.val - v) * f;
    }
  }
  return v;
}

static void run(const Take &t, const char *dir) {
  std::string base = std::string(dir) + "/" + t.name;
  csv = fopen((base + ".csv").c_str(), "w");
  lg = fopen((base + ".log").c_str(), "w");
  memset(onCount, 0, sizeof(onCount));
  chords.clear();
  static jam::Engine e;
  e = jam::Engine();
  e.outL = outL; e.logFn = logFn; e.chordFn = chordFn;
  e.seed(t.seed); e.setStyle((uint8_t)t.style); e.setKey((uint8_t)t.key);
  fprintf(lg, "%s: %s, key %s, %.0f BPM\n", t.name, jam::STYLE_NAME[t.style], PN[t.key], t.bpm);
  double stepMs = 15000.0 / t.bpm;
  uint32_t steps = (uint32_t)(t.bars * 16), s = 0;
  int8_t home = -1;
  uint32_t endMs = (uint32_t)(steps * stepMs) + 3000;
  for (nowMs = 0; nowMs < endMs; nowMs++) {
    if (s < steps && nowMs >= (uint32_t)(s * stepMs)) {
      float bar = s / 16.0f;
      for (const Act &a : t.acts) {
        if ((uint32_t)(a.bar * 16) != s) continue;
        if (a.what == 'p') { home = (int8_t)(a.val - 1); fprintf(lg, "== bar %.2f: pad %d\n", bar + 1, (int)a.val); }
        if (a.what == 'r') { home = -1; fprintf(lg, "== bar %.2f: all pads let go\n", bar + 1); }
        if (a.what == 'm') { e.move((uint8_t)a.val); fprintf(lg, "== bar %.2f: move %d\n", bar + 1, (int)a.val + 9); }
        if (a.what == 'y') e.setStyle((uint8_t)a.val);
        if (a.what == 'e') e.setKey((uint8_t)a.val);
      }
      float k = ctl(t, 'k', bar, 0.3f), sl = ctl(t, 's', bar, 0.3f);
      e.setControls((uint8_t)(k * 127 + 0.5f), (uint8_t)(sl * 127 + 0.5f));
      e.setHome(home);
      e.step(s, nowMs, (float)stepMs);
      s++;
      if (s == steps) { e.setHome(-1); e.step(s, nowMs, (float)stepMs); }
    }
    e.service(nowMs);
  }
  int hanging = 0;
  for (int n = 0; n < 128; n++) hanging += onCount[n] != 0;
  fprintf(lg, "end: %d notes still sounding\n", hanging);
  printf("%s: %d notes still sounding at the end\n", t.name, hanging);
  fclose(csv); fclose(lg);
  static const char *QK[] = { "maj", "min", "dom", "sus", "hdim", "dim", "alt" };
  FILE *cf = fopen((base + ".chords").c_str(), "w");
  for (const Ch &c : chords) fprintf(cf, "%u,%u,%u,%s\n", c.st, c.n, c.r, QK[c.q]);
  fclose(cf);
}

// a tour: plain, middle, expressive, wild; a second chord pad; moves; let go
static Take tour(const char *name, int style, int key, float bpm, uint32_t seed, int pad1, int pad2) {
  Take t{ name, style, key, bpm, seed, 72, {} };
  t.acts = { { 0, 'p', (float)pad1 }, { 0, 'k', 0.08f }, { 0, 's', 0.12f },
             { 12, 's', 0.85f },                                  // plain head, expressive hands
             { 24, 'k', 0.5f }, { 24, 's', 0.5f },                // the middle
             { 36, 'p', (float)pad2 }, { 40, 'm', 1 },             // another chord pad, a turnaround
             { 44, 'k', 0.95f }, { 44, 's', 0.2f },               // wild head, plain hands
             { 56, 'k', 0.9f }, { 56, 's', 0.92f }, { 60, 'm', 3 },// wild and expressive, a fill
             { 64, 'p', (float)pad1 }, { 64, 'k', 0.3f }, { 64, 's', 0.6f }, { 66, 'm', 2 },
             { 71.5f, 'r', 0 } };
  return t;
}

int main(int argc, char **argv) {
  const char *dir = argc > 1 ? argv[1] : ".";
  std::vector<Take> takes = {
    tour("jam-7.0-neosoul", jam::NEOSOUL, 3, 82, 71, 2, 4),    // Eb: Fm9, then Ab
    tour("jam-7.0-gospel", jam::GOSPEL, 8, 76, 72, 1, 6),      // Ab: Ab, then Fm
    tour("jam-7.0-soul", jam::SOUL, 10, 100, 73, 1, 4),         // Bb: Bb, then Eb
    tour("jam-7.0-blues", jam::BLUES, 7, 84, 74, 1, 4),         // G: G7 (12 bars), then C7
    tour("jam-7.0-jazz", jam::JAZZ, 5, 132, 75, 2, 1),          // F: Gm7, then F
    tour("jam-7.0-funk", jam::FUNK, 4, 104, 76, 2, 5),          // E: F#m7, then B7
  };
  // ten minutes hands-off per style (for the repetition check, not for listening)
  const int ST[6] = { jam::NEOSOUL, jam::GOSPEL, jam::SOUL, jam::BLUES, jam::JAZZ, jam::FUNK };
  const char *SN[6] = { "neosoul", "gospel", "soul", "blues", "jazz", "funk" };
  const float BPM[6] = { 82, 76, 100, 84, 132, 104 };
  static char names[6][40];
  for (int i = 0; i < 6; i++) {
    snprintf(names[i], sizeof(names[i]), "jam-7.0-%s-10min", SN[i]);
    Take t{ names[i], ST[i], 0, BPM[i], (uint32_t)(80 + i), BPM[i] * 10 / 4, {} };
    t.acts = { { 0, 'p', 2 }, { 0, 'k', 0.5f }, { 0, 's', 0.55f } };
    takes.push_back(t);
  }
  // first press in the middle of a bar, quick pad changes, let go and press again
  Take edge{ "jam-7.0-edges", jam::NEOSOUL, 0, 90, 99, 24, {} };
  edge.acts = { { 0.3125f, 'p', 1 }, { 2.5f, 'p', 6 }, { 2.75f, 'p', 4 }, { 4.2f, 'r', 0 }, { 5.6875f, 'p', 5 },
                { 7, 'k', 0.99f }, { 7, 's', 0.99f }, { 9, 'y', jam::FUNK }, { 11, 'e', 7 }, { 13, 'm', 0 },
                { 13.25f, 'm', 1 }, { 15, 'k', 0 }, { 15, 's', 0 }, { 18, 'r', 0 }, { 20, 'p', 7 }, { 23.5f, 'r', 0 } };
  takes.push_back(edge);
  for (const Take &t : takes) {
    bool want = argc <= 2;
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], t.name)) want = true;
    if (want) run(t, dir);
  }
  return 0;
}
