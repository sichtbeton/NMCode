// jam.h - Jam 7.0: a keys player that improvises from a compendium of keyboard knowledge in six
// styles (neo-soul, gospel, soul, blues, jazz, funk). No heap, no STL: it runs on the ESP32 and in
// the test lab on a computer (jam-lab/perform7.cpp).
//
// Knob   = the head, WHAT it plays: linear -> wild in 5 steps (chord paths, colours, voicings,
//          lines and lead, tension, notes outside the key, key changes).
// Slider = the hands, HOW it plays it: monotone -> expressive (loudness and contrast, accents and
//          ghost notes, swells, sparse or busy rhythm, note length, timing, rolls).
// Three levels:
//   sections (4-24 bars): texture, high or low, chord pace, build / calm / break, chord paths;
//   phrases (blocks of 4 bars): motifs stated, varied, answered, recalled; licks, runs, endings;
//   hands (every note): voicing under a planned top note, rhythm cells, touch, timing.
// A freshness memory makes everything used lately less likely, so long takes keep changing.
//
// How to drive it (the firmware glue in Noise.ino does this):
//   setHome(pad 0..6 or -1)   hold a chord pad = play from that chord; -1 (all let go) = stop
//   setControls(knob, slider) 0..127
//   setKey(0..11), setStyle(0..5), move(0..3) = surprise, turnaround, walk-up, fill
//   step(stepIndex, nowMs, stepMs) at every 16th note of the beat grid
//   service(nowMs) as often as possible: sends the notes that are due
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifdef JAM_LAB
#include <stdio.h>
#include <stdarg.h>
#endif

namespace jam {

typedef void (*NoteFn)(uint8_t note, uint8_t vel);   // vel 0 = note off

static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static inline int clampi(int x, int a, int b) { return x < a ? a : (x > b ? b : x); }
static inline int pcOf(int x) { return ((x % 12) + 12) % 12; }
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static constexpr uint16_t B(int a) { return (uint16_t)(1u << a); }

struct Rng {
  uint32_t s = 1;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float f() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
  bool p(float x) { return f() < x; }
  int below(int n) { return n <= 0 ? 0 : (int)(next() % (uint32_t)n); }
  float uni(float a, float b) { return a + (b - a) * f(); }
};

// ============================================================================ the compendium
enum { MAJ, MIN, DOM, SUS, HDIM, DIM, ALT, NQ };
enum { L_R, L_L, L_C, L_M };                       // right-hand chords, left hand, counter line, melody
enum { NEOSOUL, GOSPEL, SOUL, BLUES, JAZZ, FUNK, NSTYLE };
static const int8_t H = -1;                        // in a chord path: the home chord's own quality
static const uint8_t MAJOR[7] = { 0, 2, 4, 5, 7, 9, 11 };
static const uint8_t DIA_QUAL[7] = { MAJ, MIN, MIN, MAJ, DOM, MIN, HDIM };
static const char *const STYLE_NAME[NSTYLE] = { "neo-soul", "gospel", "soul", "blues", "jazz", "funk" };

// ---- chord colours: pitch classes above the root, per quality, in 5 levels (knob steps)
struct Col { uint8_t n; int8_t p[5]; };
struct ColLvl { uint8_t n; Col o[4]; };
static const ColLvl COLOURS[NQ][5] = {
  { { 2, { { 3, { 4, 7, 11 } }, { 4, { 0, 4, 7, 11 } } } },
    { 4, { { 4, { 4, 7, 11, 2 } }, { 3, { 4, 11, 2 } }, { 3, { 4, 9, 2 } }, { 4, { 11, 2, 4, 7 } } } },
    { 4, { { 4, { 4, 11, 2, 9 } }, { 4, { 4, 9, 2, 7 } }, { 4, { 11, 2, 4, 9 } }, { 4, { 2, 4, 7, 11 } } } },
    { 4, { { 4, { 4, 11, 2, 6 } }, { 5, { 4, 6, 9, 11, 2 } }, { 4, { 11, 2, 4, 6 } }, { 4, { 6, 9, 11, 4 } } } },
    { 4, { { 5, { 2, 6, 9, 11, 4 } }, { 4, { 4, 8, 11, 2 } }, { 4, { 6, 9, 11, 2 } }, { 4, { 11, 2, 6, 8 } } } } },
  { { 2, { { 3, { 3, 7, 10 } }, { 4, { 0, 3, 7, 10 } } } },
    { 3, { { 3, { 3, 10, 2 } }, { 4, { 3, 7, 10, 2 } }, { 4, { 10, 2, 3, 7 } } } },
    { 4, { { 4, { 3, 10, 2, 5 } }, { 4, { 10, 2, 3, 5 } }, { 4, { 5, 10, 3, 7 } }, { 4, { 3, 5, 10, 2 } } } },
    { 3, { { 5, { 3, 10, 2, 5, 9 } }, { 5, { 2, 7, 0, 5, 9 } }, { 4, { 5, 10, 3, 9 } } } },
    { 4, { { 4, { 3, 11, 2, 5 } }, { 5, { 3, 10, 2, 5, 9 } }, { 5, { 2, 5, 10, 3, 8 } }, { 4, { 5, 10, 3, 8 } } } } },
  { { 3, { { 2, { 4, 10 } }, { 3, { 4, 7, 10 } }, { 3, { 0, 4, 10 } } } },
    { 3, { { 3, { 4, 10, 2 } }, { 4, { 4, 7, 10, 2 } }, { 4, { 10, 2, 4, 7 } } } },
    { 3, { { 4, { 4, 10, 2, 9 } }, { 4, { 10, 2, 4, 9 } }, { 4, { 4, 9, 10, 2 } } } },
    { 4, { { 5, { 4, 10, 2, 6, 9 } }, { 3, { 4, 10, 3 } }, { 4, { 4, 9, 10, 1 } }, { 4, { 10, 3, 4, 9 } } } },
    { 4, { { 4, { 4, 10, 1, 8 } }, { 4, { 4, 10, 3, 8 } }, { 4, { 10, 1, 4, 8 } }, { 4, { 4, 6, 10, 1 } } } } },
  { { 2, { { 3, { 5, 7, 10 } }, { 4, { 0, 5, 7, 10 } } } },
    { 2, { { 3, { 5, 10, 2 } }, { 3, { 10, 2, 5 } } } },
    { 3, { { 4, { 5, 10, 2, 9 } }, { 4, { 7, 10, 2, 5 } }, { 4, { 10, 2, 5, 9 } } } },
    { 2, { { 5, { 10, 2, 5, 7, 9 } }, { 4, { 5, 10, 2, 9 } } } },
    { 2, { { 4, { 5, 10, 1, 8 } }, { 4, { 5, 10, 2, 8 } } } } },
  { { 1, { { 3, { 3, 6, 10 } } } },
    { 2, { { 4, { 3, 6, 10, 0 } }, { 4, { 3, 6, 10, 2 } } } },
    { 2, { { 4, { 3, 6, 10, 2 } }, { 4, { 10, 2, 3, 6 } } } },
    { 2, { { 4, { 3, 5, 6, 10 } }, { 4, { 6, 10, 2, 5 } } } },
    { 1, { { 5, { 3, 5, 6, 10, 2 } } } } },
  { { 1, { { 3, { 3, 6, 9 } } } },
    { 1, { { 4, { 0, 3, 6, 9 } } } },
    { 2, { { 4, { 3, 6, 9, 2 } }, { 4, { 0, 3, 6, 9 } } } },
    { 2, { { 4, { 3, 6, 9, 2 } }, { 4, { 3, 6, 9, 11 } } } },
    { 1, { { 5, { 3, 6, 9, 2, 11 } } } } },
  { { 1, { { 3, { 4, 10, 1 } } } },
    { 1, { { 4, { 4, 10, 1, 8 } } } },
    { 2, { { 4, { 4, 10, 1, 8 } }, { 4, { 4, 10, 3, 8 } } } },
    { 2, { { 4, { 4, 10, 3, 8 } }, { 4, { 10, 1, 4, 8 } } } },
    { 2, { { 5, { 4, 10, 1, 3, 8 } }, { 4, { 4, 6, 10, 1 } } } } },
};
// soul at the plain end: triads and sixths
static const Col SOUL_PLAIN[2][2] = { { { 3, { 0, 4, 7 } }, { 3, { 4, 7, 9 } } }, { { 3, { 0, 3, 7 } }, { 3, { 3, 7, 10 } } } };
// chord tones for melodic targets, most important first
static const int8_t TARGETS[NQ][6] = { { 4, 11, 7, 2, 0, 9 }, { 3, 10, 7, 2, 5, 0 }, { 4, 10, 2, 7, 9, 0 },
                                       { 5, 10, 2, 7, 0, 9 }, { 3, 6, 10, 0, 0, 0 }, { 3, 6, 9, 0, 0, 0 },
                                       { 4, 10, 1, 8, 3, 0 } };
static const uint8_t TARGET_N[NQ] = { 6, 6, 6, 6, 4, 4, 5 };
// scales for the notes between targets: [quality][0 = inside, 1 = wild]
static const uint16_t SCALES[NQ][2] = {
  { B(0) | B(2) | B(4) | B(7) | B(9) | B(11), B(0) | B(2) | B(4) | B(6) | B(7) | B(9) | B(11) },
  { B(0) | B(2) | B(3) | B(5) | B(7) | B(10), B(0) | B(2) | B(3) | B(5) | B(7) | B(9) | B(11) },
  { B(0) | B(2) | B(4) | B(7) | B(9) | B(10), B(0) | B(1) | B(3) | B(4) | B(6) | B(8) | B(10) },
  { B(0) | B(2) | B(5) | B(7) | B(9) | B(10), B(0) | B(2) | B(5) | B(7) | B(9) | B(10) },
  { B(0) | B(2) | B(3) | B(5) | B(6) | B(8) | B(10), B(0) | B(2) | B(3) | B(5) | B(6) | B(8) | B(10) },
  { B(0) | B(2) | B(3) | B(5) | B(6) | B(8) | B(9) | B(11), B(0) | B(2) | B(3) | B(5) | B(6) | B(8) | B(9) | B(11) },
  { B(0) | B(1) | B(3) | B(4) | B(6) | B(8) | B(10), B(0) | B(1) | B(3) | B(4) | B(6) | B(8) | B(10) },
};
static const uint16_t BLUES_SC = B(0) | B(3) | B(5) | B(6) | B(7) | B(10);
static const uint16_t MAJ_PENTA = B(0) | B(2) | B(4) | B(7) | B(9);
static const uint16_t MIN_PENTA = B(0) | B(3) | B(5) | B(7) | B(10);
static const int8_t FIFTH[NQ] = { 7, 7, 7, 7, 6, 6, 10 };       // left-hand partner of the root
static const int8_t TENTH[NQ] = { 4, 3, 4, 5, 3, 3, 4 };
static const int8_t THIRD[NQ] = { 4, 3, 4, 5, 3, 3, 4 };
static const int8_t SEVENTH[NQ] = { 11, 10, 10, 10, 10, 9, 10 };
static inline uint16_t rot(uint16_t m, int r) { r = pcOf(r); return (uint16_t)(((m << r) | (m >> (12 - r))) & 0xFFF); }

// ---- chord paths: they start at home and come back. Each chord: root above home, quality (H = the
// home chord's own), beats at normal pace, bass above home (-1 = the root). Level = the knob step
// from which a path may be used. Weights per style: neo-soul, gospel, soul, blues, jazz, funk.
struct PC { int8_t r, q; uint8_t beats; int8_t bass; };
struct PathDef { const char *name; uint8_t fam, lvl; uint8_t w[NSTYLE]; uint8_t n; PC c[14]; };
static const PathDef PATHS[] = {
  // ---- home is a major chord
  { "stay", MAJ, 0, { 3, 2, 2, 1, 1, 3 }, 1, { { 0, H, 16, -1 } } },
  { "I-IV", MAJ, 0, { 3, 3, 4, 2, 2, 2 }, 4, { { 0, H, 4, -1 }, { 5, MAJ, 4, -1 }, { 0, H, 4, -1 }, { 5, MAJ, 4, -1 } } },
  { "I-ii", MAJ, 0, { 3, 2, 2, 0, 2, 3 }, 4, { { 0, H, 4, -1 }, { 2, MIN, 4, -1 }, { 0, H, 4, -1 }, { 2, MIN, 4, -1 } } },
  { "quick IV", MAJ, 0, { 2, 3, 3, 1, 1, 1 }, 6, { { 0, H, 3, -1 }, { 5, MAJ, 1, 0 }, { 0, H, 4, -1 }, { 0, H, 3, -1 }, { 5, MAJ, 1, 0 }, { 0, H, 4, -1 } } },
  { "I-vi-ii-V", MAJ, 1, { 2, 3, 4, 1, 5, 1 }, 4, { { 0, H, 4, -1 }, { 9, MIN, 4, -1 }, { 2, MIN, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "I-iii-vi-IV", MAJ, 1, { 4, 2, 2, 0, 1, 0 }, 4, { { 0, H, 4, -1 }, { 4, MIN, 4, -1 }, { 9, MIN, 4, -1 }, { 5, MAJ, 4, -1 } } },
  { "IV-iii-ii", MAJ, 1, { 5, 2, 1, 0, 2, 1 }, 4, { { 0, H, 4, -1 }, { 5, MAJ, 4, -1 }, { 4, MIN, 4, -1 }, { 2, MIN, 4, -1 } } },
  { "ii-V-I", MAJ, 1, { 2, 3, 2, 0, 6, 0 }, 4, { { 0, H, 4, -1 }, { 2, MIN, 4, -1 }, { 7, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "I-IV-ii-Vsus", MAJ, 1, { 3, 3, 2, 0, 2, 1 }, 5, { { 0, H, 4, -1 }, { 5, MAJ, 4, -1 }, { 2, MIN, 4, -1 }, { 7, SUS, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "1-4 walk-up", MAJ, 1, { 2, 4, 3, 1, 2, 0 }, 5, { { 0, H, 4, -1 }, { 0, H, 4, 4 }, { 5, MAJ, 4, -1 }, { 6, DIM, 2, -1 }, { 0, H, 2, 7 } } },
  { "1-6-4-5", MAJ, 1, { 1, 5, 4, 0, 1, 0 }, 4, { { 0, H, 4, -1 }, { 9, MIN, 4, -1 }, { 5, MAJ, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "walk ii-iii-IV-V", MAJ, 1, { 1, 4, 3, 0, 2, 0 }, 5, { { 0, H, 8, -1 }, { 2, MIN, 2, -1 }, { 4, MIN, 2, -1 }, { 5, MAJ, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "3-6-2-5", MAJ, 1, { 1, 4, 2, 0, 4, 0 }, 5, { { 0, H, 8, -1 }, { 4, MIN, 2, -1 }, { 9, DOM, 2, -1 }, { 2, MIN, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "I-bVII-IV", MAJ, 1, { 1, 1, 4, 1, 0, 2 }, 4, { { 0, H, 4, -1 }, { 10, MAJ, 4, -1 }, { 5, MAJ, 4, -1 }, { 0, H, 4, -1 } } },
  { "vi-IV-I shout", MAJ, 1, { 1, 3, 2, 0, 0, 0 }, 4, { { 0, H, 4, -1 }, { 9, MIN, 4, -1 }, { 5, MAJ, 4, -1 }, { 0, H, 4, -1 } } },
  { "I-VI7-ii-V", MAJ, 2, { 2, 3, 4, 1, 5, 1 }, 4, { { 0, H, 4, -1 }, { 9, DOM, 4, -1 }, { 2, MIN, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "backdoor", MAJ, 2, { 3, 2, 3, 0, 3, 0 }, 4, { { 0, H, 4, -1 }, { 5, MIN, 4, -1 }, { 10, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "amen IV-iv-I", MAJ, 2, { 3, 6, 3, 1, 2, 0 }, 4, { { 0, H, 4, -1 }, { 5, MAJ, 4, -1 }, { 5, MIN, 4, -1 }, { 0, H, 4, -1 } } },
  { "borrowed", MAJ, 2, { 3, 2, 3, 1, 1, 1 }, 4, { { 0, H, 4, -1 }, { 8, MAJ, 4, -1 }, { 10, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "passing dim", MAJ, 2, { 2, 4, 3, 0, 4, 0 }, 4, { { 0, H, 4, -1 }, { 1, DIM, 4, -1 }, { 2, MIN, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "7-3-6", MAJ, 2, { 2, 6, 2, 0, 4, 0 }, 6, { { 0, H, 4, -1 }, { 11, HDIM, 2, -1 }, { 4, ALT, 2, -1 }, { 9, MIN, 4, -1 }, { 2, MIN, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "sus V", MAJ, 2, { 3, 3, 2, 0, 2, 1 }, 4, { { 0, H, 4, -1 }, { 2, MIN, 4, -1 }, { 7, SUS, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "2-5 trick", MAJ, 2, { 1, 5, 2, 0, 2, 0 }, 7, { { 0, H, 4, -1 }, { 4, DOM, 4, -1 }, { 9, MIN, 4, -1 }, { 0, DOM, 4, -1 }, { 5, MAJ, 4, -1 }, { 2, MIN, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "dim walk-up", MAJ, 2, { 1, 5, 2, 0, 2, 0 }, 7, { { 0, H, 4, -1 }, { 2, MIN, 2, -1 }, { 3, DIM, 2, -1 }, { 4, MIN, 4, -1 }, { 5, MAJ, 2, -1 }, { 6, DIM, 2, -1 }, { 0, H, 4, 7 } } },
  { "2-b2-1", MAJ, 2, { 1, 4, 1, 0, 2, 0 }, 4, { { 0, H, 4, -1 }, { 2, MIN, 4, -1 }, { 1, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "rhythm turn", MAJ, 2, { 0, 1, 1, 0, 4, 0 }, 8, { { 0, H, 2, -1 }, { 9, DOM, 2, -1 }, { 2, MIN, 2, -1 }, { 7, DOM, 2, -1 }, { 0, H, 2, -1 }, { 9, DOM, 2, -1 }, { 2, MIN, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "tritone", MAJ, 3, { 2, 3, 1, 0, 4, 0 }, 4, { { 0, H, 4, -1 }, { 2, MIN, 4, -1 }, { 1, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "chromatic down", MAJ, 3, { 5, 2, 1, 0, 2, 1 }, 5, { { 0, H, 4, -1 }, { 3, MIN, 2, -1 }, { 2, MIN, 2, -1 }, { 1, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "mediants", MAJ, 3, { 4, 1, 1, 0, 1, 1 }, 4, { { 0, H, 4, -1 }, { 3, MAJ, 4, -1 }, { 8, MAJ, 4, -1 }, { 1, MAJ, 4, -1 } } },
  { "chromatic dominants", MAJ, 3, { 1, 3, 2, 1, 4, 0 }, 5, { { 0, H, 4, -1 }, { 9, DOM, 4, -1 }, { 10, DOM, 2, -1 }, { 11, DOM, 2, -1 }, { 0, H, 4, -1 } } },
  { "iii-bIII-ii-bII", MAJ, 3, { 3, 3, 1, 0, 4, 0 }, 6, { { 0, H, 4, -1 }, { 4, MIN, 2, -1 }, { 3, DOM, 2, -1 }, { 2, MIN, 2, -1 }, { 1, DOM, 2, -1 }, { 0, H, 4, -1 } } },
  { "I-bIII7-ii-bII7", MAJ, 3, { 1, 3, 1, 0, 5, 0 }, 4, { { 0, H, 4, -1 }, { 3, DOM, 4, -1 }, { 2, MIN, 4, -1 }, { 1, DOM, 4, -1 } } },
  { "side-slip", MAJ, 4, { 3, 1, 1, 1, 2, 3 }, 5, { { 0, H, 4, -1 }, { 1, MAJ, 4, -1 }, { 0, H, 4, -1 }, { 11, MAJ, 2, -1 }, { 0, H, 2, -1 } } },
  { "thirds cycle", MAJ, 4, { 2, 1, 0, 0, 4, 0 }, 7, { { 0, H, 2, -1 }, { 3, DOM, 2, -1 }, { 8, MAJ, 2, -1 }, { 11, DOM, 2, -1 }, { 4, MAJ, 2, -1 }, { 7, DOM, 2, -1 }, { 0, H, 4, -1 } } },
  { "pedal", MAJ, 4, { 4, 2, 1, 0, 1, 2 }, 4, { { 0, H, 4, -1 }, { 10, MAJ, 4, 0 }, { 8, MAJ, 4, 0 }, { 10, MAJ, 4, 0 } } },
  { "altered chain", MAJ, 4, { 1, 2, 1, 0, 4, 0 }, 5, { { 0, H, 4, -1 }, { 9, ALT, 4, -1 }, { 2, ALT, 2, -1 }, { 7, ALT, 2, -1 }, { 0, H, 4, -1 } } },
  { "planing", MAJ, 4, { 4, 1, 1, 0, 1, 3 }, 6, { { 0, H, 2, -1 }, { 2, H, 2, -1 }, { 3, H, 2, -1 }, { 5, H, 2, -1 }, { 3, H, 4, -1 }, { 0, H, 4, -1 } } },
  // ---- home is a minor chord
  { "stay", MIN, 0, { 3, 2, 2, 1, 1, 4 }, 1, { { 0, H, 16, -1 } } },
  { "i-iv", MIN, 0, { 3, 3, 3, 1, 2, 4 }, 4, { { 0, H, 4, -1 }, { 5, MIN, 4, -1 }, { 0, H, 4, -1 }, { 5, MIN, 4, -1 } } },
  { "dorian vamp", MIN, 0, { 4, 2, 3, 1, 3, 6 }, 4, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 }, { 5, DOM, 4, -1 } } },
  { "minor blues", MIN, 0, { 0, 1, 1, 8, 2, 0 }, 7, { { 0, H, 16, -1 }, { 5, MIN, 8, -1 }, { 0, H, 8, -1 }, { 8, DOM, 4, -1 }, { 7, ALT, 4, -1 }, { 0, H, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "i-iv-bVII-bIII", MIN, 1, { 3, 2, 3, 0, 2, 2 }, 4, { { 0, H, 4, -1 }, { 5, MIN, 4, -1 }, { 10, DOM, 4, -1 }, { 3, MAJ, 4, -1 } } },
  { "descent", MIN, 1, { 2, 3, 3, 1, 2, 1 }, 4, { { 0, H, 4, -1 }, { 10, MAJ, 4, -1 }, { 8, MAJ, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "i-bVI-bVII", MIN, 1, { 3, 2, 3, 1, 1, 3 }, 4, { { 0, H, 4, -1 }, { 8, MAJ, 4, -1 }, { 10, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "i-bIII-iv-v", MIN, 1, { 4, 1, 1, 0, 1, 1 }, 4, { { 0, H, 4, -1 }, { 3, MAJ, 4, -1 }, { 5, MIN, 4, -1 }, { 7, MIN, 4, -1 } } },
  { "shout i-ii", MIN, 1, { 1, 5, 1, 0, 0, 3 }, 4, { { 0, H, 2, -1 }, { 2, MIN, 2, -1 }, { 0, H, 2, -1 }, { 2, MIN, 2, -1 } } },
  { "i-bVII vamp", MIN, 1, { 2, 1, 3, 1, 0, 5 }, 4, { { 0, H, 6, -1 }, { 10, DOM, 2, -1 }, { 0, H, 6, -1 }, { 10, DOM, 2, -1 } } },
  { "slide from above", MIN, 1, { 2, 0, 0, 0, 0, 4 }, 4, { { 0, H, 7, -1 }, { 1, H, 1, -1 }, { 0, H, 7, -1 }, { 1, H, 1, -1 } } },
  { "minor ii-V", MIN, 2, { 2, 3, 2, 2, 5, 0 }, 4, { { 0, H, 4, -1 }, { 2, HDIM, 4, -1 }, { 7, ALT, 4, -1 }, { 0, H, 4, -1 } } },
  { "i-IV-bVII-bIII", MIN, 2, { 3, 2, 3, 0, 3, 1 }, 4, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 10, MAJ, 4, -1 }, { 3, MAJ, 4, -1 } } },
  { "bVI-ii-V", MIN, 2, { 2, 3, 2, 2, 3, 0 }, 5, { { 0, H, 4, -1 }, { 8, MAJ, 4, -1 }, { 2, HDIM, 2, -1 }, { 7, ALT, 2, -1 }, { 0, H, 4, -1 } } },
  { "to relative major", MIN, 2, { 3, 3, 3, 0, 3, 0 }, 5, { { 0, H, 4, -1 }, { 5, MIN, 2, -1 }, { 10, DOM, 2, -1 }, { 3, MAJ, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "minor cycle", MIN, 2, { 1, 3, 2, 0, 4, 0 }, 7, { { 0, H, 4, -1 }, { 5, MIN, 2, -1 }, { 10, DOM, 2, -1 }, { 3, MAJ, 2, -1 }, { 8, MAJ, 2, -1 }, { 2, HDIM, 2, -1 }, { 7, ALT, 2, -1 } } },
  { "minor tritone", MIN, 3, { 2, 2, 1, 1, 3, 1 }, 5, { { 0, H, 4, -1 }, { 2, HDIM, 2, -1 }, { 1, DOM, 2, -1 }, { 0, H, 4, -1 }, { 1, DOM, 4, -1 } } },
  { "planing down", MIN, 3, { 4, 1, 1, 0, 1, 3 }, 4, { { 0, H, 4, -1 }, { 10, MIN, 4, -1 }, { 8, MIN, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "phrygian", MIN, 3, { 3, 1, 1, 0, 1, 3 }, 4, { { 0, H, 4, -1 }, { 1, MAJ, 4, -1 }, { 0, H, 4, -1 }, { 1, MAJ, 4, -1 } } },
  { "side-slip", MIN, 4, { 3, 1, 1, 1, 2, 4 }, 5, { { 0, H, 4, -1 }, { 1, MIN, 4, -1 }, { 0, H, 4, -1 }, { 11, MIN, 2, -1 }, { 0, H, 2, -1 } } },
  { "minor thirds", MIN, 4, { 2, 1, 0, 0, 3, 1 }, 4, { { 0, H, 4, -1 }, { 3, MIN, 4, -1 }, { 6, MIN, 4, -1 }, { 9, MIN, 4, -1 } } },
  { "pedal", MIN, 4, { 4, 2, 1, 0, 1, 2 }, 4, { { 0, H, 4, -1 }, { 10, MAJ, 4, 0 }, { 8, MAJ, 4, 0 }, { 6, MAJ, 4, 0 } } },
  { "falling dominants", MIN, 4, { 2, 2, 1, 0, 3, 0 }, 6, { { 0, H, 2, -1 }, { 11, DOM, 2, -1 }, { 10, MIN, 2, -1 }, { 9, DOM, 2, -1 }, { 8, MAJ, 4, -1 }, { 7, ALT, 4, -1 } } },
  // ---- home is a dominant chord (blues, funk, soul vamps)
  { "stay", DOM, 0, { 3, 2, 2, 1, 1, 8 }, 1, { { 0, H, 16, -1 } } },
  { "I7-IV7", DOM, 0, { 2, 4, 4, 3, 2, 3 }, 4, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 }, { 5, DOM, 4, -1 } } },
  { "I7-sus", DOM, 0, { 3, 3, 2, 0, 1, 3 }, 4, { { 0, H, 4, -1 }, { 0, SUS, 4, -1 }, { 0, H, 4, -1 }, { 0, SUS, 4, -1 } } },
  { "twelve bar", DOM, 0, { 0, 1, 3, 8, 1, 1 }, 7, { { 0, H, 16, -1 }, { 5, DOM, 8, -1 }, { 0, H, 8, -1 }, { 7, DOM, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "quick-change twelve", DOM, 1, { 0, 1, 2, 8, 1, 0 }, 9, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 8, -1 }, { 5, DOM, 8, -1 }, { 0, H, 8, -1 }, { 7, DOM, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "blues four", DOM, 1, { 2, 3, 4, 1, 1, 1 }, 4, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 }, { 0, H, 4, -1 } } },
  { "blues end", DOM, 1, { 2, 3, 4, 1, 1, 1 }, 4, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 7, DOM, 4, -1 }, { 5, DOM, 4, -1 } } },
  { "IV-#IVdim", DOM, 1, { 2, 4, 3, 2, 3, 0 }, 4, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 6, DIM, 4, -1 }, { 0, H, 4, 7 } } },
  { "bVII-I", DOM, 1, { 1, 1, 3, 1, 0, 5 }, 4, { { 0, H, 6, -1 }, { 10, DOM, 2, -1 }, { 0, H, 6, -1 }, { 10, DOM, 2, -1 } } },
  { "funk slide", DOM, 1, { 1, 0, 1, 0, 0, 5 }, 4, { { 0, H, 7, -1 }, { 1, DOM, 1, -1 }, { 0, H, 7, -1 }, { 11, DOM, 1, -1 } } },
  { "I7-bIII7-IV7", DOM, 1, { 1, 1, 3, 2, 0, 4 }, 4, { { 0, H, 4, -1 }, { 3, DOM, 2, -1 }, { 5, DOM, 2, -1 }, { 0, H, 8, -1 } } },
  { "IV-#IV-V walk", DOM, 1, { 0, 2, 2, 3, 1, 1 }, 4, { { 0, H, 8, -1 }, { 5, DOM, 4, -1 }, { 6, DIM, 2, -1 }, { 7, DOM, 2, -1 } } },
  { "I7-VI7-ii-V", DOM, 2, { 2, 4, 4, 2, 4, 0 }, 4, { { 0, H, 4, -1 }, { 9, DOM, 4, -1 }, { 2, MIN, 4, -1 }, { 7, DOM, 4, -1 } } },
  { "IV-iv", DOM, 2, { 2, 4, 3, 1, 2, 0 }, 5, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 5, MIN, 2, -1 }, { 10, DOM, 2, -1 }, { 0, H, 4, -1 } } },
  { "bVII7", DOM, 2, { 3, 3, 3, 1, 2, 3 }, 4, { { 0, H, 4, -1 }, { 10, DOM, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 } } },
  { "jazz blues", DOM, 2, { 0, 1, 1, 4, 6, 0 }, 14, { { 0, H, 4, -1 }, { 5, DOM, 4, -1 }, { 0, H, 4, -1 }, { 7, MIN, 2, -1 }, { 0, DOM, 2, -1 }, { 5, DOM, 4, -1 }, { 6, DIM, 4, -1 }, { 0, H, 4, -1 }, { 9, DOM, 4, -1 }, { 2, MIN, 4, -1 }, { 7, DOM, 4, -1 }, { 0, H, 2, -1 }, { 9, DOM, 2, -1 }, { 2, MIN, 4, -1 } } },
  { "tritone turn", DOM, 3, { 2, 3, 2, 1, 4, 1 }, 4, { { 0, H, 4, -1 }, { 3, DOM, 4, -1 }, { 8, DOM, 4, -1 }, { 1, DOM, 4, -1 } } },
  { "neighbours", DOM, 3, { 2, 2, 2, 1, 2, 4 }, 5, { { 0, H, 4, -1 }, { 1, DOM, 2, -1 }, { 0, H, 2, -1 }, { 11, DOM, 2, -1 }, { 0, H, 6, -1 } } },
  { "side-slip", DOM, 4, { 3, 1, 1, 1, 2, 4 }, 5, { { 0, H, 4, -1 }, { 1, DOM, 4, -1 }, { 0, H, 4, -1 }, { 11, DOM, 2, -1 }, { 0, H, 2, -1 } } },
  { "tritone cycle", DOM, 4, { 2, 2, 1, 1, 3, 1 }, 4, { { 0, H, 4, -1 }, { 6, ALT, 4, -1 }, { 11, ALT, 4, -1 }, { 4, ALT, 4, -1 } } },
  // ---- home is half-diminished (pad 7)
  { "stay", HDIM, 0, { 3, 3, 3, 3, 3, 3 }, 1, { { 0, H, 16, -1 } } },
  { "to the relative minor", HDIM, 1, { 3, 3, 3, 3, 3, 3 }, 3, { { 0, H, 4, -1 }, { 5, ALT, 4, -1 }, { 10, MIN, 8, -1 } } },
  { "minor ii-V", HDIM, 2, { 3, 3, 3, 3, 3, 3 }, 4, { { 0, H, 4, -1 }, { 5, ALT, 4, -1 }, { 10, MIN, 4, -1 }, { 0, H, 4, -1 } } },
};
static const int NPATHS = (int)(sizeof(PATHS) / sizeof(PATHS[0]));

// ---- comping rhythm cells, one bar of 16ths (p2 = the second bar, for two-bar cells).
// X accent, x hit, g ghost, U/u upper notes only, b lowest note only, - hold, . silence
struct Cell { const char *name; uint8_t dens; const char *p1, *p2; };
static const Cell CELLS_NEOSOUL[] = {
  { "pad", 3, "X---------------", 0 }, { "half", 15, "X-------x-------", 0 }, { "lazy", 20, "X------.....x-..", 0 },
  { "lazy2", 22, "X-----x-------..", 0 }, { "late", 25, "..X-----------x-", 0 }, { "push", 30, "X-------..x-----", 0 },
  { "dilla1", 45, "X--x----x-----x-", 0 }, { "dilla2", 45, "x-----X---x-x---", 0 }, { "float", 40, "...x--X----.x---", 0 },
  { "offbeat", 55, "..x---x---x---x-", 0 }, { "stab", 62, "X.....x...x..x..", 0 }, { "pocket", 70, "X..x..x.x..x..x.", 0 },
  { "busy1", 85, "X.gx..x.g.x..xg.", 0 }, { "busy2", 90, "x.x.g.X.x.g.xx.g", 0 } };
static const Cell CELLS_GOSPEL[] = {
  { "pad", 3, "X---------------", 0 }, { "half", 15, "X-------x-------", 0 }, { "backbeat", 30, "....X.......X...", 0 },
  { "church", 40, "X-----x.....X...", 0 }, { "stabs", 50, "....X.x.....X.x.", 0 }, { "answer", 40, "X-----..x.x.....", 0 },
  { "triplets", 65, "X.x.x.x.X.x.x.x.", 0 }, { "eighths", 70, "X.x.X.x.X.x.X.x.", 0 }, { "build", 80, "x.x.x.x.x.x.X.X.", 0 },
  { "shout", 92, "X.xxX.xxX.xxX.xx", 0 } };
static const Cell CELLS_SOUL[] = {
  { "pad", 3, "X---------------", 0 }, { "half", 15, "X-------x-------", 0 }, { "charleston", 28, "X.....x.........", 0 },
  { "backbeat", 30, "....X.......X...", 0 }, { "dotted", 45, "X..x..x.X..x..x.", 0 }, { "stax", 50, "....X.x.....X...", 0 },
  { "four", 50, "x...X...x...X...", 0 }, { "rock8", 62, "u.b.U.b.u.b.U.b.", 0 }, { "eighths", 68, "x.x.X.x.x.x.X.x.", 0 },
  { "busy", 85, "X.xxx.X.x.xxX.x.", 0 } };
static const Cell CELLS_BLUES[] = {
  { "pad", 3, "X---------------", 0 }, { "half", 15, "X-------x-------", 0 }, { "stop", 25, "X.......X.......", 0 },
  { "charleston", 28, "X.....x.........", 0 }, { "backbeat", 35, "....X.......X...", 0 }, { "push4", 45, "x.....x...X...x.", 0 },
  { "shuffle", 55, "x.x.x.x.x.x.x.x.", 0 }, { "rock8", 70, "u.b.U.b.u.b.U.b.", 0 }, { "triplets", 75, "X.x.x.x.X.x.x.x.", 0 },
  { "drive", 88, "X.x.g.x.X.g.x.x.", 0 } };
static const Cell CELLS_JAZZ[] = {
  { "pad", 3, "X---------------", 0 }, { "half", 12, "X-------x-------", 0 }, { "sparse", 15, "......x.........", 0 },
  { "and4", 22, "X.............x.", 0 }, { "charleston", 25, "X.....x.........", 0 }, { "reverse", 30, "..x.....x.......", 0 },
  { "call", 35, "X.....x.........", "..x.....x...x..." }, { "garland", 45, "..x...x...x...x.", 0 },
  { "four", 55, "x...x...x...x...", 0 }, { "kelly", 60, "X...x.x...x.x...", 0 }, { "busy", 85, "X.x.g.x.X.g.x.x.", 0 } };
static const Cell CELLS_FUNK[] = {
  { "one", 12, "X-......x.......", 0 }, { "stabs", 35, "X.....x.....x...", 0 },
  { "question", 35, "X..x..x.........", "........x..x.xx." }, { "push", 45, "X..x......x..x..", 0 },
  { "syncop", 50, "..x..x....x..x..", 0 }, { "clav", 58, "X..x..x...x..x..", "x..x..x.x..x.x.." },
  { "chicken", 72, "x.gxg.x.gxg.x.g.", 0 }, { "ghosts", 85, "Xgxg.gxgXg.gxgx.", 0 } };
struct CellSet { const Cell *c; uint8_t n; };
static const CellSet CELLS[NSTYLE] = {
  { CELLS_NEOSOUL, sizeof(CELLS_NEOSOUL) / sizeof(Cell) }, { CELLS_GOSPEL, sizeof(CELLS_GOSPEL) / sizeof(Cell) },
  { CELLS_SOUL, sizeof(CELLS_SOUL) / sizeof(Cell) }, { CELLS_BLUES, sizeof(CELLS_BLUES) / sizeof(Cell) },
  { CELLS_JAZZ, sizeof(CELLS_JAZZ) / sizeof(Cell) }, { CELLS_FUNK, sizeof(CELLS_FUNK) / sizeof(Cell) } };

// ---- line rhythms (16th steps, 1 or 2 bars), how busy, and the styles that like them (bits)
struct AD { uint8_t a, d; };
struct LineRhy { const char *name; uint8_t dens; uint8_t fav; uint8_t n; AD r[12]; };
static const LineRhy LINE_RHY[] = {
  { "long3", 10, 0, 3, { { 0, 6 }, { 6, 2 }, { 8, 8 } } },
  { "slow", 10, 0, 3, { { 0, 4 }, { 4, 4 }, { 8, 8 } } },
  { "two bars long", 12, B(NEOSOUL), 4, { { 4, 4 }, { 8, 4 }, { 12, 12 }, { 28, 4 } } },
  { "pickup", 20, B(BLUES) | B(GOSPEL), 3, { { 10, 2 }, { 12, 2 }, { 14, 2 } } },
  { "dotted", 25, B(BLUES) | B(SOUL), 5, { { 0, 3 }, { 3, 1 }, { 4, 4 }, { 8, 4 }, { 12, 4 } } },
  { "late", 30, B(NEOSOUL), 4, { { 6, 2 }, { 8, 2 }, { 10, 2 }, { 12, 4 } } },
  { "call", 30, B(BLUES) | B(GOSPEL) | B(SOUL), 3, { { 2, 2 }, { 4, 2 }, { 6, 6 } } },
  { "answer late", 35, B(FUNK) | B(SOUL), 3, { { 8, 2 }, { 10, 2 }, { 12, 4 } } },
  { "two bars answer", 28, 0, 7, { { 0, 4 }, { 4, 2 }, { 6, 2 }, { 8, 8 }, { 24, 2 }, { 26, 2 }, { 28, 4 } } },
  { "syncopated", 45, B(FUNK) | B(NEOSOUL), 5, { { 0, 3 }, { 3, 3 }, { 6, 2 }, { 8, 3 }, { 11, 5 } } },
  { "turn", 45, B(JAZZ), 6, { { 0, 1 }, { 1, 1 }, { 2, 2 }, { 4, 2 }, { 6, 2 }, { 8, 8 } } },
  { "eighths", 50, B(JAZZ) | B(SOUL), 7, { { 0, 2 }, { 2, 2 }, { 4, 2 }, { 6, 2 }, { 8, 2 }, { 10, 2 }, { 12, 4 } } },
  { "lilt", 55, B(JAZZ), 9, { { 0, 2 }, { 2, 1 }, { 3, 1 }, { 4, 2 }, { 6, 2 }, { 8, 2 }, { 10, 1 }, { 11, 1 }, { 12, 4 } } },
  { "burst", 62, B(GOSPEL) | B(FUNK), 8, { { 2, 1 }, { 3, 1 }, { 4, 1 }, { 5, 1 }, { 6, 2 }, { 8, 4 }, { 12, 2 }, { 14, 2 } } },
  { "bebop", 65, B(JAZZ), 8, { { 0, 2 }, { 2, 2 }, { 4, 2 }, { 6, 2 }, { 8, 2 }, { 10, 2 }, { 12, 2 }, { 14, 2 } } },
  { "riff 16", 70, B(FUNK), 8, { { 0, 1 }, { 1, 1 }, { 3, 1 }, { 4, 2 }, { 8, 1 }, { 9, 1 }, { 11, 1 }, { 12, 2 } } },
  { "funky", 75, B(FUNK), 8, { { 0, 1 }, { 2, 1 }, { 3, 1 }, { 6, 2 }, { 8, 1 }, { 10, 1 }, { 11, 1 }, { 14, 2 } } },
  { "run", 85, B(GOSPEL) | B(JAZZ), 10, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 }, { 4, 1 }, { 5, 1 }, { 6, 1 }, { 7, 1 }, { 8, 4 }, { 12, 4 } } },
};
static const int NRHY = (int)(sizeof(LINE_RHY) / sizeof(LINE_RHY[0]));
enum { C_ARCH, C_FALL, C_RISE, C_VALLEY, C_WAVE, C_HOOK, C_LEAPFALL, C_ZIGZAG, NCONT };

// ---- licks: (step, length, semitones above the chord root, flag 1 = crushed grace note)
struct LN { uint8_t a, d; int8_t off; uint8_t g; };
struct Lick { const char *name; uint8_t qm; uint8_t oct; uint8_t n; LN x[12]; };
static const uint8_t QM_MAJ = B(MAJ), QM_MIN = B(MIN), QM_DOM = B(DOM) | B(ALT), QM_SUS = B(SUS);
static const Lick LICKS_NEOSOUL[] = {
  { "ninth fall", QM_MAJ | QM_MIN | QM_DOM | QM_SUS, 0, 4, { { 0, 3, 14, 0 }, { 3, 1, 12, 0 }, { 4, 2, 9, 0 }, { 6, 6, 7, 0 } } },
  { "sus float", QM_DOM | QM_SUS | QM_MAJ, 0, 3, { { 0, 4, 5, 0 }, { 4, 4, 4, 0 }, { 8, 8, 2, 0 } } },
  { "chromatic lean", QM_MAJ | QM_MIN, 0, 4, { { 2, 2, 1, 0 }, { 4, 6, 2, 0 }, { 10, 2, 4, 0 }, { 12, 4, 7, 0 } } },
  { "lazy pentatonic", QM_MAJ | QM_DOM, 0, 4, { { 4, 2, 9, 0 }, { 6, 2, 7, 0 }, { 8, 4, 4, 0 }, { 12, 4, 2, 0 } } },
  { "minor ninth up", QM_MIN, 0, 4, { { 0, 2, 3, 0 }, { 2, 2, 7, 0 }, { 4, 2, 10, 0 }, { 6, 10, 14, 0 } } },
  { "grace ninth", QM_MAJ | QM_MIN | QM_DOM, 0, 4, { { 0, 1, 13, 1 }, { 0, 6, 14, 0 }, { 6, 2, 10, 0 }, { 8, 8, 7, 0 } } },
  { "fourths", QM_MIN | QM_SUS, 0, 4, { { 0, 2, 5, 0 }, { 2, 2, 10, 0 }, { 4, 2, 15, 0 }, { 6, 10, 14, 0 } } },
  { "eleven to nine", QM_MIN, 0, 3, { { 0, 4, 17, 0 }, { 4, 4, 15, 0 }, { 8, 8, 14, 0 } } },
  { "soft blues", QM_MIN | QM_DOM, 0, 5, { { 0, 2, 10, 0 }, { 2, 2, 7, 0 }, { 4, 1, 6, 0 }, { 5, 1, 5, 0 }, { 6, 10, 3, 0 } } },
  { "sixths sigh", QM_MAJ, 0, 3, { { 0, 4, 9, 0 }, { 4, 4, 7, 0 }, { 8, 8, 4, 0 } } } };
static const Lick LICKS_GOSPEL[] = {
  { "gospel run down", QM_MAJ | QM_DOM | QM_MIN, 0, 7, { { 0, 1, 12, 0 }, { 1, 1, 10, 0 }, { 2, 1, 7, 0 }, { 3, 1, 6, 0 }, { 4, 1, 5, 0 }, { 5, 1, 3, 0 }, { 6, 4, 0, 0 } } },
  { "diminished run", QM_MAJ | QM_DOM, 0, 7, { { 0, 1, 1, 0 }, { 1, 1, 4, 0 }, { 2, 1, 7, 0 }, { 3, 1, 10, 0 }, { 4, 1, 13, 0 }, { 5, 1, 16, 0 }, { 6, 6, 19, 0 } } },
  { "walk-up in octaves", QM_MAJ | QM_DOM, 1, 6, { { 0, 2, 4, 0 }, { 2, 2, 5, 0 }, { 4, 2, 7, 0 }, { 6, 2, 9, 0 }, { 8, 2, 11, 0 }, { 10, 6, 12, 0 } } },
  { "pentatonic cascade", QM_MAJ | QM_DOM, 0, 9, { { 0, 1, 16, 0 }, { 1, 1, 14, 0 }, { 2, 1, 12, 0 }, { 3, 1, 9, 0 }, { 4, 1, 7, 0 }, { 5, 1, 4, 0 }, { 6, 1, 2, 0 }, { 7, 1, 0, 0 }, { 8, 6, 4, 0 } } },
  { "crushed sixth", QM_MAJ | QM_DOM, 0, 5, { { 0, 1, 3, 1 }, { 0, 2, 4, 0 }, { 2, 2, 7, 0 }, { 4, 2, 9, 0 }, { 6, 6, 7, 0 } } },
  { "amen sigh", QM_MAJ, 0, 3, { { 0, 4, 9, 0 }, { 4, 4, 7, 0 }, { 8, 8, 4, 0 } } },
  { "gospel run up", QM_DOM | QM_MAJ, 0, 5, { { 0, 1, -5, 0 }, { 1, 1, -3, 0 }, { 2, 1, 0, 0 }, { 3, 1, 2, 0 }, { 4, 4, 4, 0 } } },
  { "sixth and back", QM_DOM | QM_MAJ, 0, 6, { { 0, 2, 9, 0 }, { 2, 2, 7, 0 }, { 4, 2, 4, 0 }, { 6, 2, 2, 0 }, { 8, 4, 4, 0 }, { 12, 4, 0, 0 } } },
  { "minor shout", QM_MIN, 0, 6, { { 0, 1, 10, 0 }, { 1, 1, 7, 0 }, { 2, 1, 5, 0 }, { 3, 1, 3, 0 }, { 4, 2, 5, 0 }, { 6, 6, 3, 0 } } } };
static const Lick LICKS_SOUL[] = {
  { "crushed third", QM_DOM | QM_MAJ, 0, 5, { { 0, 1, 3, 1 }, { 0, 4, 4, 0 }, { 4, 2, 0, 0 }, { 6, 2, -2, 0 }, { 8, 6, 0, 0 } } },
  { "hammered fifth", QM_DOM | QM_MAJ | QM_MIN, 0, 6, { { 0, 2, 7, 0 }, { 2, 2, 7, 0 }, { 4, 2, 7, 0 }, { 6, 2, 7, 0 }, { 8, 2, 5, 0 }, { 10, 6, 3, 0 } } },
  { "sixth and back", QM_DOM | QM_MAJ, 0, 6, { { 0, 2, 9, 0 }, { 2, 2, 7, 0 }, { 4, 2, 4, 0 }, { 6, 2, 2, 0 }, { 8, 4, 4, 0 }, { 12, 4, 0, 0 } } },
  { "blues fall", QM_DOM | QM_MAJ | QM_MIN, 0, 5, { { 0, 2, 7, 0 }, { 2, 2, 6, 0 }, { 4, 2, 5, 0 }, { 6, 2, 3, 0 }, { 8, 6, 0, 0 } } },
  { "gospel run up", QM_DOM | QM_MAJ, 0, 5, { { 0, 1, -5, 0 }, { 1, 1, -3, 0 }, { 2, 1, 0, 0 }, { 3, 1, 2, 0 }, { 4, 4, 4, 0 } } },
  { "sixths sigh", QM_MAJ, 0, 3, { { 0, 4, 9, 0 }, { 4, 4, 7, 0 }, { 8, 8, 4, 0 } } },
  { "sus float", QM_DOM | QM_SUS | QM_MAJ, 0, 3, { { 0, 4, 5, 0 }, { 4, 4, 4, 0 }, { 8, 8, 2, 0 } } },
  { "turnaround line", QM_DOM | QM_MAJ, 0, 4, { { 0, 4, 12, 0 }, { 4, 4, 11, 0 }, { 8, 4, 10, 0 }, { 12, 4, 9, 0 } } },
  { "minor soul cry", QM_MIN, 0, 5, { { 0, 4, 10, 0 }, { 4, 1, 11, 1 }, { 4, 2, 12, 0 }, { 6, 2, 10, 0 }, { 8, 8, 7, 0 } } } };
static const Lick LICKS_BLUES[] = {
  { "blues fall", QM_DOM | QM_MAJ | QM_MIN, 0, 5, { { 0, 2, 7, 0 }, { 2, 2, 6, 0 }, { 4, 2, 5, 0 }, { 6, 2, 3, 0 }, { 8, 6, 0, 0 } } },
  { "crushed third", QM_DOM | QM_MAJ, 0, 5, { { 0, 1, 3, 1 }, { 0, 4, 4, 0 }, { 4, 2, 0, 0 }, { 6, 2, -2, 0 }, { 8, 6, 0, 0 } } },
  { "hammered fifth", QM_DOM | QM_MAJ | QM_MIN, 0, 6, { { 0, 2, 7, 0 }, { 2, 2, 7, 0 }, { 4, 2, 7, 0 }, { 6, 2, 7, 0 }, { 8, 2, 5, 0 }, { 10, 6, 3, 0 } } },
  { "flat five", QM_DOM | QM_MIN, 0, 4, { { 0, 2, 3, 0 }, { 2, 2, 5, 0 }, { 4, 2, 6, 0 }, { 6, 6, 7, 0 } } },
  { "pentatonic run", QM_DOM | QM_MIN, 0, 8, { { 0, 1, 12, 0 }, { 1, 1, 10, 0 }, { 2, 1, 7, 0 }, { 3, 1, 5, 0 }, { 4, 1, 3, 0 }, { 5, 1, 0, 0 }, { 6, 2, -2, 0 }, { 8, 8, 0, 0 } } },
  { "minor blues cry", QM_MIN | QM_DOM, 0, 5, { { 0, 4, 10, 0 }, { 4, 1, 11, 1 }, { 4, 2, 12, 0 }, { 6, 2, 10, 0 }, { 8, 8, 7, 0 } } },
  { "turnaround fill", QM_DOM | QM_MIN, 0, 6, { { 0, 2, 7, 0 }, { 2, 2, 10, 0 }, { 4, 2, 12, 0 }, { 6, 2, 14, 0 }, { 8, 2, 15, 0 }, { 10, 6, 12, 0 } } },
  { "top note over a falling line", QM_DOM, 0, 8, { { 0, 2, 12, 0 }, { 0, 2, 10, 0 }, { 2, 2, 12, 0 }, { 2, 2, 7, 0 }, { 4, 2, 12, 0 }, { 4, 2, 6, 0 }, { 6, 6, 12, 0 }, { 6, 6, 5, 0 } } },
  { "chromatic sixths", QM_DOM | QM_MAJ, 0, 8, { { 0, 2, 4, 0 }, { 0, 2, -5, 0 }, { 2, 2, 3, 0 }, { 2, 2, -6, 0 }, { 4, 2, 2, 0 }, { 4, 2, -7, 0 }, { 6, 6, 0, 0 }, { 6, 6, -8, 0 } } },
  { "tritone shake", QM_DOM, 0, 7, { { 0, 1, 4, 0 }, { 1, 1, 10, 0 }, { 2, 1, 4, 0 }, { 3, 1, 10, 0 }, { 4, 1, 4, 0 }, { 5, 1, 10, 0 }, { 6, 6, 4, 0 } } } };
static const Lick LICKS_JAZZ[] = {
  { "enclosure", QM_DOM | QM_MAJ | QM_MIN | QM_SUS, 0, 3, { { 0, 2, 2, 0 }, { 2, 2, -1, 0 }, { 4, 6, 0, 0 } } },
  { "turnaround line", QM_DOM | QM_MAJ, 0, 4, { { 0, 4, 12, 0 }, { 4, 4, 11, 0 }, { 8, 4, 10, 0 }, { 12, 4, 9, 0 } } },
  { "bebop down", QM_DOM, 0, 7, { { 0, 2, 14, 0 }, { 2, 2, 12, 0 }, { 4, 2, 11, 0 }, { 6, 2, 10, 0 }, { 8, 2, 9, 0 }, { 10, 2, 7, 0 }, { 12, 4, 4, 0 } } },
  { "dominant arpeggio", QM_DOM, 0, 7, { { 0, 2, 4, 0 }, { 2, 2, 7, 0 }, { 4, 2, 10, 0 }, { 6, 2, 14, 0 }, { 8, 2, 13, 0 }, { 10, 2, 10, 0 }, { 12, 4, 9, 0 } } },
  { "major bebop", QM_MAJ, 0, 7, { { 0, 2, 4, 0 }, { 2, 2, 7, 0 }, { 4, 2, 11, 0 }, { 6, 2, 14, 0 }, { 8, 2, 12, 0 }, { 10, 2, 11, 0 }, { 12, 4, 7, 0 } } },
  { "minor bebop", QM_MIN, 0, 7, { { 0, 2, 3, 0 }, { 2, 2, 7, 0 }, { 4, 2, 10, 0 }, { 6, 2, 14, 0 }, { 8, 2, 12, 0 }, { 10, 2, 10, 0 }, { 12, 4, 7, 0 } } },
  { "approach the third", QM_DOM | QM_MAJ, 0, 4, { { 0, 2, 7, 0 }, { 2, 2, 5, 0 }, { 4, 2, 3, 0 }, { 6, 6, 4, 0 } } },
  { "ninth fall", QM_MAJ | QM_MIN | QM_DOM, 0, 4, { { 0, 3, 14, 0 }, { 3, 1, 12, 0 }, { 4, 2, 9, 0 }, { 6, 6, 7, 0 } } },
  { "fourths", QM_MIN | QM_SUS, 0, 4, { { 0, 2, 5, 0 }, { 2, 2, 10, 0 }, { 4, 2, 15, 0 }, { 6, 10, 14, 0 } } },
  { "guide tone fall", QM_DOM | QM_MIN, 0, 3, { { 0, 4, 10, 0 }, { 4, 4, 9, 0 }, { 8, 8, 4, 0 } } } };
static const Lick LICKS_FUNK[] = {
  { "pentatonic riff", QM_DOM | QM_MIN, 1, 8, { { 0, 1, 0, 0 }, { 2, 1, 3, 0 }, { 3, 1, 5, 0 }, { 6, 1, 7, 0 }, { 7, 1, 5, 0 }, { 8, 2, 3, 0 }, { 10, 1, 0, 0 }, { 14, 2, -2, 0 } } },
  { "high riff", QM_DOM | QM_MIN, 1, 8, { { 0, 2, 12, 0 }, { 3, 1, 10, 0 }, { 4, 1, 7, 0 }, { 6, 1, 10, 0 }, { 8, 1, 12, 0 }, { 11, 1, 10, 0 }, { 12, 2, 7, 0 }, { 14, 2, 5, 0 } } },
  { "blues sixteenths", QM_DOM | QM_MIN, 0, 5, { { 0, 1, 7, 0 }, { 1, 1, 6, 0 }, { 2, 1, 5, 0 }, { 3, 1, 3, 0 }, { 4, 2, 0, 0 } } },
  { "dorian hook", QM_MIN | QM_DOM, 1, 7, { { 0, 1, 9, 0 }, { 2, 1, 10, 0 }, { 3, 1, 9, 0 }, { 4, 2, 7, 0 }, { 8, 1, 3, 0 }, { 10, 1, 5, 0 }, { 11, 1, 7, 0 } } },
  { "flat five", QM_DOM | QM_MIN, 0, 4, { { 0, 2, 3, 0 }, { 2, 2, 5, 0 }, { 4, 2, 6, 0 }, { 6, 6, 7, 0 } } },
  { "crushed stab", QM_DOM, 0, 4, { { 0, 1, 3, 1 }, { 0, 1, 4, 0 }, { 3, 1, 10, 0 }, { 6, 2, 12, 0 } } } };
struct LickSet { const Lick *l; uint8_t n; };
static const LickSet LICKS[NSTYLE] = {
  { LICKS_NEOSOUL, sizeof(LICKS_NEOSOUL) / sizeof(Lick) }, { LICKS_GOSPEL, sizeof(LICKS_GOSPEL) / sizeof(Lick) },
  { LICKS_SOUL, sizeof(LICKS_SOUL) / sizeof(Lick) }, { LICKS_BLUES, sizeof(LICKS_BLUES) / sizeof(Lick) },
  { LICKS_JAZZ, sizeof(LICKS_JAZZ) / sizeof(Lick) }, { LICKS_FUNK, sizeof(LICKS_FUNK) / sizeof(Lick) } };

// ---- textures (what kind of playing a section is) and the knob step they need
enum { T_PAD, T_COMP, T_SPARSE, T_BROKEN, T_RIFF, T_LINE, T_BLOCK, T_OCT, NTEX };
static const uint8_t TEX_ZONE[NTEX] = { 0, 0, 0, 0, 1, 2, 3, 3 };
static const char *const TEX_NAME[NTEX] = { "pad", "comp", "sparse", "broken", "riff", "linechords", "block", "octaves" };
enum { LH_ROOT, LH_SHELL, LH_FIFTH, LH_TENTH, LH_OCTAVE, NLH };

// ---- the styles
struct StyleDef {
  float laid0, laidS;              // laid back (ms): laid0 + laidS * (1 - hands)
  int8_t feel[4];                  // extra delay per layer (ms)
  uint8_t topLo, topHi, lineLo, lineHi;
  float roll, blue, antic, approach;
  uint8_t tex[NTEX];
  uint8_t pace[3];                 // slow, normal, fast chord changes
  uint8_t lh[NLH];                 // left hand: root, shell, fifth, tenth, octave
  uint8_t maxNotes;
  int8_t colShift;
  float stacc;                     // 1 = normal note lengths, small = short and percussive
  uint8_t tremolo;                 // tremolo endings allowed
};
static const StyleDef STYLES[NSTYLE] = {
  { 20, 10, { 0, 6, 4, 10 }, 65, 79, 64, 86, 16, 0.35f, 0.35f, 0.15f, { 5, 6, 4, 2, 1, 5, 1, 3 }, { 3, 5, 1 }, { 3, 0, 2, 0, 1 }, 5, 0, 1.0f, 0 },
  { 8, 6, { 0, 3, 2, 5 }, 65, 81, 64, 88, 10, 0.4f, 0.4f, 0.35f, { 3, 6, 2, 1, 4, 5, 4, 4 }, { 2, 5, 2 }, { 2, 0, 1, 2, 4 }, 5, 0, 1.0f, 1 },
  { 8, 6, { 0, 3, 2, 4 }, 63, 77, 62, 84, 8, 0.45f, 0.3f, 0.15f, { 2, 7, 3, 1, 5, 5, 2, 3 }, { 2, 5, 2 }, { 4, 1, 1, 1, 2 }, 4, -1, 0.9f, 1 },
  { 10, 8, { 0, 2, 2, 4 }, 62, 77, 62, 86, 10, 0.6f, 0.3f, 0.1f, { 2, 6, 3, 1, 4, 6, 1, 3 }, { 1, 6, 1 }, { 2, 4, 0, 1, 1 }, 4, -1, 1.0f, 2 },
  { 6, 4, { 0, 2, 2, 3 }, 64, 79, 62, 88, 6, 0.15f, 0.35f, 0.15f, { 2, 6, 4, 1, 1, 8, 4, 2 }, { 2, 5, 2 }, { 1, 5, 0, 2, 0 }, 5, 0, 1.0f, 0 },
  { 2, 3, { 0, 0, 0, 1 }, 60, 74, 60, 82, 3, 0.25f, 0.25f, 0.3f, { 1, 9, 4, 0, 6, 3, 0, 4 }, { 1, 6, 1 }, { 2, 0, 0, 0, 5 }, 3, 0, 0.35f, 0 },
};

// ============================================================================ the player
class Engine {
 public:
  NoteFn out = 0;
#ifdef JAM_LAB
  void (*outL)(uint8_t note, uint8_t vel, uint8_t layer) = 0;   // the lab also wants the layer
  void (*logFn)(const char *) = 0;                        // what the player decides, for the lab
  void (*chordFn)(uint32_t step, uint8_t len, uint8_t root, uint8_t q) = 0;
#endif

  void seed(uint32_t s) { rng.s = s ? s : 1; }
  void setKey(uint8_t k) { k %= 12; if (k != key) { key = k; if (playing) pendKey = true; } }
  void setStyle(uint8_t st) { st %= NSTYLE; if (st != style) { style = st; if (playing) pendStyle = true; } }
  uint8_t getKey() const { return key; }
  uint8_t getStyle() const { return style; }
  void setControls(uint8_t knob127, uint8_t slider127) { knob = knob127 / 127.0f; slider = slider127 / 127.0f; }
  // The chord pad held (0..6 = pads 1-7), or -1 when all are let go (stop)
  void setHome(int8_t pad) {
    if (pad == home) return;
    home = pad;
    if (pad >= 0 && playing) pendHome = true;
  }
  // Pads 9-12: 0 surprise chord, 1 turnaround, 2 walk-up, 3 fill
  void move(uint8_t m) { if (playing) pendMove = (uint8_t)(m + 1); }
  float tempoBpm() const { return stepMs > 0 ? 15000.0f / stepMs : 90.0f; }

  // Call at every 16th note of the beat grid (stepIndex counts 16ths, 16 per bar)
  void step(uint32_t s, uint32_t now, float stepMsIn) {
    stepMs = stepMsIn;
    nowMs = now;
    if (home < 0) { if (playing) release(now); return; }
    if (!playing) { begin(s, now); return; }
    schedule(s + 1, now, stepMs);
    plan(s + 2);
  }

  // Call often: sends the notes that are due
  void service(uint32_t now) {
    for (uint16_t i = 0; i < qn;) {
      if ((int32_t)(now - qu[i].t) >= 0) {
        QEv e = qu[i];
        qu[i] = qu[--qn];
        fire(e);
      } else i++;
    }
  }

  // All notes off now (mode change, panic)
  void stopAll() {
    qn = 0; nev = 0;
    for (int n = 0; n < 128; n++) if (sounding[n]) { sounding[n] = 0; send((uint8_t)n, 0, soundLayer[n]); }
    playing = false; home = -1;
    pendHome = pendKey = pendStyle = false; pendMove = 0;
  }
  // Forget everything without sending (connection lost)
  void silentReset() {
    qn = 0; nev = 0;
    memset(sounding, 0, sizeof(sounding));
    playing = false; home = -1;
    pendHome = pendKey = pendStyle = false; pendMove = 0;
  }
  bool isPlaying() const { return playing; }

  // A soft preview when the key or the style is chosen (pad 8): the home chord of the key, in the
  // style's colours. Only while not playing.
  void preview(uint32_t now) {
    if (playing) return;
    for (int n = 0; n < 128; n++) if (sounding[n]) { sounding[n] = 0; send((uint8_t)n, 0, soundLayer[n]); }
    qn = 0;
    int r = key, q0 = homeQ(MAJ);
    int8_t cols[5]; uint8_t nc = colour(q0, 2, cols);
    int8_t v[6]; uint8_t nv = 0;
    voiceChord(r, cols, nc, (S().topLo + S().topHi) / 2, S().topLo, S().topHi, 2, v, nv);
    uint8_t vel = 52;
    float len = style == FUNK ? 160.0f : 900.0f;
    for (uint8_t i = 0; i < nv; i++) note(v[i], vel - (i == nv - 1 ? 0 : 4), now + i * (uint32_t)S().roll, len);
    note(36 + pcOf(r - 36), vel - 8, now, len, L_L);
    if (style == FUNK) for (uint8_t i = 0; i < nv; i++) note(v[i], vel - 6, now + 250, len);
  }

 private:
  // ------------------------------------------------------------------ state
  Rng rng;
  uint8_t key = 0, style = NEOSOUL;
  float knob = 0.3f, slider = 0.3f;
  int8_t home = -1;
  bool playing = false, pendHome = false, pendKey = false, pendStyle = false;
  uint8_t pendMove = 0;
  float stepMs = 166.7f;
  uint32_t nowMs = 0;

  // ---- output queue: notes with their times (ms)
  struct QEv { uint32_t t; uint16_t id; uint8_t n, v, layer; };
  static const uint16_t QMAX = 220;
  QEv qu[QMAX];
  uint16_t qn = 0;
  uint16_t sounding[128] = { 0 };
  uint8_t soundLayer[128] = { 0 };
  uint16_t idCtr = 0;

  void send(uint8_t n, uint8_t v, uint8_t layer = 0) {
#ifdef JAM_LAB
    if (outL) { outL(n, v, layer); return; }
#else
    (void)layer;
#endif
    if (out) out(n, v);
  }
  void fire(const QEv &e) {
    if (e.v) {
      if (sounding[e.n]) send(e.n, 0, soundLayer[e.n]);  // same note again: restart it cleanly
      sounding[e.n] = e.id; soundLayer[e.n] = e.layer;
      send(e.n, e.v, e.layer);
    } else if (sounding[e.n] == e.id) {  // only end the note this off belongs to
      sounding[e.n] = 0;
      send(e.n, 0, e.layer);
    }
  }
  void note(int n, int vel, uint32_t t, float dur, uint8_t layer = L_R) {
    if (n < 0 || n > 127 || qn + 2 > QMAX) return;
    if (dur < 40) dur = 40;
    if (++idCtr == 0) idCtr = 1;
    qu[qn++] = { t, idCtr, (uint8_t)n, (uint8_t)clampi(vel, 1, 127), layer };
    qu[qn++] = { t + (uint32_t)dur, idCtr, (uint8_t)n, 0, layer };
  }
  // notes still to end later than t end at t (a new section starts: old chords let go)
  void trimOffs(uint32_t t) {
    for (uint16_t i = 0; i < qn; i++) if (!qu[i].v && (int32_t)(qu[i].t - t) > 0) qu[i].t = t;
  }

  // ---- planned notes of the current section (positions in 1/16 of a 16th from the section start)
  struct Ev { uint16_t pos; int16_t off; uint16_t len; uint8_t note, vel, layer; };
  static const uint16_t EMAX = 480;
  Ev ev[EMAX];
  uint16_t nev = 0;
  uint16_t blockFrom = 0;              // first event of the block being made
  float blockHands[8];                 // the slider when each block was made (loudness follows at once)

  // ---- the section
  struct Seg { uint16_t st; uint8_t n; int8_t r; uint8_t q; int8_t bass; };
  static const uint8_t SMAX = 56;
  Seg segs[SMAX];
  uint8_t nseg = 0;
  float tops[SMAX];
  uint32_t secStart = 0;
  uint8_t secBars = 8, blockNext = 0;
  uint8_t z = 0, zUser = 0, tex = T_COMP, shape = 0, pace = 1, lastTex = 255;
  int8_t reg = 0, lastReg = 0, shift = 0;
  int hr = 0, hq = MAJ;
  float swell = 1, push = 0, dk = 0, ds = 0, hands = 0.3f;
  int loT = 65, hiT = 79, loL = 64, hiL = 86;
  float swingAmt = 0.56f, swingUnit = 0.25f;
  // texture state that lasts a section
  uint8_t cellIdx = 0, lhKind = LH_ROOT, curSeg = 255, riffGap = 8, riffUnit = 1;
  bool counterOn = false;
  int8_t curCols[5]; uint8_t nCur = 0;
  int8_t cur[6]; uint8_t nCurV = 0;
  const char *lhCell = 0;

  // ---- memory
  int8_t voice[6]; uint8_t nvoice = 0;
  int8_t topHist[24]; uint8_t nTop = 0, topPos = 0;
  struct Motif { uint8_t n; AD r[16]; int8_t mv[16]; uint8_t role, rhy, cont; float lift; };
  Motif motifs[10]; uint8_t nMot = 0, motPos = 0;
  Motif riff;
  struct FEntry { uint16_t key; uint16_t bar[3]; uint8_t n; };
  static const uint16_t FMAX = 512;
  FEntry fresh[FMAX];
  uint16_t nFresh = 0;
  enum { K_TEX = 1, K_PATH, K_CELL, K_RHY, K_CONT, K_LICK, K_END };

  const StyleDef &S() const { return STYLES[style]; }
  uint16_t gbar(int st) const { return (uint16_t)((secStart + (uint32_t)st) >> 4); }

  // ------------------------------------------------------------------ freshness memory
  FEntry *fFind(uint16_t k, bool make) {
    for (uint16_t i = 0; i < nFresh; i++) if (fresh[i].key == k) return &fresh[i];
    if (!make) return 0;
    if (nFresh < FMAX) { fresh[nFresh] = { k, { 0, 0, 0 }, 0 }; return &fresh[nFresh++]; }
    return 0;
  }
  void fUse(uint8_t cat, uint16_t idx, uint16_t bar) {
    FEntry *e = fFind((uint16_t)((cat << 10) | idx), true);
    if (!e) return;
    if (e->n < 3) e->bar[e->n++] = bar;
    else { e->bar[0] = e->bar[1]; e->bar[1] = e->bar[2]; e->bar[2] = bar; }
  }
  float fF(uint8_t cat, uint16_t idx, uint16_t bar, int horizon) {
    FEntry *e = fFind((uint16_t)((cat << 10) | idx), false);
    if (!e) return 1.0f;
    float f = 1.0f;
    for (uint8_t i = 0; i < e->n; i++) {
      int d = (int16_t)(uint16_t)(bar - e->bar[i]);
      if (d >= 0 && d < horizon) f *= 0.12f + 0.88f * (float)d / (float)horizon;
    }
    return f;
  }

  int wpick(const float *w, int n) {
    float tot = 0;
    for (int i = 0; i < n; i++) if (w[i] > 0) tot += w[i];
    if (tot <= 0) return rng.below(n);
    float x = rng.f() * tot;
    for (int i = 0; i < n; i++) { if (w[i] <= 0) continue; x -= w[i]; if (x <= 0) return i; }
    return n - 1;
  }

  // ------------------------------------------------------------------ time and touch
  void setSwing() {
    float bpm = tempoBpm();
    switch (style) {
      case NEOSOUL: swingUnit = 0.25f; swingAmt = 0.57f; break;
      case GOSPEL: if (bpm < 100) { swingUnit = 0.5f; swingAmt = 0.65f; } else { swingUnit = 0.25f; swingAmt = 0.55f; } break;
      case SOUL: if (bpm < 100) { swingUnit = 0.5f; swingAmt = 0.6f; } else { swingUnit = 0.25f; swingAmt = 0.54f; } break;
      case BLUES: swingUnit = 0.5f; swingAmt = 0.66f; break;
      case JAZZ: swingUnit = 0.5f; swingAmt = bpm < 140 ? 0.64f : 0.58f; break;
      default: swingUnit = 0.25f; swingAmt = 0.54f; break;
    }
  }
  float swung(float steps) const {
    float beat = steps / 4.0f, u = swingUnit, sw = swingAmt;
    float whole = floorf(beat / (2 * u)) * 2 * u;
    float f = (beat - whole) / (2 * u);
    float f2 = f <= 0.5f ? f / 0.5f * sw : sw + (f - 0.5f) / 0.5f * (1 - sw);
    return (whole + f2 * 2 * u) * 4.0f;
  }
  float shapeOff(float frac) const {
    switch (shape) {
      case 0: return -0.15f + 0.35f * frac;                 // build
      case 1: return 0.12f - 0.3f * frac;                   // calm
      case 2: return 0.15f * sinf(6.2832f * frac);          // wave
      case 4: return 0.05f;                                 // break
      default: return 0;                                    // steady
    }
  }
  float seff(float frac) const { return clampf(hands + ds + shapeOff(frac), 0, 1); }
  float frac(int st) const { return (float)st / (float)(secBars * 16); }

  int vel(char kind, float s, float pos, uint8_t layer, bool top = false) {
    float base = 46 + 38 * s, con = (4 + 30 * s) * (style == FUNK ? 1.3f : 1.0f);
    float v = base + (kind == 'X' ? 0.7f * con : (kind == 'g' ? -1.1f * con : 0));
    v += sinf(3.1416f * clampf(pos, 0, 1)) * (2 + 14 * s) * swell;
    if (layer == L_L) v -= 10;
    if (layer == L_M) v += 6;
    if (top) v += 4 + 4 * s;
    v += rng.uni(-1, 1) * (2 + 3 * s);
    return clampi((int)v, kind == 'g' ? 14 : 24, 118);
  }

  void add(int step, float dur, int pitch, int v, uint8_t layer, float s, float extraMs = 0) {
    while (pitch > 93 && (layer == L_M || layer == L_C)) pitch -= 12;
    if (pitch < 28 || pitch > 100 || step < 0 || nev >= EMAX) return;
    float pos = swung((float)step);
    float laid = S().laid0 + S().laidS * (1 - s);
    float off = laid * (layer == L_L ? 0.6f : 1.0f) + S().feel[layer] + push + rng.uni(-1, 1) * (2 + 5 * s) + extraMs;
    int p16 = (int)(pos * 16 + 0.5f);
    if (p16 < 0 || p16 > 65000) return;
    ev[nev++] = { (uint16_t)p16, (int16_t)clampi((int)off, -600, 2000), (uint16_t)clampi((int)(dur * 16), 2, 65000),
                  (uint8_t)pitch, (uint8_t)clampi(v, 1, 127), layer };
  }

  void chordNotes(int step, float dur, const int8_t *ps0, uint8_t n, char kind, float s, float pos, uint8_t layer = L_R, float roll = -1) {
    if (!n) return;
    int8_t ps[8]; uint8_t m = imin(n, 8);
    memcpy(ps, ps0, m);
    for (uint8_t i = 1; i < m; i++) { int8_t x = ps[i]; int j = i - 1; while (j >= 0 && ps[j] > x) { ps[j + 1] = ps[j]; j--; } ps[j + 1] = x; }
    float r = roll < 0 ? S().roll * (1.25f - s) : roll;
    for (uint8_t i = 0; i < m; i++) {
      bool top = (i == m - 1 && layer == L_R);
      add(step, dur, ps[i], vel(kind, s, pos, layer, top) - (top ? 0 : 3), layer, s, i * r);
    }
  }

  // ------------------------------------------------------------------ the controls, with drift
  static uint8_t zoneOf(float k) { return (uint8_t)imin(4, (int)(clampf(k, 0, 0.999f) * 5)); }
  float keff() const { return clampf(knob + dk, 0, 1); }
  int homeQ(int q) const {
    if ((style == BLUES || style == FUNK) && q == MAJ) return DOM;
    if ((style == BLUES || style == FUNK) && q == HDIM) return MIN;
    return q;
  }

  // ------------------------------------------------------------------ harmony
  uint8_t colour(int q, int zz, int8_t *dst) {
    int lv = zz + (rng.p(0.2f) ? 1 : 0) - (rng.p(0.2f) ? 1 : 0) + S().colShift;
    lv = clampi(lv, 0, 4);
    const Col *c;
    if (style == SOUL && lv == 0 && (q == MAJ || q == MIN)) c = &SOUL_PLAIN[q == MIN][rng.below(2)];
    else { const ColLvl &L = COLOURS[q][lv]; c = &L.o[rng.below(L.n)]; }
    uint8_t n = imin(c->n, S().maxNotes);
    for (uint8_t i = 0; i < n; i++) dst[i] = c->p[i];
    return n;
  }

  // ------------------------------------------------------------------ voicings
  uint8_t candidates(int root, const int8_t *rel, uint8_t nrel, int lo, int hi, int zz, int8_t cand[][6], uint8_t *cn, uint8_t maxc) {
    int8_t pcs[6]; uint8_t np = 0;
    for (uint8_t i = 0; i < nrel; i++) {
      int8_t pc = (int8_t)pcOf(root + rel[i]);
      bool dup = false;
      for (uint8_t j = 0; j < np; j++) if (pcs[j] == pc) dup = true;
      if (!dup && np < 6) pcs[np++] = pc;
    }
    for (uint8_t i = 1; i < np; i++) { int8_t x = pcs[i]; int j = i - 1; while (j >= 0 && pcs[j] > x) { pcs[j + 1] = pcs[j]; j--; } pcs[j + 1] = x; }
    uint8_t nc = 0;
    for (uint8_t r = 0; r < np; r++) {
      int8_t order[6];
      for (uint8_t i = 0; i < np; i++) order[i] = pcs[(r + i) % np];
      for (int b = 40 + pcOf(order[0] - 40); b < 84; b += 12) {
        int8_t v[6]; v[0] = (int8_t)b;
        for (uint8_t i = 1; i < np; i++) { int p = v[i - 1] + 1; while (pcOf(p) != order[i]) p++; v[i] = (int8_t)p; }
        for (int var = 0; var < 3; var++) {
          int8_t c[6]; memcpy(c, v, np);
          if (var == 1) { if (np < 4 || zz < 1) continue; c[np - 2] -= 12; }
          if (var == 2) { if (np < 4 || zz < 2) continue; c[np - 2] -= 12; c[np - 4] -= 12; }
          for (uint8_t i = 1; i < np; i++) { int8_t x = c[i]; int j = i - 1; while (j >= 0 && c[j] > x) { c[j + 1] = c[j]; j--; } c[j + 1] = x; }
          if (c[0] < 50 || c[np - 1] - c[0] > 19 || c[np - 1] < lo || c[np - 1] > hi) continue;
          if (nc < maxc) { memcpy(cand[nc], c, np); cn[nc] = np; nc++; }
        }
      }
    }
    return nc;
  }

  void voiceChord(int root, const int8_t *cols, uint8_t ncol, int want, int lo, int hi, int zz, int8_t *outv, uint8_t &nout) {
    int8_t cand[48][6]; uint8_t cn[48];
    uint8_t nc = candidates(root, cols, ncol, lo, hi, zz, cand, cn, 48);
    if (!nc) nc = candidates(root, cols, ncol, lo - 6, hi + 6, zz, cand, cn, 48);
    if (!nc) { nout = 0; return; }
    float best[3] = { 1e9f, 1e9f, 1e9f }; int bi[3] = { 0, 0, 0 };
    for (uint8_t c = 0; c < nc; c++) {
      int top = cand[c][cn[c] - 1];
      float cost = fabsf((float)(top - want)) * 2.5f;
      if (nvoice) {
        float mv = 0;
        for (uint8_t i = 0; i + 1 < cn[c]; i++) {
          int m = 99;
          for (uint8_t j = 0; j < nvoice; j++) m = imin(m, abs(cand[c][i] - voice[j]));
          mv += m;
        }
        cost += 0.3f * mv;
        if (cn[c] == nvoice && !memcmp(cand[c], voice, nvoice)) cost += 3;
      }
      int c8 = 0, c24 = 0;                       // how often this top note came lately
      for (uint8_t i = 0; i < nTop; i++)
        if (topHist[(topPos + 23 - i) % 24] == top) { c24++; if (i < 8) c8++; }
      cost += 3.0f * c8 + 0.8f * c24 + rng.f() * 2.5f;
      for (int k = 0; k < 3; k++) if (cost < best[k]) {
        for (int m = 2; m > k; m--) { best[m] = best[m - 1]; bi[m] = bi[m - 1]; }
        best[k] = cost; bi[k] = c; break;
      }
    }
    int avail = nc < 3 ? nc : 3;
    float r = rng.f();
    int k = imin(avail - 1, (int)(r * r * 3));
    int c = bi[k];
    nout = cn[c];
    memcpy(outv, cand[c], nout);
    memcpy(voice, outv, nout); nvoice = nout;
    topHist[topPos] = outv[nout - 1]; topPos = (uint8_t)((topPos + 1) % 24); if (nTop < 24) nTop++;
  }

  void planTops(float *dst, uint8_t n, int lo, int hi) {
    static const uint8_t SH[7] = { 0, 1, 2, 3, 4, 0, 1 };
    uint8_t sh = SH[rng.below(7)];
    float mid = rng.uni(lo + 3.0f, hi - 3.0f), span = 3.0f + z + rng.below(4);
    for (uint8_t i = 0; i < n; i++) {
      float x = n > 1 ? (float)i / (float)(n - 1) : 0;
      float y = sh == 0 ? sinf(3.1416f * x) : sh == 1 ? 1 - x : sh == 2 ? x : sh == 3 ? 1 - sinf(3.1416f * x) : 0.5f + 0.5f * sinf(6.2832f * x);
      dst[i] = mid - span / 2 + span * y;
    }
  }

  void lh(int step, float dur, int root, int q, int bass, float s, float pos, uint8_t kind) {
    int b = bass < 0 ? root : bass;
    int p = 36 + pcOf(b - 36);
    int8_t ns[3]; uint8_t n = 1; ns[0] = (int8_t)p;
    if (kind == LH_SHELL) {
      int r2 = p < 43 ? p + 12 : p;
      if (rng.p(0.6f)) { ns[0] = (int8_t)r2; ns[1] = (int8_t)(r2 + SEVENTH[q]); }
      else { ns[0] = (int8_t)r2; ns[1] = (int8_t)(r2 + THIRD[q] + 12); }
      n = 2;
      if (rng.p(0.3f)) { ns[0] = (int8_t)(r2 + THIRD[q]); ns[1] = (int8_t)(r2 + SEVENTH[q]); }
    } else if (kind == LH_FIFTH) { ns[1] = (int8_t)(p + FIFTH[q]); n = 2; }
    else if (kind == LH_TENTH) { ns[1] = (int8_t)(p + 12 + TENTH[q]); n = 2; }
    else if (kind == LH_OCTAVE) { ns[1] = (int8_t)(p + 12); n = 2; }
    if (style == FUNK) dur = fminf(dur, 2.5f);
    chordNotes(step, dur, ns, n, 'x', s, pos, L_L, 10 + 10 * (1 - s));
  }
  uint8_t pickLh(bool pad) {
    float w[NLH];
    for (int i = 0; i < NLH; i++) w[i] = S().lh[i];
    if (pad) { w[LH_SHELL] *= 0.5f; w[LH_FIFTH] += 1; w[LH_TENTH] += 0.5f; }
    return (uint8_t)wpick(w, NLH);
  }

  // ------------------------------------------------------------------ lines
  uint16_t pool(int root, int q, int zz, int homeRoot) {
    int wild = (zz >= 4 && (q == MAJ || q == MIN || q == DOM) && rng.p(0.5f)) ? 1 : 0;
    uint16_t m = rot(SCALES[q][wild], root);
    if ((style == SOUL || style == BLUES || style == GOSPEL) && (q == DOM || q == MAJ || q == MIN) && zz <= 3)
      m |= rot(BLUES_SC, homeRoot);
    if ((style == NEOSOUL || style == GOSPEL) && (q == MAJ || q == DOM)) m |= rot(MAJ_PENTA, root);
    if (style == FUNK && (q == MIN || q == DOM)) m = rot(MIN_PENTA, root) | rot(B(6) | B(9), root);
    return m;
  }
  uint8_t targets(int root, int q, int zz, int8_t *dst) {
    uint8_t n = imin(TARGET_N[q], 3 + imin(zz, 3));
    for (uint8_t i = 0; i < n; i++) dst[i] = (int8_t)pcOf(root + TARGETS[q][i]);
    return n;
  }
  int scaleStep(int p, int steps, uint16_t m) {
    if (!steps || !m) return p;
    int d = steps > 0 ? 1 : -1;
    for (int i = 0; i < abs(steps); i++) { p += d; int g = 0; while (!((m >> pcOf(p)) & 1) && g++ < 12) p += d; }
    return p;
  }
  int nearestPc(int p, const int8_t *pcs, uint8_t n, int pick) {
    int dist[24], val[24]; uint8_t c = 0;
    for (uint8_t i = 0; i < n && c < 22; i++) {
      int qq = p + pcOf(pcs[i] - p);
      val[c] = qq - 12; dist[c++] = abs(qq - 12 - p);
      val[c] = qq; dist[c++] = abs(qq - p);
    }
    for (uint8_t i = 1; i < c; i++) {
      int dv = dist[i], vv = val[i]; int j = i - 1;
      while (j >= 0 && dist[j] > dv) { dist[j + 1] = dist[j]; val[j + 1] = val[j]; j--; }
      dist[j + 1] = dv; val[j + 1] = vv;
    }
    if (!c) return p;
    int k = pick > 1 ? imin(c - 1, rng.below(pick)) : 0;
    return val[k];
  }
  void chordAt(int st, int &r, int &q, int &bass) const {
    for (uint8_t i = 0; i < nseg; i++)
      if (st >= segs[i].st && st < segs[i].st + segs[i].n) { r = segs[i].r; q = segs[i].q; bass = segs[i].bass; return; }
    const Seg &l = segs[nseg ? nseg - 1 : 0];
    r = l.r; q = l.q; bass = l.bass;
  }
  int segAt(int st) const {
    for (uint8_t i = 0; i < nseg; i++) if (st >= segs[i].st && st < segs[i].st + segs[i].n) return i;
    return nseg ? nseg - 1 : 0;
  }

  void movesFor(uint8_t contour, uint8_t n, int8_t *mv) {
    if (n < 2) return;
    uint8_t m = n - 1;
    for (uint8_t i = 0; i < m; i++) {
      int st = rng.p(0.75f) ? 1 : 2;
      switch (contour) {
        case C_ARCH: mv[i] = (int8_t)(i < imax(1, n / 2) ? st : -st); break;
        case C_FALL: mv[i] = (int8_t)-st; break;
        case C_RISE: mv[i] = (int8_t)st; break;
        case C_VALLEY: mv[i] = (int8_t)(i < imax(1, n / 2) ? -st : st); break;
        case C_WAVE: mv[i] = (int8_t)(i % 2 == 0 ? st : -st); break;
        case C_HOOK: mv[i] = (int8_t)(i < 3 ? 0 : -st); break;
        case C_LEAPFALL: mv[i] = (int8_t)(i == 0 ? (rng.p(0.5f) ? 3 : 4) : -st); break;
        default: mv[i] = (int8_t)(i % 2 == 0 ? 2 : -1); break;
      }
    }
  }

  void newMotif(Motif &m, float s, uint16_t bar) {
    float dens = 0.08f + 0.85f * s;
    float w[NRHY];
    for (int i = 0; i < NRHY; i++) {
      float d = LINE_RHY[i].dens / 100.0f - dens;
      w[i] = expf(-(d * d) / 0.05f) * fF(K_RHY, (uint16_t)i, bar, 24) * ((LINE_RHY[i].fav >> style) & 1 ? 2.0f : 1.0f);
    }
    int ri = wpick(w, NRHY);
    fUse(K_RHY, (uint16_t)ri, bar);
    float wc[NCONT];
    for (int i = 0; i < NCONT; i++) wc[i] = fF(K_CONT, (uint16_t)i, bar, 16);
    int ci = wpick(wc, NCONT);
    fUse(K_CONT, (uint16_t)ci, bar);
    const LineRhy &L = LINE_RHY[ri];
    m.n = L.n; m.rhy = (uint8_t)ri; m.cont = (uint8_t)ci;
    for (uint8_t i = 0; i < L.n; i++) m.r[i] = L.r[i];
    movesFor((uint8_t)ci, L.n, m.mv);
    m.role = (uint8_t)rng.below(3);
    m.lift = rng.uni(-4, 6);
  }

  enum { D_REPEAT, D_SEQ, D_VARYEND, D_ANSWER, D_INVERT, D_FRAG, D_DISPLACE };
  void develop(const Motif &src, Motif &m, uint8_t how) {
    m = src;
    uint8_t nm = m.n ? m.n - 1 : 0;
    if (how == D_SEQ) { static const int8_t SQ[5] = { -3, -2, 2, 3, 4 }; m.lift += SQ[rng.below(5)]; }
    else if (how == D_VARYEND) { static const int8_t VE[5] = { -2, -1, 1, 2, 3 }; for (int i = imax(0, nm - 2); i < nm; i++) m.mv[i] = VE[rng.below(5)]; }
    else if (how == D_ANSWER) { for (uint8_t i = nm / 2; i < nm; i++) m.mv[i] = (int8_t)-m.mv[i]; m.role = (uint8_t)((m.role + 1) % 3); m.lift -= 2; }
    else if (how == D_INVERT) { for (uint8_t i = 0; i < nm; i++) m.mv[i] = (int8_t)-m.mv[i]; }
    else if (how == D_FRAG) {
      uint8_t h = imax(2, m.n / 2);
      if (h <= m.n && m.r[h - 1].a + m.r[h - 1].d <= 8 && 2 * h <= 16) {
        for (uint8_t i = 0; i < h; i++) m.r[h + i] = { (uint8_t)(m.r[i].a + 8), m.r[i].d };
        int8_t mv0[16]; memcpy(mv0, src.mv, 16);
        uint8_t k = 0;
        for (uint8_t i = 0; i + 1 < h; i++) m.mv[k++] = mv0[i];
        m.mv[k++] = (int8_t)(rng.p(0.5f) ? -2 : 2);
        for (uint8_t i = 0; i + 1 < h; i++) m.mv[k++] = mv0[i];
        m.n = (uint8_t)(2 * h);
      }
    } else if (how == D_DISPLACE) {
      uint8_t k = 0;
      for (uint8_t i = 0; i < m.n; i++) if (m.r[i].a + 2 < 16 || m.n > 6) m.r[k++] = { (uint8_t)(m.r[i].a + 2), m.r[i].d };
      m.n = k;
    }
  }

  struct LNote { int16_t st; uint8_t d; int16_t p; };
  uint8_t realize(const Motif &m, int start, int lo, int hi, int centre, LNote *dst, int endStep) {
    uint8_t n = 0; int prev = -1;
    for (uint8_t i = 0; i < m.n && n < 20; i++) {
      int st = start + m.r[i].a; uint8_t d = m.r[i].d;
      if (st >= endStep) break;
      int r, q, bs; chordAt(st, r, q, bs);
      uint16_t pl = pool(r, q, z, hr);
      int8_t tg[6]; uint8_t nt = targets(r, q, z, tg);
      bool strong = (m.r[i].a % 8 == 0) || d >= 4 || i == m.n - 1;
      int p;
      if (prev < 0) { int8_t pc = tg[m.role % nt]; p = nearestPc((int)(centre + m.lift), &pc, 1, 1); }
      else {
        int mv = (i >= 1 && i - 1 < 15) ? m.mv[i - 1] : 0;
        p = scaleStep(prev, mv, pl);
        if (strong) p = nearestPc(p, tg, nt, 2);
      }
      int g = 0;
      while (p > hi && g++ < 40) p -= (p - 12 >= lo) ? 12 : 1;
      while (p < lo && g++ < 80) p += (p + 12 <= hi) ? 12 : 1;
      if (prev >= 0 && p == prev && i >= 1 && m.mv[i - 1] != 0) p = scaleStep(p, rng.p(0.5f) ? 1 : -1, pl);
      dst[n++] = { (int16_t)st, d, (int16_t)p };
      prev = p;
    }
    // chromatic approach notes and (jazz) enclosures into strong notes
    float encl = style == JAZZ ? 0.15f : 0.05f;
    for (int i = 0; i + 1 < n; i++) {
      LNote &a = dst[i]; const LNote &b = dst[i + 1];
      if (a.d <= 2 && (b.d >= 4 || (b.st - start) % 8 == 0)) {
        if (rng.p(0.12f * z)) a.p = (int16_t)(rng.p(0.6f) ? b.p - 1 : b.p + (rng.p(0.5f) ? 2 : 1));
        else if (i >= 1 && dst[i - 1].d <= 2 && rng.p(encl * z)) { dst[i - 1].p = (int16_t)(b.p + (rng.p(0.5f) ? 1 : 2)); a.p = (int16_t)(b.p - 1); }
      }
    }
    if (z >= 4 && rng.p(0.3f) && n >= 4) for (int i = 0; i < n / 2; i++) dst[i].p++;   // outside, then back in
    return n;
  }

  void playLine(const LNote *line, uint8_t n, uint8_t layer, bool octave, bool block) {
    for (uint8_t i = 0; i < n; i++) {
      int st = line[i].st, p = line[i].p; uint8_t d = line[i].d;
      float fr = frac(st), ss = seff(fr);
      char kind = (d >= 4 && rng.p(0.5f)) ? 'X' : 'x';
      if (d <= 1 && rng.p(0.3f * ss)) kind = 'g';
      float length = d * (0.95f - 0.35f * ss * (d <= 2 ? 1.0f : 0.4f));
      if (style == FUNK) length *= 0.6f;
      int v = vel(kind, ss, fr, layer);
      if (d >= 4 && rng.p((0.12f + 0.3f * ss) * S().blue)) add(st, 0.4f, p - 1, imax(20, v - 18), layer, ss, -35);
      if (block) {
        int r, q, bs; chordAt(st, r, q, bs);
        int8_t ps[5]; uint8_t k = 0;
        ps[k++] = (int8_t)(p - 12);
        bool inChord = false;
        for (int t = 0; t < 4 && t < TARGET_N[q]; t++) if (pcOf(p) == pcOf(r + TARGETS[q][t])) inChord = true;
        if (!inChord && z >= 2) { ps[k++] = (int8_t)(p - 3); ps[k++] = (int8_t)(p - 6); }
        else {
          for (int c = p - 1; c > p - 12 && k < 3; c--) {
            for (int t = 0; t < 4 && t < TARGET_N[q]; t++) if (pcOf(c) == pcOf(r + TARGETS[q][t])) { ps[k++] = (int8_t)c; break; }
          }
        }
        ps[k++] = (int8_t)p;
        chordNotes(st, length, ps, k, kind, ss, fr, L_R, 3);
      } else {
        add(st, length, p, v, layer, ss);
        if (octave) add(st, length, p - 12, imax(20, v - 8), layer, ss, 4);
      }
    }
  }

  bool lick(int start, int lo, int hi, float fr, int endStep) {
    const LickSet &LS = LICKS[style];
    int r, q, bs; chordAt(start, r, q, bs);
    float w[16]; int nl = imin(LS.n, 16);
    bool any = false;
    for (int i = 0; i < nl; i++) {
      w[i] = ((LS.l[i].qm >> q) & 1) ? fF(K_LICK, (uint16_t)(style * 32 + i), gbar(start), 48) : 0;
      if (w[i] > 0) any = true;
    }
    if (!any) return false;
    int li = wpick(w, nl);
    const Lick &L = LS.l[li];
    fUse(K_LICK, (uint16_t)(style * 32 + li), gbar(start));
    int mx = -99, mn = 99;
    for (uint8_t i = 0; i < L.n; i++) { mx = imax(mx, L.x[i].off); mn = imin(mn, L.x[i].off); }
    int base = r + 12 * ((lo + hi) / 24);
    int g = 0;
    while (base + mx > hi && g++ < 8) base -= 12;
    while (base + mn < lo - 3 && g++ < 16) base += 12;
    uint8_t cut = (rng.p(0.25f) && L.n > 4 && !L.x[1].g) ? 1 : 0;
    for (uint8_t i = cut; i < L.n; i++) {
      int st = start + L.x[i].a;
      if (st >= endStep) break;
      int p = base + L.x[i].off;
      float ss = seff(fr);
      if (L.x[i].g) add(st, 0.4f, p, imax(20, vel('x', ss, fr, L_M) - 18), L_M, ss, -30);
      else {
        int v = vel(L.x[i].d >= 4 ? 'X' : 'x', ss, fr, L_M);
        float len = L.x[i].d * 0.92f * (style == FUNK ? 0.6f : 1.0f);
        add(st, len, p, v, L_M, ss);
        if (L.oct) add(st, len, p - 12, imax(20, v - 8), L_M, ss, 3);
      }
    }
    say("      lick %s", L.name);
    return true;
  }

  void runInto(int endStep, int target, int n, int zz, float s, float fr, int up = -1) {
    int r, q, bs; chordAt(imax(0, endStep - 1), r, q, bs);
    uint16_t pl = pool(r, q, zz, hr);
    bool u = up < 0 ? rng.p(0.5f) : up == 1;
    int ps[12]; n = imin(n, 12);
    int p = target;
    for (int i = 0; i < n; i++) { p = scaleStep(p, u ? -1 : 1, pl); ps[n - 1 - i] = p; }
    if (zz >= 2 && rng.p(0.5f)) ps[n - 1] = u ? target - 1 : target + 1;
    for (int i = 0; i < n; i++) add(endStep - n + i, 0.9f, ps[i], vel('x', s, fr, L_M), L_M, s);
  }

  // ------------------------------------------------------------------ chord paths
  const PathDef *pickPath(int q, uint16_t bar) {
    int fam = (q == MAJ || q == MIN || q == DOM || q == HDIM) ? q : MAJ;
    float w[NPATHS];
    for (int i = 0; i < NPATHS; i++) {
      const PathDef &p = PATHS[i];
      w[i] = 0;
      if (p.fam != fam || p.lvl > z) continue;
      float x = p.w[style] * (p.lvl == z ? 2.5f : (p.lvl + 1 == z ? 1.3f : 0.6f));
      if (p.n == 1) x *= z == 0 ? 2.0f : 0.3f;
      w[i] = x * fF(K_PATH, (uint16_t)i, bar, 40);
    }
    int pi = wpick(w, NPATHS);
    if (PATHS[pi].fam != fam || PATHS[pi].lvl > z) for (pi = 0; pi < NPATHS; pi++) if (PATHS[pi].fam == fam) break;
    fUse(K_PATH, (uint16_t)pi, bar);
    return &PATHS[pi];
  }
  static float pathBars(const PathDef *p) { int b = 0; for (uint8_t i = 0; i < p->n; i++) b += p->c[i].beats; return b / 4.0f; }

  void putSeg(int &st, int end, int r, int q, float beats, int bass) {
    int n = (int)(beats * 4);
    if (st >= end || n <= 0 || nseg >= SMAX) return;
    n = imin(n, end - st);
    segs[nseg++] = { (uint16_t)st, (uint8_t)n, (int8_t)pcOf(r), (uint8_t)q, (int8_t)(bass < 0 ? -1 : pcOf(bass)) };
    st += n;
  }

  // ------------------------------------------------------------------ a new section
  void newSection(uint32_t absStart, uint8_t mv) {
    secStart = absStart;
    nev = 0; blockNext = 0; curSeg = 255;
    setSwing();
    float k = keff();
    z = zoneOf(k); zUser = zoneOf(knob);
    dk = clampf(dk + rng.uni(-0.07f, 0.07f), -0.12f, 0.12f);
    ds = clampf(ds + rng.uni(-0.08f, 0.08f), -0.14f, 0.14f);
    hands = slider;
    uint16_t bar = gbar(0);
    // texture
    float w[NTEX];
    for (int t = 0; t < NTEX; t++) {
      w[t] = 0;
      if (TEX_ZONE[t] > z) continue;
      float x = S().tex[t] * fF(K_TEX, (uint16_t)t, bar, 28);
      if (t == lastTex) x *= 0.1f;
      if ((t == T_LINE || t == T_OCT || t == T_BLOCK) && z >= 3) x *= 1.8f;
      if (t == T_PAD || t == T_SPARSE) x *= 1.6f - 1.0f * slider;
      if (t == T_COMP || t == T_RIFF || t == T_BROKEN) x *= 0.6f + 0.9f * slider;
      w[t] = x;
    }
    tex = (uint8_t)wpick(w, NTEX);
    fUse(K_TEX, tex, bar); lastTex = tex;
    static const int8_t REG[5] = { -5, -2, 0, 3, 5 };
    float wr[5];
    for (int i = 0; i < 5; i++) wr[i] = REG[i] == lastReg ? 0.3f : 1.0f;
    reg = REG[wpick(wr, 5)]; lastReg = reg;
    float wp[3] = { S().pace[0] * (z == 0 ? 1.6f : 1.0f), (float)S().pace[1], S().pace[2] * (1 + 0.5f * z) };
    pace = (uint8_t)wpick(wp, 3);
    float ws[5] = { 3, 2, 2, 2, 1 + z * 0.4f };
    shape = (uint8_t)wpick(ws, 5);
    swell = rng.uni(0.6f, 1.2f);
    push = rng.uni(-6, 10) * slider;
    if (shift && rng.p(0.6f)) shift = 0;
    else if (z >= 4 && !shift && rng.p(0.25f)) { static const int8_t SH[6] = { 1, 2, -2, 3, 5, -3 }; shift = SH[rng.below(6)]; }
    else if (z < 4) shift = 0;
    // the home chord and the chord paths
    int hp = home < 0 ? 0 : home;
    int r0 = key + MAJOR[hp];
    hq = homeQ(DIA_QUAL[hp]);
    hr = pcOf(r0 + shift);
    const PathDef *A = pickPath(hq, bar), *Bp = 0;
    float aBars = pathBars(A);
    if (z >= 1 && A->n > 1 && aBars < 12 && rng.p(0.15f + 0.17f * z)) Bp = pickPath(hq, bar);
    if (aBars >= 12) secBars = (uint8_t)aBars;
    else { static const uint8_t LEN[4] = { 4, 8, 12, 16 }; float wl[4] = { 1, 5, 1, 2 }; secBars = LEN[wpick(wl, 4)]; }
    if (secBars < 8) Bp = 0;
    const PathDef *form[4] = { A, A, A, A }; uint8_t nform = 1;
    if (Bp) {
      static const uint8_t F[4][4] = { { 0, 0, 1, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 1 }, { 0, 1, 0, 1 } };
      static const uint8_t FN[4] = { 4, 2, 4, 4 };
      int f = rng.below(4); nform = FN[f];
      for (int i = 0; i < nform; i++) form[i] = F[f][i] ? Bp : A;
    }
    nseg = 0;
    int st = 0, end = secBars * 16;
    float mult = pace == 0 ? 2.0f : (pace == 2 ? 0.5f : 1.0f);
    if (mv == 1) {
      static const int8_t SR[7] = { 8, 3, 5, 10, 1, 9, 4 }; static const uint8_t SQ[7] = { MAJ, MAJ, MIN, DOM, MAJ, DOM, MAJ };
      int i = rng.below(z >= 2 ? 7 : 4);
      putSeg(st, end, hr + SR[i], SQ[i], 4, -1);
    } else if (mv == 2) {
      putSeg(st, end, hr, hq, 2, -1); putSeg(st, end, hr + 9, DOM, 2, -1); putSeg(st, end, hr + 2, MIN, 2, -1);
      putSeg(st, end, hr + 7, z < 3 ? DOM : ALT, 2, -1);
    } else if (mv == 3) {
      putSeg(st, end, hr + 9, DOM, 1, -1); putSeg(st, end, hr + 10, DOM, 1, -1); putSeg(st, end, hr + 11, DOM, 2, -1);
    }
    for (int k2 = 0; st < end && k2 < 40; k2++) {
      const PathDef *p = form[k2 % nform];
      float pb = pathBars(p);
      for (uint8_t i = 0; i < p->n; i++) {
        const PC &c = p->c[i];
        float beats = c.beats;
        if (pb < 12) {
          beats *= mult;
          if (pace == 2) beats = pb <= 4 ? fmaxf(2, beats) : c.beats;
        }
        int qq = c.q == H ? hq : c.q;
        putSeg(st, end, hr + c.r, qq, beats, c.bass < 0 ? -1 : hr + c.bass);
      }
    }
    if (z >= 1 && nseg && nseg < SMAX && rng.p(0.6f)) {           // lead back home at the end
      Seg &l = segs[nseg - 1];
      if (l.n >= 8 && !(l.r == hr && l.q == hq) && l.r != pcOf(hr + 7)) {
        l.n -= 4;
        segs[nseg++] = { (uint16_t)(l.st + l.n), 4, (int8_t)pcOf(hr + 7), (uint8_t)(z < 3 ? DOM : (rng.p(0.5f) ? ALT : SUS)), -1 };
      }
    }
    loT = S().topLo + reg; hiT = S().topHi + reg;
    loL = S().lineLo + reg; hiL = S().lineHi + reg + (z >= 3 ? 3 : 0);
#ifdef JAM_LAB
    static const char *const PACE[3] = { "slow", "normal", "fast" };
    static const char *const SHAPE[5] = { "build", "calm", "wave", "steady", "break" };
    say("bar %4u  %2d bars  %-10s reg %+d  %-6s %-6s knob %.2f z%d slider %.2f  %s%s%s", (unsigned)(secStart >> 4), secBars,
        TEX_NAME[tex], reg, PACE[pace], SHAPE[shape], k, z, slider + ds, STYLE_NAME[style], shift ? "  key shift" : "",
        mv ? "  [move]" : "");
    say("    paths %s%s%s", A->name, Bp ? " / " : "", Bp ? Bp->name : "");
    if (chordFn) for (uint8_t i = 0; i < nseg; i++) chordFn(secStart + segs[i].st, segs[i].n, (uint8_t)segs[i].r, segs[i].q);
#endif
    texInit();
    fillMove = mv == 4;
  }
  bool fillMove = false;

  void texInit() {
    float sm = seff(0.5f);
    if (tex == T_COMP) {
      const CellSet &CS = CELLS[style];
      float w[16]; float dens = 0.05f + 0.9f * sm;
      for (int i = 0; i < CS.n && i < 16; i++) {
        float d = CS.c[i].dens / 100.0f - dens;
        w[i] = expf(-(d * d) / 0.04f) * fF(K_CELL, (uint16_t)(style * 32 + i), gbar(0), 16);
      }
      cellIdx = (uint8_t)wpick(w, imin(CS.n, 16));
      fUse(K_CELL, (uint16_t)(style * 32 + cellIdx), gbar(0));
      say("    cell %s", CS.c[cellIdx].name);
      lhKind = pickLh(false);
      if (z >= 3 && rng.p(0.25f)) lhKind = 255;
    } else if (tex == T_PAD) {
      lhKind = pickLh(true);
      counterOn = z >= 1 && rng.p(0.5f);
    } else if (tex == T_RIFF) {
      static const uint8_t G[4] = { 8, 9, 3, 4 };
      riffGap = style == FUNK ? 12 : G[rng.below(4)];
      riffUnit = (uint8_t)(rng.p(0.5f) ? 1 : 2);
      newMotif(riff, clampf(sm * (style == FUNK ? 0.9f : 0.6f), 0, style == FUNK ? 0.9f : 0.5f), gbar(0));
    } else if (tex == T_LINE) {
      static const char *const NS[3] = { "X---------------", "X-----------..x-", "X-------x-------" };
      static const char *const SJ[4] = { "X.....x.........", "..x.....x.......", "....X.......X...", "X...x.......x..." };
      static const char *const FK[3] = { "X.....x...x.....", "X..x......x.....", "x.....x.x......." };
      lhCell = style == NEOSOUL ? NS[rng.below(3)] : (style == FUNK ? FK[rng.below(3)] : SJ[rng.below(4)]);
    }
    float lo = loT, hi = hiT;
    if (tex == T_OCT) { lo -= 6; hi -= 6; }
    planTops(tops, nseg, (int)lo, (int)hi);
  }

  // ------------------------------------------------------------------ one block (up to 4 bars)
  void genBlock(uint8_t blk) {
    uint8_t b0 = (uint8_t)(blk * 4), b1 = (uint8_t)imin(secBars, b0 + 4);
    blockNext = (uint8_t)(blk + 1);
    if (b0 >= secBars) return;
    // forget what has been played already
    uint16_t keepFrom = (uint16_t)(b0 * 16 * 16 - 32);
    uint16_t k = 0;
    for (uint16_t i = 0; i < nev; i++) if (ev[i].pos >= keepFrom || b0 == 0) ev[k++] = ev[i];
    nev = k; blockFrom = nev;
    hands = slider;
    blockHands[blk & 7] = slider;
    switch (tex) {
      case T_PAD: texPad(b0, b1); break;
      case T_SPARSE: texSparse(b0, b1); break;
      case T_BROKEN: texBroken(b0, b1); break;
      case T_RIFF: texRiff(b0, b1); break;
      case T_LINE: texLineChords(b0, b1); break;
      case T_BLOCK: texBlock(b0, b1); break;
      case T_OCT: texOctaves(b0, b1); break;
      default: texComp(b0, b1); break;
    }
    if (blk == 0 && fillMove) {
      int r, q, bs; chordAt(8, r, q, bs);
      int8_t tg[6]; uint8_t nt = targets(r, q, imax(z, 2), tg);
      int tp = nearestPc((loL + hiL) / 2 + 4, tg, nt, 1);
      runInto(8, tp, 6, imax(z, 2), seff(0.1f), 0.1f, 1);
    }
    // stop-time break: one hit, then space, in the bar before the last
    if (shape == 4 && secBars >= 8) {
      int bb = secBars - 2;
      if (bb >= b0 && bb < b1) cut((uint16_t)((bb * 16 + 1) * 16), (uint16_t)((bb * 16 + 15) * 16), true);
    }
  }
  // remove planned notes between two positions (all layers, or right hand and melody only)
  void cut(uint16_t from, uint16_t to, bool all) {
    uint16_t k = blockFrom;
    for (uint16_t i = blockFrom; i < nev; i++) {
      bool in = ev[i].pos >= from && ev[i].pos < to;
      if (in && (all || ev[i].note >= 55)) continue;
      ev[k++] = ev[i];
    }
    nev = k;
  }

  // ------------------------------------------------------------------ textures
  void texComp(int b0, int b1) {
    const Cell &C = CELLS[style].c[cellIdx];
    for (int b = b0; b < b1; b++) {
      char bc[17];
      const char *pat = (C.p2 && (b % 2)) ? C.p2 : C.p1;
      memcpy(bc, pat, 16); bc[16] = 0;
      auto isHit = [](char c) { return c == 'X' || c == 'x' || c == 'g' || c == 'U' || c == 'u' || c == 'b'; };
      if (b % 4 && rng.p(0.45f)) {                                    // keep the cell, vary it a little
        int hits[16], nh = 0;
        for (int i = 0; i < 16; i++) if (isHit(bc[i])) hits[nh++] = i;
        if (nh) {
          int i = hits[rng.below(nh)];
          if (rng.p(0.5f) && nh > 1) bc[i] = '.';
          else if (i + 2 < 16 && (bc[i + 2] == '.' || bc[i + 2] == '-')) { bc[i + 2] = bc[i]; if (rng.p(0.5f)) bc[i] = '.'; }
        }
      }
      if (rng.p(0.25f * seff((float)b / secBars))) { static const int G[3] = { 6, 10, 14 }; bc[G[rng.below(3)]] = 'g'; }
      int st0 = b * 16, nxt = st0 + 16;
      bool antic = false;
      if (nxt < secBars * 16) for (uint8_t i = 0; i < nseg; i++) if (segs[i].st == nxt) antic = true;
      antic = antic && rng.p(S().antic + 0.2f * seff((float)b / secBars));
      if (antic) { bc[14] = 'X'; bc[15] = '.'; }
      for (int i = 0; i < 16; i++) {
        char c = bc[i];
        if (!isHit(c)) continue;
        int st = st0 + i;
        int look = (antic && i == 14) ? st + 2 : st;
        int si = segAt(look);
        float d = 1;
        while (i + (int)d < 16 && bc[i + (int)d] == '-') d += 1;
        float ss = seff(frac(st));
        if (ss < 0.45f) { int j = i + 1; while (j < 16 && !isHit(bc[j])) j++; d = fmaxf(d, (j - i) * 0.95f); }
        if (antic && i == 14) d = fmaxf(d, 3);
        d = style == FUNK ? (c == 'g' ? 0.4f : fminf(d, 0.5f + 1.5f * (1 - ss))) : d * S().stacc;
        const Seg &sg = segs[si];
        if (si != curSeg) {
          curSeg = (uint8_t)si;
          nCur = colour(sg.q, z, curCols);
          voiceChord(sg.r, curCols, nCur, (int)lroundf(tops[si]), loT, hiT, z, cur, nCurV);
          // approach chord: the same shape a half step above, just before the change
          if (nCurV && z >= 1 && st - 1 >= b0 * 16 && i > 0 && !isHit(bc[i - 1]) && rng.p(S().approach)) {
            int8_t ap[6]; for (uint8_t t = 0; t < nCurV; t++) ap[t] = (int8_t)(cur[t] + 1);
            chordNotes(st - 1, 0.8f, ap, nCurV, 'x', ss * 0.8f, frac(st), L_R, 2);
          }
          if (lhKind != 255) {
            int lst = (antic && i == 14) ? st : imax((int)sg.st, b0 * 16);
            lh(lst, fmaxf(4, ss < 0.5f ? sg.n * 0.9f : 4), sg.r, sg.q, sg.bass, ss, frac(lst), lhKind);
          }
        } else if (rng.p(sg.n <= 16 ? 0.3f : 0.5f) && nCurV) {
          static const int8_t MV[4] = { -2, 2, 3, -3 };
          voiceChord(sg.r, curCols, nCur, cur[nCurV - 1] + MV[rng.below(4)], loT, hiT, z, cur, nCurV);
        }
        if (!nCurV) continue;
        char kind = c;
        if (c == 'g' && ss < 0.3f) kind = 'x';
        if (c == 'U' || c == 'u' || c == 'b') kind = c == 'U' ? 'X' : 'x';
        const int8_t *ns = cur; uint8_t nn = nCurV;
        if (c == 'g') { ns = cur + (nCurV > 2 ? nCurV - 2 : 0); nn = (uint8_t)imin(2, nCurV); }
        else if (c == 'U' || c == 'u') { ns = cur + 1; nn = (uint8_t)(nCurV - 1); }
        else if (c == 'b') { nn = 1; }
        // blues and soul: the crushed third under the top note
        if ((style == BLUES || style == SOUL) && kind == 'X' && (sg.q == DOM || sg.q == MAJ) && rng.p(0.15f + 0.3f * ss)) {
          for (uint8_t t = 0; t < nCurV; t++) if (pcOf(cur[t] - sg.r) == 4) {
            add(st, 0.4f, cur[t] - 1, vel('x', ss, frac(st), L_R) - 15, L_R, ss, -30);
            break;
          }
        }
        chordNotes(st, d, ns, nn, kind, ss, frac(st));
      }
    }
    phraseEnd(b1);
  }

  void texPad(int b0, int b1) {
    for (uint8_t i = 0; i < nseg; i++) {
      const Seg &sg = segs[i];
      if (sg.st < b0 * 16 || sg.st >= b1 * 16) continue;
      int st = sg.st, n = sg.n;
      float ss = seff(frac(st));
      int8_t cols[5]; uint8_t nc = colour(sg.q, z, cols);
      int8_t v[6]; uint8_t nv;
      voiceChord(sg.r, cols, nc, (int)lroundf(tops[i]), loT, hiT, z, v, nv);
      float roll = -1;
      if (ss > 0.6f && rng.p(0.35f)) roll = 45 + 40 * rng.f();                 // a splash
      if (nv && n >= 8 && rng.p(0.55f) && (sg.q == MAJ || sg.q == MIN || sg.q == DOM)) {
        int third = THIRD[sg.q], j = -1;
        for (int t = 0; t + 1 < nv; t++) if (pcOf(v[t] - sg.r) == third) { j = t; break; }
        if (j >= 0) {                                                          // a sus that resolves
          int8_t others[6]; uint8_t no = 0;
          for (int t = 0; t < nv; t++) if (t != j) others[no++] = v[t];
          chordNotes(st, n, others, no, 'X', ss, frac(st), L_R, roll);
          add(st, n * 0.45f, v[j] + (5 - third), vel('X', ss, frac(st), L_R) - 3, L_R, ss);
          add(st + n / 2 + rng.below(3), n * 0.5f, v[j], vel('x', ss, frac(st), L_R) - 6, L_R, ss);
        } else chordNotes(st, n, v, nv, 'X', ss, frac(st), L_R, roll);
      } else if (nv) {
        chordNotes(st, n, v, nv, 'X', ss, frac(st), L_R, roll);
        if (n >= 8 && rng.p(0.4f)) {                                           // re-strike with a new top note
          static const int8_t MV[5] = { -3, -2, 2, 3, 4 };
          int8_t v2[6]; uint8_t nv2;
          voiceChord(sg.r, cols, nc, v[nv - 1] + MV[rng.below(5)], loT, hiT, z, v2, nv2);
          static const int8_t DS[3] = { 0, 2, -2 };
          chordNotes(st + n / 2 + DS[rng.below(3)], n / 2.0f, v2, nv2, 'x', ss, frac(st));
        }
      }
      lh(st, n * 0.98f, sg.r, sg.q, sg.bass, ss, frac(st), lhKind);
      if (counterOn) {                                                        // a slow counter line on top
        int8_t tg[6]; uint8_t nt = imin(2, targets(sg.r, sg.q, 1, tg));
        LNote ln = { (int16_t)(st + (n >= 12 ? 8 : 4)), (uint8_t)(n > 6 ? imin(8, n - 4) : 3), (int16_t)nearestPc(hiT + 4, tg, nt, 2) };
        playLine(&ln, 1, L_C, false, false);
      }
    }
    phraseEnd(b1);
  }

  void texSparse(int b0, int b1) {
    for (int b = b0; b < b1; b += 2) {
      static const int8_t D0[4] = { 0, 0, 2, -2 };
      int st = imax(b0 * 16, b * 16 + D0[rng.below(b ? 4 : 3)]);
      int r, q, bs; chordAt(st + 2, r, q, bs);
      float ss = seff(frac(st));
      int8_t cols[5]; uint8_t nc = colour(q, z, cols);
      int8_t v[6]; uint8_t nv;
      voiceChord(r, cols, nc, loT + 2 + rng.below(imax(1, hiT - loT - 2)), loT, hiT, z, v, nv);
      static const uint8_t L3[3] = { 3, 6, 10 };
      chordNotes(st, L3[rng.below(3)] * S().stacc, v, nv, 'X', ss, frac(st));
      lh(st, 12, r, q, bs, ss, frac(st), LH_ROOT);
      float wa[3] = { 2.0f + z, 2, 2 };
      int ans = wpick(wa, 3);
      if (ans == 0) {
        Motif m; newMotif(m, clampf(ss * 0.6f, 0, 0.5f), gbar(st));
        uint8_t k = 0;
        for (uint8_t i = 0; i < m.n && k < 4; i++) if (m.r[i].a < 16) m.r[k++] = m.r[i];
        m.n = k;
        if (m.n >= 2) {
          LNote ln[20];
          uint8_t n = realize(m, b * 16 + 8, loL, hiL - 4, (loL + hiL) / 2, ln, b1 * 16);
          playLine(ln, n, L_M, false, false);
        }
      } else if (ans == 1) {
        static const int8_t D2[4] = { 2, 4, 6, 10 };
        int st2 = (b + 1) * 16 + D2[rng.below(4)];
        if (st2 < b1 * 16 && nvoice) {
          chordAt(st2, r, q, bs);
          nc = colour(q, z, cols);
          static const int8_t MV[3] = { -3, 2, 4 };
          voiceChord(r, cols, nc, voice[nvoice - 1] + MV[rng.below(3)], loT, hiT, z, v, nv);
          chordNotes(st2, 2 * S().stacc, v, nv, 'x', ss, frac(st2));
        }
      }
    }
  }

  void texBroken(int b0, int b1) {
    for (uint8_t i = 0; i < nseg; i++) {
      const Seg &sg = segs[i];
      if (sg.st < b0 * 16 || sg.st >= b1 * 16) continue;
      int st = sg.st, n = sg.n;
      float ss = seff(frac(st));
      int8_t cols[5]; uint8_t nc = colour(sg.q, z, cols);
      int8_t v[6]; uint8_t nv;
      voiceChord(sg.r, cols, nc, (int)lroundf(tops[i]), loT, hiT, z, v, nv);
      if (!nv) continue;
      int b = sg.bass < 0 ? sg.r : sg.bass;
      int low = 36 + pcOf(b - 36);
      int8_t ps[8]; uint8_t np = 0;
      ps[np++] = (int8_t)low; ps[np++] = (int8_t)(low + (sg.bass < 0 ? FIFTH[sg.q] : 7));
      for (uint8_t t = 0; t < nv; t++) ps[np++] = v[t];
      int stp = ss < 0.6f ? 2 : 1;
      int pat = rng.below(3);
      int8_t seq[16]; uint8_t ns = 0;
      for (uint8_t t = 0; t < np; t++) seq[ns++] = ps[t];
      if (pat == 1) for (int t = np - 2; t > 0 && ns < 16; t--) seq[ns++] = ps[t];
      int kk = 0;
      for (int t = 0; t < n; t += stp) {
        int p;
        if (pat == 2) { if (kk >= ns) break; p = seq[kk]; }
        else p = seq[kk % ns];
        kk++;
        uint8_t lay = p < 55 ? L_L : L_R;
        float ring = pat == 2 ? (float)(n - t) : stp * (ss < 0.5f ? 2.5f : 1.5f);
        bool top = p == v[nv - 1];
        add(st + t, ring, p, vel(top ? 'X' : 'x', ss, frac(st), lay, top), lay, ss);
      }
    }
  }

  void texRiff(int b0, int b1) {
    for (int b = b0; b < b1; b += riffUnit) {
      int st = b * 16;
      Motif mm;
      if ((b / riffUnit) % 2 == 0) mm = riff;
      else { static const uint8_t H3[3] = { D_ANSWER, D_SEQ, D_VARYEND }; develop(riff, mm, H3[rng.below(3)]); }
      LNote ln[20];
      int zz = z; z = (uint8_t)imax(1, imin(z, 2));
      uint8_t n = realize(mm, st, loT + 2, hiT + 3, (loT + hiT) / 2 + 3, ln, b1 * 16);
      z = (uint8_t)zz;
      for (uint8_t i = 0; i < n; i++) {
        int r, q, bs; chordAt(ln[i].st, r, q, bs);
        uint16_t pl = pool(r, q, 1, hr);
        float ss = seff(frac(ln[i].st));
        char kind = ln[i].d >= 4 ? 'X' : 'x';
        float len = ln[i].d * (0.9f - 0.3f * ss) * (style == FUNK ? 0.5f : 1.0f);
        int lowp = ln[i].p - riffGap, g = 0;
        while (!((pl >> pcOf(lowp)) & 1) && g++ < 12) lowp--;
        int8_t two[2] = { (int8_t)lowp, (int8_t)ln[i].p };
        chordNotes(ln[i].st, len, two, 2, kind, ss, frac(ln[i].st), L_R, 4);
      }
      // funk: chord stabs answer the riff on every other bar
      if (style == FUNK && (b / riffUnit) % 2 == 1) {
        static const uint8_t STB[3] = { 10, 12, 14 };
        int sst = st + STB[rng.below(3)];
        int r, q, bs; chordAt(sst, r, q, bs);
        int8_t cols[5]; uint8_t nc = colour(q, z, cols);
        int8_t v[6]; uint8_t nv;
        voiceChord(r, cols, nc, (loT + hiT) / 2, loT, hiT, z, v, nv);
        chordNotes(sst, 0.6f, v, nv, 'X', seff(frac(sst)), frac(sst));
      }
    }
    for (uint8_t i = 0; i < nseg; i++) {
      const Seg &sg = segs[i];
      if (sg.st < b0 * 16 || sg.st >= b1 * 16) continue;
      lh(sg.st, sg.n * 0.95f, sg.r, sg.q, sg.bass, seff(frac(sg.st)), frac(sg.st),
         style == FUNK ? LH_OCTAVE : (style == NEOSOUL ? LH_ROOT : LH_SHELL));
    }
  }

  // A melody over the block: a motif, then developed (repeated, moved, answered...), with memory
  void linePhrase(int b0, int bars, uint8_t mode) {
    uint8_t unit = rng.p(0.65f) ? 1 : 2;
    Motif m;
    if (nMot && rng.p(0.25f)) {
      static const uint8_t H3[3] = { D_SEQ, D_VARYEND, D_DISPLACE };
      develop(motifs[rng.below(nMot)], m, H3[rng.below(3)]);
      say("      recall %s", LINE_RHY[m.rhy].name);
    } else {
      newMotif(m, seff(frac(b0 * 16 + 32)), gbar(b0 * 16));
      say("      motif %s", LINE_RHY[m.rhy].name);
    }
    if (m.n && m.r[m.n - 1].a >= 16) unit = 2;
    int centre = (loL + hiL) / 2;
    enum { F_A, F_DEV, F_B, F_END, F_REST, F_LICK };
    static const uint8_t FORMS[5][4] = { { F_A, F_DEV, F_DEV, F_END }, { F_A, F_DEV, F_B, F_END }, { F_A, F_REST, F_DEV, F_END },
                                         { F_A, F_DEV, F_REST, F_LICK }, { F_A, F_B, F_DEV, F_END } };
    const uint8_t *form = FORMS[rng.below(5)];
    int endStep = (b0 + bars) * 16;
    int b = 0, idx = 0;
    while (b < bars) {
      uint8_t what = form[imin(idx, 3)]; idx++;
      int st = (b0 + b) * 16;
      float ss = seff(frac(st));
      if (what == F_REST) { b += 1; continue; }
      if (what == F_LICK && z >= 2) {
        static const int8_t LO[3] = { 0, 2, 4 };
        if (lick(st + LO[rng.below(3)], loL, hiL, frac(st), endStep)) { b += 1; continue; }
      }
      if ((what == F_END || what == F_LICK) && b == bars - 1 && z >= 2 && rng.p(0.5f)) {
        int r, q, bs; chordAt(imin(st + 16, endStep - 1), r, q, bs);
        int8_t tg[6]; uint8_t nt = targets(r, q, z, tg);
        int tp = nearestPc(centre + (int)rng.uni(-2, 6), tg, nt, 1);
        Motif mm; develop(m, mm, D_FRAG);
        uint8_t k = 0;
        for (uint8_t i = 0; i < mm.n; i++) if (mm.r[i].a < 8) mm.r[k++] = mm.r[i];
        mm.n = k;
        if (mm.n) { LNote ln[20]; uint8_t n = realize(mm, st, loL, hiL, centre, ln, endStep); playLine(ln, n, L_M, mode == 1, false); }
        static const uint8_t RN[3] = { 4, 6, 8 };
        runInto(st + 16, tp, RN[rng.below(3)], z, ss, frac(st));
        b += 1; continue;
      }
      Motif mm;
      if (what == F_A) mm = m;
      else if (what == F_B) develop(m, mm, rng.p(0.5f) ? D_ANSWER : D_INVERT);
      else { float w[7] = { 2, 3, 3, 2, 0, 1, 1 }; develop(m, mm, (uint8_t)wpick(w, 7)); }
      LNote ln[20];
      uint8_t n = realize(mm, st, loL, hiL, centre, ln, endStep);
      playLine(ln, n, L_M, mode == 1, mode == 2);
      b += unit;
    }
    motifs[motPos] = m; motPos = (uint8_t)((motPos + 1) % 10); if (nMot < 10) nMot++;
  }

  void texLineChords(int b0, int b1) {
    uint8_t kind = style == SOUL || style == JAZZ || style == BLUES ? LH_SHELL : (style == FUNK ? LH_OCTAVE : (style == GOSPEL ? LH_TENTH : LH_FIFTH));
    for (uint8_t i = 0; i < nseg; i++) {
      const Seg &sg = segs[i];
      if (sg.st < b0 * 16 || sg.st >= b1 * 16) continue;
      float ss = seff(frac(sg.st));
      lh(sg.st, imin(sg.n, 12) * (ss < 0.5f ? 0.95f : 0.6f), sg.r, sg.q, sg.bass, ss, frac(sg.st), kind);
    }
    if (style != NEOSOUL && lhCell) {
      for (int b = b0; b < b1; b++)
        for (int i = 1; i < 16; i++) if (lhCell[i] == 'X' || lhCell[i] == 'x') {
          int st = b * 16 + i;
          int r, q, bs; chordAt(st, r, q, bs);
          lh(st, 2, r, q, bs, seff(frac(st)) * 0.8f, frac(st), kind);
        }
    }
    linePhrase(b0, b1 - b0, 0);
  }

  void texOctaves(int b0, int b1) {
    for (uint8_t i = 0; i < nseg; i++) {
      const Seg &sg = segs[i];
      if (sg.st < b0 * 16 || sg.st >= b1 * 16) continue;
      float ss = seff(frac(sg.st));
      lh(sg.st, sg.n * 0.9f, sg.r, sg.q, sg.bass, ss, frac(sg.st), style == SOUL || style == JAZZ || style == BLUES ? LH_SHELL : LH_FIFTH);
      int8_t cols[5]; uint8_t nc = colour(sg.q, imax(1, z - 1), cols);
      int8_t v[6]; uint8_t nv;
      voiceChord(sg.r, cols, nc, (int)tops[i], loT - 8, hiT - 6, z, v, nv);
      if (nv) {
        uint8_t k = nv > 3 ? nv - 3 : 0;
        chordNotes(sg.st + (rng.p(0.4f) ? 2 : 0), imin(sg.n, 8) * 0.8f * S().stacc, v + k, (uint8_t)(nv - k), 'x', ss * 0.7f, frac(sg.st));
      }
    }
    int sl = loL, sh = hiL;
    loL += 5; hiL += 4;
    linePhrase(b0, b1 - b0, 1);
    loL = sl; hiL = sh;
  }

  void texBlock(int b0, int b1) {
    for (uint8_t i = 0; i < nseg; i++) {
      const Seg &sg = segs[i];
      if (sg.st < b0 * 16 || sg.st >= b1 * 16) continue;
      lh(sg.st, sg.n * 0.9f, sg.r, sg.q, sg.bass, seff(frac(sg.st)), frac(sg.st), LH_ROOT);
    }
    int sl = loL;
    loL += 3;
    linePhrase(b0, b1 - b0, 2);
    loL = sl;
  }

  // ------------------------------------------------------------------ endings at phrase ends
  enum { E_BREATH, E_NONE, E_SLIDE, E_FILL, E_RUN, E_TREM, NEND };
  void phraseEnd(int p0) {
    int st = p0 * 16;
    if (p0 == secBars && rng.p(0.4f)) return;
    float w[NEND] = { 2, 3, 0, 0, 0, 0 };
    if (z >= 1) w[E_SLIDE] = 2;
    if (z >= 2) { w[E_FILL] = 3; w[E_RUN] = 2 + z * 0.5f; }
    if (z >= 2 && S().tremolo) w[E_TREM] = S().tremolo + slider;
    for (int e = 0; e < NEND; e++) w[e] *= fF(K_END, (uint16_t)e, gbar(st), 12);
    int e = wpick(w, NEND);
    fUse(K_END, (uint16_t)e, gbar(st));
    float fr = (float)p0 / secBars, ss = seff(fr);
    int nst = imin(st, secBars * 16 - 1);
    int r, q, bs; chordAt(nst, r, q, bs);
    if (e == E_RUN) {
      int8_t tg[6]; uint8_t nt = targets(r, q, z, tg);
      int tp = nearestPc((loL + hiL) / 2 + (int)rng.uni(-3, 5), tg, nt, 1);
      static const uint8_t RN[3] = { 4, 6, 8 };
      runInto(st, tp, RN[rng.below(3)], z, ss, fr);
    } else if (e == E_FILL) {
      cut((uint16_t)((st - 8) * 16), (uint16_t)(st * 16), false);
      lick(st - 8, loL, hiL, fr, st);
    } else if (e == E_SLIDE && nvoice) {
      int8_t v[6]; int d = rng.p(0.5f) ? 1 : -1;
      for (uint8_t i = 0; i < nvoice; i++) v[i] = (int8_t)(voice[i] + d);
      chordNotes(st - 1, 1, v, nvoice, 'x', ss, fr, L_R, 3);
    } else if (e == E_TREM && nvoice) {
      int a = voice[nvoice - 1], b2 = (rng.p(0.5f) || nvoice < 2) ? a - 12 : voice[nvoice - 2];
      for (int i = 0; i < 8; i++) add(st - 8 + i, 0.9f, i % 2 == 0 ? a : b2, vel('x', ss, 0.8f, L_R), L_R, ss);
    } else if (e == E_BREATH) {
      cut((uint16_t)((st - 4) * 16), (uint16_t)(st * 16), false);
    }
  }

  // ------------------------------------------------------------------ playing it out
  void begin(uint32_t s, uint32_t now) {
    playing = true;
    pendHome = pendKey = pendStyle = false; pendMove = 0;
    uint32_t pos = s & 15;
    uint32_t start = pos == 0 ? s : s - pos + 16;
    newSection(start, 0);
    genBlock(0);
    if (start == s) schedule(s, now, 0);
    else {                                         // started mid-bar: come in with the home chord
      int8_t cols[5]; uint8_t nc = colour(hq, z, cols);
      int8_t v[6]; uint8_t nv;
      voiceChord(hr, cols, nc, (loT + hiT) / 2, loT, hiT, z, v, nv);
      float len = (float)(start - s) * stepMs;
      for (uint8_t i = 0; i < nv; i++) note(v[i], vel('X', slider, 0.3f, L_R), now + i * 12, len);
      note(36 + pcOf(hr - 36), vel('x', slider, 0.3f, L_L), now, len, L_L);
    }
    schedule(s + 1, now, stepMs);
    plan(s + 2);
  }

  // send the planned notes of step s to the queue; base = ms from now to that step
  void schedule(uint32_t s, uint32_t now, float base) {
    if (s < secStart) return;
    uint32_t rel = s - secStart;
    if (rel >= (uint32_t)secBars * 16) return;
    uint16_t from = (uint16_t)(rel * 16), to = (uint16_t)(rel * 16 + 16);
    uint8_t blk = (uint8_t)((rel >> 6) & 7);
    float dv = (slider - blockHands[blk]) * 40.0f;          // loudness follows the slider at once
    for (uint16_t i = 0; i < nev; i++) {
      const Ev &e = ev[i];
      if (e.pos < from || e.pos >= to) continue;
      float t = base + (e.pos - from) / 16.0f * stepMs + e.off;
      if (t < 0) t = 0;
      note(e.note, clampi((int)(e.vel + dv), 1, 127), now + (uint32_t)t, e.len / 16.0f * stepMs, e.layer);
    }
  }

  // plan ahead: new sections and blocks two steps before they start
  void plan(uint32_t target) {
    if (target < secStart) return;
    uint32_t rel = target - secStart;
    bool atBar = (target & 15) == 0 && rel > 0;
    if (atBar && rel < (uint32_t)secBars * 16) {
      uint8_t zu = zoneOf(knob);
      bool knobMoved = zu != zUser && fabsf(knob - (zUser + 0.5f) / 5.0f) > 0.13f;
      if (pendHome || pendKey || pendStyle || pendMove || knobMoved) {
        uint8_t mv = pendMove;
        pendHome = pendKey = pendStyle = false; pendMove = 0;
        trimOffs(nowMs + (uint32_t)(2 * stepMs) + 40);
        newSection(target, mv);
        genBlock(0);
        return;
      }
    }
    if (rel >= (uint32_t)secBars * 16) {
      uint8_t mv = pendMove;
      pendHome = pendKey = pendStyle = false; pendMove = 0;
      newSection(target, mv);
      genBlock(0);
      return;
    }
    if ((rel & 63) == 0 && (rel >> 6) == blockNext) genBlock(blockNext);
  }

  // all pads let go: nothing new; what sounds rings out (at most 1.5 s)
  void release(uint32_t now) {
    playing = false; nev = 0;
    uint16_t k = 0;
    for (uint16_t i = 0; i < qn; i++) {
      if (qu[i].v) continue;
      QEv e = qu[i];
      if ((int32_t)(e.t - (now + 1500)) > 0) e.t = now + 1500;
      qu[k++] = e;
    }
    qn = k;
    pendHome = pendKey = pendStyle = false; pendMove = 0;
  }

  void say(const char *fmt, ...) {
#ifdef JAM_LAB
    if (!logFn) return;
    char buf[200];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    logFn(buf);
#else
    (void)fmt;
#endif
  }
};

}  // namespace jam
