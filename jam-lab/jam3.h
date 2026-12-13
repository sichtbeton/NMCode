// jam3.h - Jam 3.0: a keys player (piano / Rhodes) that improvises in phrases around your chord.
//
// What is new against Jam 2.0:
//   - It plays phrases of 2, 4 or 8 bars. For each phrase it picks an idea (long ringing chords,
//     a comping groove, stabs, a guitar-like strum, a two-note riff, block chords with a melody,
//     a lick answered by chords, or a rest) and an ending (anticipation, slide, breath, fill, run,
//     tremolo).
//   - It remembers its last 8 phrases and repeats them with a twist, answers them, or brings back
//     an older one.
//   - The top notes of the chords follow a planned shape across each phrase (arch, fall, rise,
//     wave, valley, held). The chord shape is built under that top note.
//   - Chords: the pad you press is home. The player moves to other chords by itself along known
//     routes (ii-V, neo-soul descent, backdoor ...) and every phrase starts at home again.
//     While a chord pad is held, it stays on that chord.
//   - Mood: fullness and energy drift slowly around the knob and slider. Moving them takes over
//     at once.
//
// Pads (0-based): 0..6 = the 7 chords of the key (sets home), 7 = settings (handled outside),
//                 8 = surprise chord, 9 = turnaround home, 10 = walk-up, 11 = fill now.
// Knob   = fullness, in 5 zones: plain, rich, moves and fills, + counter-melody, + lead.
//          Higher zones also wander further from home.
// Slider = energy: soft, long, laid back -> loud, accented, short, busy, pushing.
//
// Header-only, no heap, no STL: meant to run on the ESP32 later.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace jam3 {

static const char* const VERSION = "3.0";

typedef void (*OutFn)(uint8_t note, uint8_t vel);   // vel 0 = note-off
typedef void (*LogFn)(const char* line);             // test bench only (phrase log)

enum { NEOSOUL = 0, GOSPEL, SOUL, BLUES, JAZZ, FUNK, NUM_STYLES };
enum { PAD_SETTINGS = 7, PAD_SURPRISE = 8, PAD_TURN = 9, PAD_WALK = 10, PAD_FILL = 11 };
enum { L_COMP = 0, L_LH, L_COUNTER, L_LEAD, NUM_LAYERS };

static const int8_t MAJOR[7] = {0, 2, 4, 5, 7, 9, 11};

// ================================================================ chords
struct Col { int8_t n; int8_t iv[5]; };
enum { K_MAJ = 0, K_MIN, K_DOM, K_HDIM, K_DIM, K_SUS, K_DOM7S9, K_NUM };
// 4 colour levels per chord kind: plain, 9ths, 11/13, bold
static const Col KIND_COL[K_NUM][4] = {
  /* MAJ  */ {{3, {4, 11, 7}}, {4, {4, 11, 2, 7}}, {4, {4, 11, 2, 9}}, {4, {4, 11, 2, 6}}},
  /* MIN  */ {{3, {3, 10, 7}}, {4, {3, 10, 2, 7}}, {4, {3, 10, 2, 5}}, {5, {3, 10, 2, 5, 9}}},
  /* DOM  */ {{3, {4, 10, 7}}, {3, {4, 10, 2}}, {4, {4, 10, 2, 9}}, {4, {4, 10, 3, 8}}},
  /* HDIM */ {{3, {3, 10, 6}}, {4, {3, 10, 6, 5}}, {4, {3, 10, 6, 5}}, {5, {3, 10, 6, 5, 8}}},
  /* DIM  */ {{3, {3, 9, 6}}, {3, {3, 9, 6}}, {4, {3, 9, 6, 2}}, {4, {3, 9, 6, 2}}},
  /* SUS  */ {{3, {5, 10, 7}}, {4, {5, 10, 2, 7}}, {4, {5, 10, 2, 9}}, {4, {5, 10, 2, 9}}},
  /* 7#9  */ {{3, {4, 10, 3}}, {3, {4, 10, 3}}, {4, {4, 10, 3, 7}}, {4, {4, 10, 3, 8}}},
};
static const Col NS_DIA[7][4] = {
  /* I    */ {{3, {4, 11, 7}}, {4, {4, 11, 2, 7}}, {4, {4, 11, 2, 9}}, {4, {4, 9, 2, 7}}},
  /* ii   */ {{3, {3, 10, 7}}, {4, {3, 10, 2, 7}}, {4, {3, 10, 2, 5}}, {5, {3, 10, 2, 5, 9}}},
  /* iii  */ {{3, {3, 10, 7}}, {4, {3, 10, 5, 7}}, {4, {3, 10, 5, 7}}, {4, {3, 10, 2, 5}}},
  /* IV   */ {{3, {4, 11, 7}}, {4, {4, 11, 2, 7}}, {4, {4, 11, 2, 6}}, {5, {4, 11, 2, 6, 9}}},
  /* V    */ {{3, {4, 10, 7}}, {4, {5, 10, 2, 7}}, {4, {4, 10, 2, 9}}, {4, {4, 10, 3, 8}}},
  /* vi   */ {{3, {3, 10, 7}}, {4, {3, 10, 2, 7}}, {4, {3, 10, 2, 5}}, {5, {3, 10, 2, 5, 7}}},
  /* vii  */ {{3, {3, 10, 6}}, {4, {3, 10, 6, 5}}, {4, {3, 10, 6, 5}}, {5, {3, 10, 6, 5, 8}}},
};
static const Col FK_DIA[7][4] = {
  /* I9   */ {{3, {4, 10, 7}}, {3, {4, 10, 2}}, {4, {4, 10, 2, 9}}, {3, {4, 10, 3}}},
  /* ii   */ {{3, {3, 10, 7}}, {3, {3, 10, 2}}, {4, {3, 10, 2, 5}}, {4, {3, 10, 5, 9}}},
  /* iii  */ {{3, {3, 10, 7}}, {3, {3, 10, 5}}, {4, {3, 10, 5, 7}}, {4, {3, 10, 5, 7}}},
  /* IV9  */ {{3, {4, 10, 7}}, {3, {4, 10, 2}}, {4, {4, 10, 2, 9}}, {4, {4, 10, 2, 6}}},
  /* V9   */ {{3, {4, 10, 7}}, {3, {4, 10, 2}}, {4, {4, 10, 2, 9}}, {4, {4, 10, 3, 8}}},
  /* vi   */ {{3, {3, 10, 7}}, {3, {3, 10, 2}}, {4, {3, 10, 2, 5}}, {4, {3, 10, 2, 5}}},
  /* vii  */ {{3, {3, 10, 6}}, {3, {3, 10, 6}}, {4, {3, 10, 6, 5}}, {4, {3, 10, 6, 5}}},
};
static const int8_t NS_KIND[7] = {K_MAJ, K_MIN, K_MIN, K_MAJ, K_DOM, K_MIN, K_HDIM};
static const int8_t FK_KIND[7] = {K_DOM, K_MIN, K_MIN, K_DOM, K_DOM, K_MIN, K_HDIM};
static const char* const KIND_NAME[K_NUM] = {"maj", "m", "7", "m7b5", "dim", "sus", "7#9"};
static const char* const PC_NAME[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};

struct Chord {
  int8_t root;     // pitch class
  int8_t n;
  int8_t iv[5];    // upper tones above the root
  int8_t degree;   // 0..6 if in the key, -1 otherwise
  int8_t kind;
  bool has(int pc) const {
    int r = ((pc - root) % 12 + 12) % 12;
    if (r == 0) return true;
    for (int i = 0; i < n; i++) if (iv[i] % 12 == r) return true;
    return false;
  }
  int third() const { for (int i = 0; i < n; i++) if (iv[i] == 3 || iv[i] == 4 || iv[i] == 5) return iv[i]; return -1; }
  int seventh() const {
    if (kind == K_DIM) return 9;
    for (int i = 0; i < n; i++) if (iv[i] == 10 || iv[i] == 11) return iv[i];
    return -1;
  }
  bool same(const Chord& o) const { return root == o.root && kind == o.kind; }
};

// ================================================================ rhythm material
// A cell is 2 bars of 16ths. Hit: step, length in steps, accent (0 ghost, 1 normal, 2 accent).
struct Hit { int8_t step, len, acc; };
struct Cell { int8_t n; Hit h[16]; };

static const Cell NS_CELLS[] = {   // sparse -> busy
  {2, {{0, 15, 2}, {16, 15, 1}}},                                           // whole notes
  {1, {{0, 31, 2}}},                                                        // one chord over two bars
  {4, {{0, 11, 2}, {12, 3, 0}, {16, 11, 1}, {28, 3, 0}}},                   // lazy: long chord, late answer
  {3, {{0, 13, 2}, {14, 14, 2}, {30, 2, 0}}},                               // anticipation, tied over
  {4, {{0, 5, 2}, {6, 9, 1}, {16, 5, 2}, {22, 9, 1}}},                      // Charleston
  {4, {{2, 5, 1}, {8, 7, 2}, {18, 5, 1}, {24, 7, 2}}},                      // reverse Charleston
  {5, {{0, 6, 2}, {6, 8, 1}, {14, 8, 1}, {22, 4, 0}, {26, 6, 1}}},
  {8, {{0, 4, 2}, {6, 4, 1}, {10, 2, 0}, {14, 6, 1}, {20, 2, 0}, {22, 4, 1}, {27, 2, 0}, {29, 3, 1}}},
  {12, {{0, 3, 2}, {3, 2, 0}, {6, 2, 1}, {8, 2, 0}, {10, 3, 1}, {14, 2, 1}, {16, 2, 0}, {19, 3, 1}, {22, 2, 1}, {24, 2, 0}, {26, 3, 1}, {30, 2, 1}}},
};
static const int NS_NCELLS = sizeof(NS_CELLS) / sizeof(Cell);
static const Cell FK_CELLS[] = {
  {4, {{0, 2, 2}, {10, 2, 1}, {16, 2, 2}, {26, 2, 1}}},
  {6, {{0, 2, 2}, {6, 1, 1}, {10, 2, 1}, {16, 2, 2}, {22, 1, 1}, {26, 2, 1}}},
  {7, {{0, 2, 2}, {3, 1, 0}, {6, 2, 1}, {14, 2, 1}, {16, 2, 2}, {22, 2, 1}, {27, 1, 0}}},
  {10, {{0, 1, 2}, {3, 1, 0}, {6, 1, 1}, {10, 1, 1}, {12, 1, 0}, {14, 2, 1}, {16, 1, 2}, {19, 1, 0}, {22, 1, 1}, {27, 1, 1}}},
  {14, {{0, 1, 2}, {3, 1, 0}, {4, 1, 1}, {7, 1, 0}, {10, 1, 1}, {12, 1, 0}, {14, 1, 1}, {16, 1, 2}, {19, 1, 0}, {20, 1, 1}, {22, 1, 1}, {26, 1, 0}, {27, 1, 1}, {30, 1, 0}}},
  {16, {{0, 1, 2}, {2, 1, 0}, {3, 1, 1}, {6, 1, 1}, {7, 1, 0}, {8, 1, 0}, {10, 1, 2}, {11, 1, 0}, {13, 1, 1}, {14, 1, 0}, {16, 1, 2}, {18, 1, 0}, {19, 1, 1}, {22, 1, 1}, {26, 1, 2}, {29, 1, 1}}},
};
static const int FK_NCELLS = sizeof(FK_CELLS) / sizeof(Cell);
static const Cell STAB_CELLS[] = {
  {4, {{4, 2, 1}, {12, 2, 2}, {20, 2, 1}, {28, 2, 2}}},                     // backbeat 2 and 4
  {6, {{4, 2, 1}, {10, 1, 0}, {12, 2, 2}, {20, 2, 1}, {26, 1, 0}, {28, 2, 2}}},   // gospel 2 and 4 with pickup
  {8, {{2, 1, 1}, {6, 1, 1}, {10, 1, 1}, {14, 1, 1}, {18, 1, 1}, {22, 1, 1}, {26, 1, 1}, {30, 1, 2}}},  // off-beat skank
  {5, {{0, 2, 2}, {7, 1, 1}, {12, 2, 1}, {16, 2, 2}, {27, 2, 1}}},          // push stabs
};
static const int NSTAB = sizeof(STAB_CELLS) / sizeof(Cell);

// Strums: one bar. up = 1 for an up-stroke (high to low, only the upper notes).
struct SHit { int8_t st, up, acc; };
struct Strum { int8_t n; SHit h[8]; };
static const Strum STRUMS[] = {
  {4, {{0, 0, 2}, {6, 1, 0}, {8, 0, 1}, {14, 1, 0}}},
  {6, {{0, 0, 2}, {4, 0, 1}, {6, 1, 0}, {10, 1, 1}, {12, 0, 1}, {14, 1, 0}}},
  {8, {{0, 0, 2}, {2, 1, 0}, {4, 0, 1}, {6, 1, 0}, {8, 0, 2}, {10, 1, 0}, {12, 0, 1}, {14, 1, 0}}},
  {8, {{0, 0, 2}, {3, 1, 0}, {4, 0, 1}, {6, 1, 1}, {8, 0, 2}, {11, 1, 0}, {12, 0, 1}, {14, 1, 1}}},
};
static const int NSTRUM = sizeof(STRUMS) / sizeof(Strum);

// Riffs: one bar of two-note hits (guide tones).
static const Cell RIFFS[] = {
  {6, {{0, 2, 2}, {3, 1, 0}, {6, 2, 1}, {10, 2, 1}, {12, 1, 0}, {14, 2, 1}}},
  {6, {{0, 1, 2}, {2, 1, 0}, {4, 2, 1}, {7, 1, 1}, {10, 1, 0}, {11, 2, 2}}},
  {4, {{0, 4, 2}, {6, 2, 1}, {8, 4, 1}, {14, 2, 1}}},
  {5, {{0, 2, 2}, {4, 1, 0}, {6, 3, 1}, {12, 1, 0}, {13, 3, 2}}},
};
static const int NRIFF = sizeof(RIFFS) / sizeof(Cell);

// ================================================================ melody material
// Licks in semitones above the chord root. ln 0 = a grace note crushed into the next note.
#define KM (1 << K_MAJ)
#define Km (1 << K_MIN)
#define KD ((1 << K_DOM) | (1 << K_DOM7S9) | (1 << K_SUS))
struct Lick { int8_t n; int8_t iv[7]; int8_t st[7]; int8_t ln[7]; uint8_t kinds; };
static const Lick LICKS[] = {
  {5, {7, 6, 5, 3, 0}, {0, 1, 2, 3, 4}, {1, 1, 1, 1, 6}, KD | Km},          // blues descending 5 b5 4 b3 1
  {5, {7, 9, 12, 14, 16}, {0, 1, 2, 3, 4}, {1, 1, 1, 1, 6}, KM | KD},       // gospel run up 5 6 1 2 3
  {3, {3, 4, 0}, {2, 2, 4}, {0, 2, 6}, KM | KD},                            // crushed 3rd
  {4, {14, 12, 9, 7}, {0, 2, 3, 4}, {2, 1, 1, 6}, KM | Km | KD},            // neo-soul 9th fall
  {6, {10, 12, 15, 12, 10, 7}, {0, 1, 2, 4, 5, 6}, {1, 1, 2, 1, 1, 6}, Km | KD},   // minor pentatonic
  {4, {10, 12, 10, 12}, {0, 2, 3, 6}, {1, 1, 2, 4}, Km | KD},              // funk b7-1
  {5, {16, 14, 12, 9, 7}, {0, 1, 2, 4, 6}, {1, 1, 2, 2, 6}, KM | KD},       // pentatonic falling 3 2 1 6 5
  {4, {15, 16, 12, 9}, {2, 2, 4, 6}, {0, 2, 2, 6}, KM | KD},                // crushed 3rd falling to the 6th
  {5, {7, 10, 14, 17, 14}, {0, 2, 3, 4, 6}, {2, 1, 1, 2, 6}, Km},           // minor 11 climb
  {3, {5, 3, 4}, {0, 1, 2}, {1, 1, 6}, KM | KD},                            // enclosure into the 3rd
  {6, {12, 14, 15, 16, 19, 16}, {0, 1, 2, 2, 3, 4}, {1, 1, 0, 1, 1, 6}, KM | KD},  // 1 2 b3-3 5 3
  {5, {19, 17, 15, 12, 10}, {0, 1, 2, 3, 4}, {1, 1, 1, 2, 6}, Km},          // minor fall from the 5th
};
static const int NLICK = sizeof(LICKS) / sizeof(Lick);

// Lead motifs (one bar): rhythm + contour in scale steps ending on the target (0)
struct Rhy { int8_t n; int8_t st[6]; int8_t ln[6]; };
static const Rhy MOTIF_RHY[] = {
  {3, {2, 4, 6}, {2, 2, 6}},
  {4, {0, 2, 3, 4}, {2, 1, 1, 6}},
  {3, {8, 10, 12}, {2, 2, 4}},
  {4, {6, 8, 9, 10}, {2, 1, 1, 6}},
  {5, {2, 3, 4, 6, 8}, {1, 1, 2, 2, 8}},
  {3, {4, 7, 10}, {3, 3, 6}},
  {4, {2, 4, 6, 8}, {2, 2, 2, 8}},
  {2, {0, 6}, {6, 10}},
};
static const int NMOTIF = sizeof(MOTIF_RHY) / sizeof(Rhy);
static const Rhy ANSWER_RHY[] = { {2, {6, 8}, {2, 8}}, {2, {10, 12}, {2, 4}}, {3, {4, 6, 8}, {2, 2, 6}} };
static const Rhy ENDING_RHY[] = { {4, {0, 2, 4, 8}, {2, 2, 4, 8}}, {3, {2, 4, 8}, {2, 4, 8}}, {5, {0, 2, 3, 4, 6}, {2, 1, 1, 2, 10}} };
struct Contour { int8_t n; int8_t s[6]; };
static const Contour CONTOURS[] = {
  {2, {1, 0}}, {2, {-1, 0}}, {2, {2, 0}},
  {3, {2, 1, 0}}, {3, {-1, 1, 0}}, {3, {1, 2, 0}}, {3, {-2, -1, 0}}, {3, {0, 1, 0}},
  {4, {3, 2, 1, 0}}, {4, {-1, 0, 2, 0}}, {4, {1, 0, -1, 0}}, {4, {2, 3, 1, 0}}, {4, {-2, -1, 1, 0}},
  {5, {4, 3, 2, 1, 0}}, {5, {0, 1, 2, 1, 0}}, {5, {2, 1, -1, 1, 0}}, {5, {-1, 0, 1, 2, 0}},
};
static const int NCONTOURS = sizeof(CONTOURS) / sizeof(Contour);

// ================================================================ chord routes
// A route is the walk the player takes away from home and back during one phrase.
// Step modes: 0 = a step of the key counted from home, 1 = a chord at a distance in semitones
// from home with its own kind, 2 = the home chord's own kind moved by semitones (planing).
struct RStep { int8_t mode, a, kind; };
// loop 1 = the chords repeat through the phrase; loop 2 = the last chord is a short approach (2 beats)
struct Route { int8_t adv; uint8_t styles; int8_t n; int8_t loop; RStep s[4]; const char* name; };
#define RNS 1
#define RFK 2
static const Route ROUTES[] = {
  {0, RNS | RFK, 1, 0, {{0, 0, 0}}, "stay home"},
  {1, RNS | RFK, 2, 1, {{0, 0, 0}, {0, 3, 0}}, "home and a 4th up"},
  {1, RNS, 2, 1, {{0, 0, 0}, {0, 1, 0}}, "home and a step up"},
  {1, RFK, 2, 1, {{0, 0, 0}, {1, 10, K_DOM}}, "home and a whole step down"},
  {1, RNS | RFK, 2, 1, {{0, 1, 0}, {0, 4, 0}}, "ii-V vamp"},
  {2, RNS, 4, 0, {{0, 3, 0}, {0, 2, 0}, {0, 1, 0}, {0, 0, 0}}, "neo-soul descent IV-iii-ii-I"},
  {2, RNS, 4, 0, {{0, 0, 0}, {0, 5, 0}, {0, 1, 0}, {0, 4, 0}}, "I-vi-ii-V"},
  {2, RNS, 4, 0, {{0, 0, 0}, {0, 2, 0}, {0, 5, 0}, {0, 3, 0}}, "I-iii-vi-IV"},
  {2, RNS | RFK, 3, 0, {{0, 0, 0}, {0, 1, 0}, {0, 4, 0}}, "I-ii-V"},
  {2, RNS | RFK, 2, 2, {{0, 0, 0}, {2, 1, 0}}, "slide from a half step up"},
  {2, RNS, 3, 0, {{0, 0, 0}, {1, 5, K_MIN}, {1, 10, K_DOM}}, "backdoor I-ivm-bVII7"},
  {3, RNS, 4, 0, {{0, 0, 0}, {1, 9, K_DOM7S9}, {0, 1, 0}, {0, 4, 0}}, "I-VI7#9-ii-V"},
  {3, RNS | RFK, 3, 2, {{0, 0, 0}, {0, 1, 0}, {1, 1, K_DOM}}, "I-ii-bII7 tritone"},
  {3, RNS, 3, 0, {{0, 0, 0}, {2, 3, 0}, {2, 1, 0}}, "planing I-bIII-bII"},
  {3, RFK, 3, 2, {{0, 0, 0}, {1, 5, K_DOM}, {1, 6, K_DIM}}, "I-IV7-#IVdim"},
};
static const int NROUTES = sizeof(ROUTES) / sizeof(Route);

// ================================================================ phrase ideas
enum { I_PAD = 0, I_COMP, I_STAB, I_STRUM, I_RIFF, I_BLOCK, I_LICK, I_REST, NUM_IDEAS };
static const char* const IDEA_NAME[NUM_IDEAS] = {"pad", "comp", "stabs", "strum", "riff", "block chords", "lick+answer", "rest"};
static const int8_t IDEA_W[2][NUM_IDEAS] = {
  /* neo-soul */ {30, 30, 4, 10, 4, 10, 12, 4},
  /* funk     */ {4, 34, 16, 14, 16, 4, 10, 2},
};
enum { E_NONE = 0, E_ANTIC, E_BREATH, E_SLIDE, E_FILL, E_RUN, E_TREM, NUM_ENDINGS };
static const char* const END_NAME[NUM_ENDINGS] = {"-", "anticipation", "breath", "slide", "fill", "run", "tremolo"};
enum { C_ARCH = 0, C_FALL, C_RISE, C_WAVE, C_VALLEY, C_HOLD, NUM_SHAPES };
static const char* const SHAPE_NAME[NUM_SHAPES] = {"arch", "fall", "rise", "wave", "valley", "held"};
enum { F_NEW = 0, F_TWIST, F_ANSWER, F_RECALL };
static const char* const FORM_NAME[4] = {"new", "repeat+twist", "answer", "recall"};

struct Phrase {
  int8_t len;       // bars
  int8_t idea, ending, route, unitBars, shape, centre, span, cell, colour;
  int8_t motifR, motifC, strum, riff, runUp, dropHit, lickShift;
  uint8_t lickSeed, fillSeed;
  int8_t feel;      // ms behind (+) or ahead (-) of the beat
};

// ================================================================ engine
class Engine {
public:
  OutFn out = nullptr;
  LogFn log = nullptr;
  bool stopOnRelease = false;   // Jam 3.0 keeps playing after you let go; the clock stop ends it

  void setKey(int k) { key_ = ((k % 12) + 12) % 12; }
  void setStyle(int s) { style_ = (s == FUNK) ? FUNK : NEOSOUL; }   // two styles built so far
  void setControls(uint8_t full127, uint8_t energy127) { fC_ = full127 / 127.0f; eC_ = energy127 / 127.0f; }
  void seed(uint32_t s) { rng_ = s ? s : 1; }
  bool isPlaying() const { return playing_; }

  void pressPad(uint8_t pad, uint32_t now) {
    if (pad < 7) {
      heldMask_ |= (1u << pad);
      home_ = pad;
      ovN_ = 0; surpriseOn_ = false;
      if (!playing_) {
        playing_ = true; voiceN_ = 0; counterNote_ = 0;
        fD_ = eD_ = fT_ = eT_ = 0; driftBars_ = 8; holdBars_ = 0; fRef_ = fC_; eRef_ = eC_;
        f_ = fC_; e_ = eC_;
        if (!centre_) centre_ = funk() ? 70 : 72;
        phr_ = basePhrase();
      }
      startPending();
      changeChord(homeChord(), now, true);
      return;
    }
    if (!playing_) return;
    if (pad == PAD_SURPRISE) startSurprise(now);
    else if (pad == PAD_TURN) startTurnaround(now);
    else if (pad == PAD_WALK) startWalkUp(now);
    else if (pad == PAD_FILL) { fillNow_ = true; fillAt_ = si_ + 1; }
  }

  void releasePad(uint8_t pad, uint32_t now) {
    if (pad < 7) heldMask_ &= ~(1u << pad);
    if (heldMask_ == 0 && stopOnRelease) stop(now);
  }

  void stop(uint32_t now) {
    playing_ = false;
    for (int l = 0; l < NUM_LAYERS; l++) killLayer(l, now + 250);
    ovN_ = 0;
  }

  // Called once per 16th note. si counts 16ths from the song start (bar = si / 16).
  void step(uint32_t si, uint32_t now, float stepMs) {
    si_ = si; stepMs_ = stepMs; stepTime_ = now;
    if (!playing_) return;
    if ((si & 15) == 0) barTick(si);
    if (pending_) return;                      // waiting for the next bar line to start a phrase
    overrideStep(si);
    routeStep(si);
    bodyStep(si);
    leadStep(si);
    counterStep(si);
    fillStep(si);
  }

  void service(uint32_t now) {
    for (int i = 0; i < qn_; ) {
      if ((int32_t)(now - q_[i].t) >= 0) { Ev e = q_[i]; q_[i] = q_[--qn_]; send(e); }
      else i++;
    }
  }

  // stats for tests
  uint32_t dropped = 0, maxQueue = 0;
  uint8_t dbgLayer = 0;
  float fullness() const { return f_; }
  float energy() const { return e_; }

private:
  struct Ev { uint32_t t; uint16_t id; uint8_t note, vel, layer; };
  struct CEv { int16_t at; Chord c; };      // a chord change inside the phrase (step from its start)
  struct OEv { uint32_t at; Chord c; };     // a chord change from a move pad (absolute step)

  int key_ = 0, style_ = NEOSOUL;
  uint32_t rng_ = 12345;
  bool playing_ = false, pending_ = false;
  uint32_t heldMask_ = 0;
  int home_ = 0;
  uint32_t si_ = 0, stepTime_ = 0;
  float stepMs_ = 125;

  // mood: centre from the controls, drift around it
  float fC_ = 0.4f, eC_ = 0.4f, fRef_ = 0.4f, eRef_ = 0.4f;
  float fD_ = 0, eD_ = 0, fT_ = 0, eT_ = 0;
  float f_ = 0.4f, e_ = 0.4f;
  int driftBars_ = 8, holdBars_ = 0, lastZone_ = -1;
  bool replan_ = false;

  // phrase
  Phrase phr_ = {}; uint32_t phStart_ = 0, origin_ = 0; int phLenSteps_ = 64, endStart_ = 64;
  Phrase mem_[8]; int memN_ = 0, memHead_ = 0;
  int lastForm_ = 0, lastIdea_ = -1, ideaRun_ = 0;
  int centre_ = 0;
  CEv cev_[16]; int cevN_ = 0;
  bool antDone_ = false;

  // move pads
  OEv ov_[8]; int ovN_ = 0; uint32_t ovEnd_ = 0; bool ovNewPhrase_ = false; bool surpriseOn_ = false;
  bool fillNow_ = false; uint32_t fillAt_ = 0;

  // sound state
  Chord cur_ = {0, 0, {0}, 0, 0};
  int8_t voice_[6]; int voiceN_ = 0;
  int lastStruckSi_ = -100, lastChangeSi_ = -100;
  int padMoveAt_ = -1;
  int8_t blockShape_[6]; int blockN_ = 0;
  int lickStartSi_ = -1, lickIdx_ = -1, lickBase_ = 0, lickN_ = 0;   // a lick in progress
  int counterNote_ = 0, counterSame_ = 0;
  int lastMel_ = 0;
  // lead (zone 4)
  const Rhy* barR_ = nullptr; const Contour* barC_ = nullptr; int barTgt_ = 0; bool barTgtValid_ = false; int barCentre_ = 79;

  Ev q_[256]; int qn_ = 0;
  uint16_t nextId_ = 1;
  uint16_t sounding_[128];
  uint8_t soundLayer_[128];
  bool init_ = false;

  // ------------------------------------------------ helpers
  uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
  float frand() { return (rnd() & 0xFFFF) / 65536.0f; }
  int irand(int n) { return n > 0 ? (int)(rnd() % (uint32_t)n) : 0; }
  bool chance(float p) { return frand() < p; }
  static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
  static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
  static int absi(int v) { return v < 0 ? -v : v; }
  bool funk() const { return style_ == FUNK; }
  int sty() const { return funk() ? 1 : 0; }

  int zoneOf(float f) const { return f < 0.2f ? 0 : f < 0.4f ? 1 : f < 0.6f ? 2 : f < 0.8f ? 3 : 4; }
  int zone() const { return zoneOf(f_); }
  int adventure() const { int z = zone(); return z > 3 ? 3 : z; }
  bool locked() const { return (heldMask_ & 0x7F) != 0; }

  Chord makeChord(int rootPc, const Col& col, int degree, int kind) const {
    Chord c; c.root = (int8_t)(((rootPc % 12) + 12) % 12); c.n = col.n; c.degree = (int8_t)degree; c.kind = (int8_t)kind;
    for (int i = 0; i < 5; i++) c.iv[i] = i < col.n ? col.iv[i] : 0;
    return c;
  }
  Chord diatonic(int d, int lv) const {
    d = ((d % 7) + 7) % 7;
    const Col& col = funk() ? FK_DIA[d][lv] : NS_DIA[d][lv];
    return makeChord(key_ + MAJOR[d], col, d, funk() ? FK_KIND[d] : NS_KIND[d]);
  }
  Chord kindChord(int rootPc, int kind, int lv) const { return makeChord(rootPc, KIND_COL[kind][lv], -1, kind); }
  int colour() const { return phr_.colour; }
  Chord homeChord() const { return diatonic(home_, phr_.len ? colour() : 1); }

  // ================================================ mood
  void barTick(uint32_t si) {
    // the controls moved: follow at once, pause the drift for a few bars
    float dk = fC_ - fRef_, ds = eC_ - eRef_;
    if (dk > 0.03f || dk < -0.03f || ds > 0.03f || ds < -0.03f) {
      fD_ = eD_ = fT_ = eT_ = 0; holdBars_ = 4;
      if (zoneOf(fC_) != zoneOf(fRef_)) replan_ = true;
      fRef_ = fC_; eRef_ = eC_;
    }
    if (holdBars_ > 0) holdBars_--;
    else {
      if (--driftBars_ <= 0) {
        driftBars_ = 8 + irand(9);
        float r = frand();
        const float AF = 0.16f, AE = 0.2f;
        if (r < 0.2f) { fT_ = AF; eT_ = AE; }                         // build up
        else if (r < 0.4f) { fT_ = -AF; eT_ = -AE; }                  // calm down
        else { fT_ = (frand() * 2 - 1) * AF; eT_ = (frand() * 2 - 1) * AE; }
      }
      fD_ += (fT_ - fD_) * 0.12f; eD_ += (eT_ - eD_) * 0.12f;
    }
    f_ = clampf(fC_ + fD_, 0, 1); e_ = clampf(eC_ + eD_, 0, 1);
    int z = zone();
    if (lastZone_ >= 0 && z != lastZone_ && holdBars_ == 0 && absi(z - lastZone_) >= 2) replan_ = true;
    lastZone_ = z;

    if (pending_) { pending_ = false; origin_ = si; newPhrase(si); return; }
    if (ovN_ > 0 && ovNewPhrase_) return;      // a turnaround is running; it starts the next phrase
    if ((int)(si - phStart_) >= phLenSteps_ || (replan_ && ((si - origin_) / 16) % 2 == 0)) {
      replan_ = false;
      newPhrase(si);
    }
  }

  void startPending() { pending_ = true; replan_ = false; }

  // ================================================ phrase planning
  Phrase basePhrase() {
    Phrase p; memset(&p, 0, sizeof p);
    p.len = 4; p.colour = 1; p.centre = (int8_t)centre_; p.span = 4; p.dropHit = -1; p.unitBars = 1;
    return p;
  }

  int pickWeighted(const int* w, int n) {
    int tot = 0; for (int i = 0; i < n; i++) tot += w[i] > 0 ? w[i] : 0;
    if (tot <= 0) return 0;
    int r = irand(tot);
    for (int i = 0; i < n; i++) { if (w[i] <= 0) continue; if (r < w[i]) return i; r -= w[i]; }
    return n - 1;
  }

  int pickIdea() {
    int w[NUM_IDEAS]; int z = zone();
    for (int i = 0; i < NUM_IDEAS; i++) w[i] = IDEA_W[sty()][i] * 10;
    if (z == 0) { w[I_BLOCK] = 0; w[I_LICK] = 0; w[I_RIFF] /= 2; w[I_STRUM] /= 2; }
    if (z == 1) { w[I_BLOCK] = 0; w[I_LICK] /= 2; }
    if (z == 4) { w[I_BLOCK] /= 3; w[I_STRUM] /= 2; w[I_RIFF] /= 2; }
    float e = e_;
    w[I_PAD] = (int)(w[I_PAD] * (1.6f - 1.2f * e));
    w[I_REST] = (int)(w[I_REST] * (1.3f - e));
    w[I_COMP] = (int)(w[I_COMP] * (0.6f + 0.8f * e));
    w[I_STRUM] = (int)(w[I_STRUM] * (0.4f + 1.0f * e));
    w[I_RIFF] = (int)(w[I_RIFF] * (0.4f + 1.0f * e));
    w[I_STAB] = (int)(w[I_STAB] * (0.3f + 1.2f * e));
    if (lastIdea_ == I_REST) w[I_REST] = 0;
    if (lastIdea_ >= 0) w[lastIdea_] = ideaRun_ >= 2 ? 0 : w[lastIdea_] / 2;   // repeats come from memory
    return pickWeighted(w, NUM_IDEAS);
  }

  int pickEnding(int len, int idea) {
    int w[NUM_ENDINGS] = {30, 25, 10, 0, 0, 0, 0};
    int z = zone();
    if (z >= 1) w[E_SLIDE] = funk() ? 4 : 10;
    if (z >= 2) { w[E_FILL] = 15; w[E_RUN] = (int)(12 * (0.4f + e_)); w[E_TREM] = funk() ? 3 : 6; }
    if (idea == I_REST) { w[E_FILL] = w[E_RUN] = w[E_TREM] = 0; w[E_BREATH] = 0; }
    if (idea == I_LICK) w[E_FILL] /= 2;
    if (len == 2) { w[E_TREM] = 0; w[E_FILL] /= 2; }
    return pickWeighted(w, NUM_ENDINGS);
  }

  int pickShape() {
    static const int W[NUM_SHAPES] = {4, 4, 3, 3, 3, 1};    // a held top note only now and then
    return pickWeighted(W, NUM_SHAPES);
  }

  int pickRoute() {
    if (locked()) return 0;
    int w[NROUTES]; int adv = adventure();
    uint8_t sm = funk() ? RFK : RNS;
    for (int i = 0; i < NROUTES; i++) {
      const Route& r = ROUTES[i];
      w[i] = 0;
      if (!(r.styles & sm) || r.adv > adv) continue;
      w[i] = r.adv == 3 ? 4 : 3;
    }
    w[0] = 40 - 8 * adv;
    if (home_ == 6) w[0] += 10;                  // the half-diminished chord rarely wanders well
    return pickWeighted(w, NROUTES);
  }

  int pickCell(int idea) {
    float e = e_;
    if (idea == I_STAB) return irand(NSTAB);
    if (funk()) {
      int i = (int)(e * (FK_NCELLS - 1) + (frand() - 0.5f) * 1.6f + 0.5f);
      if (idea == I_PAD || idea == I_REST) i = 0;
      return clampi(i, 0, FK_NCELLS - 1);
    }
    if (idea == I_PAD || idea == I_REST) return clampi((int)(e * 3.5f + frand() * 1.5f), 0, 3);
    int i = 2 + (int)(e * (NS_NCELLS - 3) + (frand() - 0.5f) * 2.4f + 0.5f);
    return clampi(i, 2, NS_NCELLS - 1);
  }

  void walkCentre(int by) {
    int lo = funk() ? 66 : 65, hi = funk() ? 77 : 80;
    if (zone() == 3) { lo -= 2; hi -= 3; }
    centre_ = clampi(centre_ + by, lo, hi);
  }

  Phrase freshPhrase(int len) {
    Phrase p; memset(&p, 0, sizeof p);
    p.len = (int8_t)len;
    p.idea = (int8_t)pickIdea();
    p.ending = (int8_t)pickEnding(len, p.idea);
    p.route = (int8_t)pickRoute();
    p.unitBars = (int8_t)(len >= 4 && chance(0.5f) ? 2 : 1);
    p.shape = (int8_t)pickShape();
    walkCentre(irand(9) - 4 + (e_ > 0.65f ? 1 : 0) - (e_ < 0.25f ? 1 : 0));
    p.centre = (int8_t)centre_;
    p.span = (int8_t)(3 + irand(3) + zone());
    p.cell = (int8_t)pickCell(p.idea);
    int z = zone();
    p.colour = (int8_t)(z == 0 ? 0 : z == 1 ? 1 : (chance(0.25f) ? 3 : 2));
    p.motifR = (int8_t)irand(NMOTIF);
    int cands[20], cn = 0;
    for (int i = 0; i < NCONTOURS; i++) if (CONTOURS[i].n == MOTIF_RHY[p.motifR].n) cands[cn++] = i;
    p.motifC = (int8_t)(cn ? cands[irand(cn)] : 0);
    p.strum = (int8_t)clampi((int)(e_ * NSTRUM + frand() - 0.5f), 0, NSTRUM - 1);
    if (!funk() && p.strum > 2) p.strum = 2;
    p.riff = (int8_t)irand(NRIFF);
    p.runUp = (int8_t)irand(2);
    p.dropHit = -1;
    p.lickShift = (int8_t)(2 * irand(3));
    p.lickSeed = (uint8_t)irand(256); p.fillSeed = (uint8_t)irand(256);
    p.feel = (int8_t)(funk() ? (-2 + irand(6) - (int)(6 * e_)) : (14 + irand(14) - (int)(10 * e_)));
    return p;
  }

  // keep a remembered phrase usable at the current fullness
  void fitToZone(Phrase& p) {
    int z = zone();
    if (z == 0 && (p.idea == I_BLOCK || p.idea == I_LICK)) p.idea = I_PAD;
    if (z <= 1 && (p.ending == E_FILL || p.ending == E_RUN || p.ending == E_TREM)) p.ending = E_ANTIC;
    if (ROUTES[p.route].adv > adventure() || locked()) p.route = (int8_t)pickRoute();
    if (!(ROUTES[p.route].styles & (funk() ? RFK : RNS))) p.route = 0;
    int cz = z == 0 ? 0 : z == 1 ? 1 : p.colour;
    p.colour = (int8_t)(cz < 2 && z >= 2 ? 2 : cz);
    if (p.idea == I_REST) { p.len = 2; if (p.ending >= E_FILL) p.ending = E_NONE; }
  }

  void newPhrase(uint32_t si) {
    phStart_ = si;
    int bar = (int)((si - origin_) / 16);
    int lens[3] = {2, 4, 8}, w[3] = {25, 55, 20};
    if (bar % 8 != 0) w[2] = 0;
    if (bar % 4 != 0) w[1] = 0;
    int len = lens[pickWeighted(w, 3)];

    int form = F_NEW;
    if (memN_ > 0) {
      int fw[4] = {40, 30, 15, memN_ >= 3 ? 15 : 0};
      if (lastForm_ == F_TWIST) fw[F_TWIST] = 15;      // not three times the same idea in a row
      form = pickWeighted(fw, 4);
    }
    Phrase p;
    const Phrase& last = mem_[(memHead_ + 7) % 8];
    if (form == F_NEW) p = freshPhrase(len);
    else if (form == F_TWIST) {
      p = last;
      int t = irand(5);
      if (t == 0) p.ending = (int8_t)pickEnding(p.len, p.idea);
      else if (t == 1) { int d = chance(0.5f) ? 3 : -3; walkCentre(d); p.centre = (int8_t)centre_; }
      else if (t == 2) { p.dropHit = (int8_t)(1 + irand(4)); p.lickShift = (int8_t)((p.lickShift + 2) % 6); }
      else if (t == 3) p.route = (int8_t)pickRoute();
      else { p.shape = (int8_t)pickShape(); p.lickSeed++; }
    } else if (form == F_ANSWER) {
      p = last;
      static const int8_t FLIP[NUM_SHAPES] = {C_VALLEY, C_RISE, C_FALL, C_VALLEY, C_ARCH, C_ARCH};
      p.shape = FLIP[p.shape];
      p.ending = (int8_t)pickEnding(p.len, p.idea);
      p.fillSeed = (uint8_t)irand(256);
      p.lickSeed += 3;
      p.motifC = (int8_t)((p.motifC + 1) % NCONTOURS);
      if (CONTOURS[p.motifC].n != MOTIF_RHY[p.motifR].n) p.motifC = last.motifC;
    } else {
      p = mem_[(memHead_ + 8 - 2 - irand(memN_ - 1 > 0 ? memN_ - 1 : 1)) % 8];
      if (chance(0.5f)) p.ending = (int8_t)pickEnding(p.len, p.idea);
    }
    // never more than two phrases in a row on the same idea: then something new
    if (p.idea == lastIdea_ && (ideaRun_ >= 2 || p.idea == I_REST)) { ideaRun_ = 2; p = freshPhrase(len); form = F_NEW; }
    // the remembered length must fit the bar grid
    if (p.len == 8 && bar % 8 != 0) p.len = 4;
    if (p.len == 4 && bar % 4 != 0) p.len = 2;
    if (form != F_NEW && chance(0.3f)) p.len = (int8_t)len;
    fitToZone(p);
    p.feel = (int8_t)(funk() ? (-2 + irand(6) - (int)(6 * e_)) : (14 + irand(14) - (int)(10 * e_)));
    centre_ = p.centre;

    phr_ = p;
    ideaRun_ = p.idea == lastIdea_ ? ideaRun_ + 1 : 1;
    lastForm_ = form; lastIdea_ = p.idea;
    mem_[memHead_] = p; memHead_ = (memHead_ + 1) % 8; if (memN_ < 8) memN_++;
    phLenSteps_ = p.len * 16;
    endStart_ = endStartOf(p);
    buildRoute();
    padMoveAt_ = -1; blockN_ = 0;
    if (log) {
      char b[200];
      snprintf(b, sizeof b, "bar %3d  %-12s %d bars  %-13s end %-12s top %-6s %d+-%d  chords: %s  (full %.2f energy %.2f)",
               (int)(si / 16), FORM_NAME[form], p.len, IDEA_NAME[p.idea], END_NAME[p.ending], SHAPE_NAME[p.shape],
               p.centre, p.span, ROUTES[p.route].name, f_, e_);
      log(b);
    }
  }

  int endStartOf(const Phrase& p) const {
    int L = p.len * 16;
    switch (p.ending) {
      case E_ANTIC: return L - 2;
      case E_SLIDE: return L - 1;
      case E_BREATH: return L - 4 - (p.len >= 4 ? 4 : 0);
      case E_FILL: return L - 12;
      case E_RUN: return L - 8;
      case E_TREM: return L - 16;
      default: return L;
    }
  }

  Chord routeChord(const RStep& s) const {
    Chord h = diatonic(home_, colour());
    if (s.mode == 0) return diatonic(home_ + s.a, colour());
    if (s.mode == 1) { int lv = colour(); if (s.kind == K_DIM && lv > 2) lv = 2; return kindChord(h.root + s.a, s.kind, lv); }
    return kindChord(h.root + s.a, h.kind, colour());
  }

  void buildRoute() {
    const Route& r = ROUTES[phr_.route];
    int L = phr_.len * 16;
    cevN_ = 0;
    if (r.loop == 1) {
      int unit = phr_.unitBars * 16;
      if (unit * r.n > L) unit = L / r.n;
      for (int at = 0, i = 0; at < L && cevN_ < 16; at += unit, i = (i + 1) % r.n) cev_[cevN_++] = {(int16_t)at, routeChord(r.s[i])};
    } else {
      int lens[4];
      if (r.loop == 2) {                     // a short approach chord at the very end
        int last = 8, rest = L - last;
        if (r.n == 2) lens[0] = rest;
        else { lens[0] = rest / 2; lens[1] = rest - rest / 2; }
        lens[r.n - 1] = last;
      }
      else if (r.n == 1) lens[0] = L;
      else if (r.n == 2) { lens[0] = L / 2; lens[1] = L / 2; }
      else if (r.n == 3) { lens[0] = L / 2; lens[1] = L / 4; lens[2] = L / 4; }
      else { for (int i = 0; i < 4; i++) lens[i] = L / 4; }
      int at = 0;
      for (int i = 0; i < r.n; i++) { cev_[cevN_++] = {(int16_t)at, routeChord(r.s[i])}; at += lens[i]; }
    }
    // changes often come early, on the "and" of 4
    float pa = funk() ? 0.25f : 0.35f;
    for (int i = 1; i < cevN_; i++) if (cev_[i].at >= 4 && chance(pa)) cev_[i].at -= 2;
  }

  // ================================================ top line
  float shapeAt(float p) const {
    switch (phr_.shape) {
      case C_ARCH: return -0.6f + 1.6f * sinf(3.14159f * p);
      case C_FALL: return 1.0f - 2.0f * p;
      case C_RISE: return -1.0f + 2.0f * p;
      case C_WAVE: return sinf(6.28318f * p);
      case C_VALLEY: return 0.6f - 1.6f * sinf(3.14159f * p);
      default: return 0;
    }
  }
  float progress(uint32_t si) const { float p = (float)(int)(si - phStart_) / (float)phLenSteps_; return clampf(p, 0, 1); }
  int wantTop(uint32_t si) const {
    if (phr_.shape == C_HOLD && voiceN_ > 0) return voice_[voiceN_ - 1];
    int w = phr_.centre + (int)(shapeAt(progress(si)) * phr_.span + 0.5f);
    return clampi(w, 63, 84);                    // never down in the mud, never shrill
  }

  // ================================================ time and feel
  float swing() const { return funk() ? 0.52f : 0.57f; }
  int feelMs(int layer, uint32_t si) const {
    int f = phr_.feel;
    if (layer == L_LH) f /= 2;
    if (layer == L_LEAD || layer == L_COUNTER) f = f * 2 / 5;
    if (!funk()) { float p = progress(si); f += (int)(10 * p * p); }    // drag a little at the end of a phrase
    if (e_ > 0.7f) f -= (int)((e_ - 0.7f) * 20);                          // push when it is hot
    return f;
  }
  uint32_t tAt(uint32_t si, int layer) {
    float t = (float)stepTime_ + ((int32_t)(si - si_)) * stepMs_;
    if (si & 1) t += (swing() - 0.5f) * 2.0f * stepMs_;
    t += feelMs(layer, si);
    t += (int)irand(7) - 3;
    if (t < stepTime_) t = stepTime_;
    return (uint32_t)t;
  }
  // loudness: energy, the phrase's swell (louder where the top line is high) and the accent
  int vel(int acc, uint32_t si) const {
    int v = 44 + (int)(58 * e_);
    v += (int)(4 * shapeAt(progress(si)));
    if (phr_.ending == E_FILL || phr_.ending == E_RUN || phr_.ending == E_TREM) v += (int)(6 * progress(si));
    if (acc == 2) v += 6 + (int)(14 * e_);
    if (acc == 0) v -= 8 + (int)(24 * e_);
    return v;
  }

  // ================================================ note queue
  void push(uint32_t t, uint8_t note, uint8_t v, uint8_t layer, uint16_t id) {
    if (qn_ >= (int)(sizeof(q_) / sizeof(q_[0]))) { dropped++; return; }
    q_[qn_++] = {t, id, note, v, layer};
    if ((uint32_t)qn_ > maxQueue) maxQueue = qn_;
  }
  void note(uint32_t t, int n, int v, uint32_t lenMs, int layer) {
    if (!init_) { memset(sounding_, 0, sizeof(sounding_)); init_ = true; }
    while (n < 28) n += 12;
    while (n > 96) n -= 12;
    v = clampi(v + irand(7) - 3, 8, 127);
    uint16_t id = nextId_++; if (!nextId_) nextId_ = 1;
    if (lenMs < 30) lenMs = 30;
    push(t, (uint8_t)n, (uint8_t)v, (uint8_t)layer, id);
    push(t + lenMs, (uint8_t)n, 0, (uint8_t)layer, id);
  }
  void send(const Ev& e) {
    if (!init_) { memset(sounding_, 0, sizeof(sounding_)); init_ = true; }
    if (e.vel) {
      if (sounding_[e.note] && out) out(e.note, 0);
      sounding_[e.note] = e.id; soundLayer_[e.note] = e.layer;
      dbgLayer = e.layer;
      if (out) out(e.note, e.vel);
    } else if (sounding_[e.note] == e.id) {
      sounding_[e.note] = 0;
      if (out) out(e.note, 0);
    }
  }
  void killLayer(int layer, uint32_t t) {
    if (!init_) { memset(sounding_, 0, sizeof(sounding_)); init_ = true; }
    for (int i = 0; i < qn_; ) {
      if (q_[i].layer == layer && q_[i].vel && (int32_t)(q_[i].t - t) >= 0) {
        uint16_t id = q_[i].id; q_[i] = q_[--qn_];
        for (int j = 0; j < qn_; j++) if (q_[j].id == id) { q_[j] = q_[--qn_]; break; }
        i = 0; continue;
      }
      i++;
    }
    for (int j = 0; j < qn_; j++) {
      if (q_[j].layer == layer && q_[j].vel == 0 && (int32_t)(q_[j].t - t) > 0) q_[j].t = t;
    }
  }

  // ================================================ voicing
  // The chord shape whose top note is closest to `want`, moving the other notes as little as
  // possible. strictTop >= 0 forces that exact top note (block chords).
  bool voiceChord(const Chord& c, int maxNotes, int want, int8_t* outN, int& outCount, int strictTop = -1) {
    int n = c.n < maxNotes ? c.n : maxNotes;
    int pcs[5];
    for (int i = 0; i < n; i++) pcs[i] = (c.root + c.iv[i]) % 12;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (pcs[j] < pcs[i]) { int t = pcs[i]; pcs[i] = pcs[j]; pcs[j] = t; }
    float best = 1e9f; int8_t bestN[6]; int bestC = 0;
    for (int r = 0; r < n; r++) {
      for (int spread = 0; spread < 2; spread++) {
        if (spread && (n < 4 || funk())) continue;
        int cand[6], prev = -100;
        for (int i = 0; i < n; i++) { int v = pcs[(r + i) % n]; while (v <= prev) v += 12; cand[i] = v; prev = v; }
        if (spread) { int t = cand[n - 2] - 12; for (int i = n - 2; i > 0; i--) cand[i] = cand[i - 1]; cand[0] = t; }
        for (int oct = 3; oct <= 7; oct++) {
          int sh = oct * 12, top = cand[n - 1] + sh;
          if (strictTop >= 0 ? top != strictTop : (top < 60 || top > 84)) continue;
          int8_t cn[6];
          for (int i = 0; i < n; i++) cn[i] = (int8_t)(cand[i] + sh);
          if (cn[0] < 50) continue;
          float s = absi(top - want) * 2.2f;
          if (voiceN_ > 0) {
            float inner = 0;
            for (int i = 0; i < n - 1; i++) { int m = 99; for (int j = 0; j < voiceN_; j++) { int d = absi(cn[i] - voice_[j]); if (d < m) m = d; } inner += m; }
            s += inner * 0.35f;
          }
          int tr = ((top - c.root) % 12 + 12) % 12;
          if (tr == 0) s += 3.0f;                                   // the root on top sounds plain
          for (int i = 0; i + 1 < n; i++) {
            int iv = cn[i + 1] - cn[i];
            if (cn[i] < 57 && iv <= 3) s += 6;                      // muddy low cluster
            if (iv == 1 && i + 1 == n - 1) s += 3;                  // half step at the very top
            if (iv == 1 && funk()) s += 4;
          }
          for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (cn[j] - cn[i] == 13) s += 5;
          s += frand() * 1.0f;
          if (s < best) { best = s; bestC = n; for (int i = 0; i < n; i++) bestN[i] = cn[i]; }
        }
      }
    }
    if (!bestC) return false;
    outCount = bestC;
    for (int i = 0; i < bestC; i++) outN[i] = bestN[i];
    return true;
  }
  int maxNotes() const {
    if (zone() == 0) return 3;
    if (funk()) return zone() >= 2 ? 4 : 3;
    return 4;
  }
  void revoice(uint32_t si) {
    int8_t vn[6]; int cnt;
    if (voiceChord(cur_, maxNotes(), wantTop(si), vn, cnt)) { voiceN_ = cnt; for (int i = 0; i < cnt; i++) voice_[i] = vn[i]; }
  }

  // Strike the current shape. from = first note index (to play only the upper notes).
  void strike(uint32_t t, int v, uint32_t len, int from, int roll) {
    for (int i = from; i < voiceN_; i++) {
      int vv = v;
      if (i == voiceN_ - 1) vv += funk() ? 2 : 7;          // the top note sings
      else if (i > from) vv -= 4;
      note(t + (uint32_t)((i - from) * roll), voice_[i], vv, len, L_COMP);
    }
  }
  void strikeShape(uint32_t t, const int8_t* ns, int n, int v, uint32_t len, int roll) {
    for (int i = 0; i < n; i++) note(t + i * roll, ns[i], v - (i == n - 1 ? 0 : 4), len, L_COMP);
  }
  int rollMs() const {
    if (funk()) return 2;
    if (phr_.idea == I_PAD || phr_.idea == I_REST) return 22 + (int)(30 * (1 - e_));
    return 8 + (int)(10 * (1 - e_));
  }
  float legato() const { return funk() ? (0.62f - 0.25f * e_) : (1.0f - 0.2f * e_); }

  void changeChord(const Chord& c, uint32_t t, bool loud) {
    cur_ = c;
    killLayer(L_COMP, t);
    revoice(si_);
    int L = 8;
    if (phr_.idea == I_PAD || phr_.idea == I_REST) L = 16;
    if (funk()) L = 2;
    strike(t, vel(loud ? 2 : 1, si_), (uint32_t)(L * stepMs_ * legato()) + (funk() ? 0 : 40), 0, rollMs());
    lastStruckSi_ = (int)si_; lastChangeSi_ = (int)si_;
    lhStrike(t);
    barTgtValid_ = false;
    if (zone() == 3) counterMove(t + (uint32_t)(stepMs_ * 2), true);
  }

  // quiet change: the chord is already sounding (it was anticipated)
  void setChordSilently(const Chord& c) { cur_ = c; }

  // ================================================ chords over time
  void routeStep(uint32_t si) {
    if (ovN_ > 0 || surpriseOn_) return;
    int rel = (int)(si - phStart_);
    for (int i = 0; i < cevN_; i++) {
      if (cev_[i].at != rel) continue;
      if (rel == 0 && antDone_) { antDone_ = false; if (cur_.same(cev_[i].c)) { setChordSilently(cev_[i].c); return; } }
      if (rel == 0 && cur_.same(cev_[i].c) && (int)si - lastStruckSi_ < 2) return;
      changeChord(cev_[i].c, tAt(si, L_COMP), rel == 0);
      return;
    }
    if (rel == 0) antDone_ = false;
  }

  void overrideStep(uint32_t si) {
    if (surpriseOn_ && si >= ovEnd_) {           // the surprise chord goes back to the route's chord
      surpriseOn_ = false;
      int rel = (int)(si - phStart_);
      Chord c = cev_[0].c;
      for (int i = 0; i < cevN_; i++) if (cev_[i].at <= rel) c = cev_[i].c;
      changeChord(c, tAt(si, L_COMP), false);
    }
    for (int i = 0; i < ovN_; i++) {
      if (ov_[i].at != si) continue;
      bool last = (i == ovN_ - 1);
      if (last && ovNewPhrase_) {
        ovN_ = 0; ovNewPhrase_ = false;
        origin_ = si; newPhrase(si);
        return;                                  // routeStep strikes the phrase's first chord
      }
      changeChord(ov_[i].c, tAt(si, L_COMP), last);
      if (last) ovN_ = 0;
      return;
    }
  }

  // ================================================ the phrase body
  void bodyStep(uint32_t si) {
    int rel = (int)(si - phStart_);
    if (rel >= endStart_) { endingStep(si, rel); return; }
    if (ovN_ > 0) return;                          // a move pad plays its own chords
    int pos32 = rel & 31, pos16 = rel & 15;
    bool justStruck = (int)si - lastStruckSi_ < 2;
    switch (phr_.idea) {
      case I_PAD: case I_COMP: case I_STAB: {
        const Cell& c = phr_.idea == I_STAB ? STAB_CELLS[phr_.cell] : funk() ? FK_CELLS[phr_.cell] : NS_CELLS[phr_.cell];
        for (int i = 0; i < c.n; i++) {
          if (c.h[i].step != pos32) continue;
          if (rel >= 32 && i == phr_.dropHit) break;              // the twist: one hit left out
          if (justStruck) break;
          if (c.h[i].acc == 2 || pos16 == 0 || pos16 == 8) revoice(si);
          int from = 0;
          uint32_t len = (uint32_t)(c.h[i].len * stepMs_ * legato()) + (funk() ? 0 : 30);
          if (phr_.idea == I_STAB) { from = voiceN_ > 3 ? voiceN_ - 3 : 0; len = (uint32_t)(c.h[i].len * stepMs_ * 0.5f); }
          else if (c.h[i].acc == 0 && (voiceN_ > 3 || funk())) from = voiceN_ - 2;
          if (zone() == 4 && phr_.idea != I_STAB && voiceN_ > 3) from = from < 1 ? 1 : from;   // thinner under the lead
          strike(tAt(si, L_COMP), vel(c.h[i].acc, si), len, from, rollMs());
          lastStruckSi_ = (int)si;
          if (phr_.idea == I_PAD && c.h[i].len >= 12) padMoveAt_ = (int)si + c.h[i].len / 2;
          if (pos16 == 0 && (funk() || (rel & 31) == 0) && (int)si != lastChangeSi_) lhStrike(tAt(si, L_LH));
          break;
        }
        if (phr_.idea == I_PAD && (int)si == padMoveAt_) padTopMove(si);
        break;
      }
      case I_STRUM: {
        const Strum& s = STRUMS[phr_.strum];
        for (int i = 0; i < s.n; i++) {
          if (s.h[i].st != pos16) continue;
          if (justStruck && !s.h[i].up) break;
          if (pos16 == 0) revoice(si);
          strum(tAt(si, L_COMP), s.h[i].up, vel(s.h[i].acc, si), nextStrumGap(s, i));
          if (!s.h[i].up) lastStruckSi_ = (int)si;
          if (pos16 == 0 && (rel & 31) == 0 && (int)si != lastChangeSi_) lhStrike(tAt(si, L_LH));
          break;
        }
        break;
      }
      case I_RIFF: {
        const Cell& r = RIFFS[phr_.riff];
        if (pos32 == 0 && !justStruck) { revoice(si); strike(tAt(si, L_COMP), vel(1, si) - 6, (uint32_t)(stepMs_ * 6 * legato()), 0, rollMs()); lastStruckSi_ = (int)si; }
        for (int i = 0; i < r.n; i++) {
          if (r.h[i].step != pos16) continue;
          if (rel >= 32 && i == phr_.dropHit) break;
          riffHit(si, r.h[i].acc, r.h[i].len);
          break;
        }
        break;
      }
      case I_BLOCK: blockStep(si, rel); break;
      case I_LICK: lickIdeaStep(si, rel); break;
      case I_REST: break;                          // the chord from the change rings, then space
    }
  }

  // In a long pad chord, only the top voice moves to the next note of the top line.
  void padTopMove(uint32_t si) {
    padMoveAt_ = -1;
    if (voiceN_ < 2) return;
    int want = wantTop(si), top = voice_[voiceN_ - 1];
    int best = -1, bs = 99;
    for (int n = want - 3; n <= want + 3; n++) {
      if (n == top || n <= voice_[voiceN_ - 2]) continue;
      if (!cur_.has(n % 12) || !allowed(n)) continue;
      int d = absi(n - want) + absi(n - top) / 2;
      if (d < bs) { bs = d; best = n; }
    }
    if (best < 0 || absi(best - top) > 5) return;
    uint32_t t = tAt(si, L_COMP);
    killNote(top, t);
    voice_[voiceN_ - 1] = (int8_t)best;
    note(t, best, vel(1, si) - 2, (uint32_t)(stepMs_ * 7), L_COMP);
  }
  void killNote(int n, uint32_t t) {
    if (!init_ || n < 0 || n > 127 || !sounding_[n]) return;
    uint16_t id = sounding_[n];
    for (int j = 0; j < qn_; j++) if (q_[j].id == id && q_[j].vel == 0 && (int32_t)(q_[j].t - t) > 0) q_[j].t = t;
  }

  int nextStrumGap(const Strum& s, int i) const {
    int nx = i + 1 < s.n ? s.h[i + 1].st : 16 + s.h[0].st;
    return nx - s.h[i].st;
  }
  // a guitar-like strum: down = low to high over all notes, up = the top notes high to low
  void strum(uint32_t t, bool up, int v, int gapSteps) {
    uint32_t len = (uint32_t)(gapSteps * stepMs_ * (funk() ? 0.55f : 0.95f));
    if (!up) {
      int gap = funk() ? 7 : 11;
      for (int i = 0; i < voiceN_; i++) note(t + i * gap, voice_[i], v - (i == voiceN_ - 1 ? 0 : 3), len, L_COMP);
    } else {
      int from = voiceN_ > 3 ? voiceN_ - 3 : 0;
      int k = 0;
      for (int i = voiceN_ - 1; i >= from; i--, k++) note(t + k * 8, voice_[i], v - 8, len, L_COMP);
    }
  }

  // two-note riff on the chord's 3rd and 7th (or 3rd and 6th), with the blue crush now and then
  void riffHit(uint32_t si, int acc, int lenSteps) {
    int th = cur_.third(), se = cur_.seventh();
    if (th < 0) th = 4;
    if (se < 0) se = 9;
    // pairs of chord notes (lower, upper): 3rd+7th, 7th+3rd, 5th+9th, 3rd+6th; the pair whose
    // upper note is nearest the planned top note wins, so the riff moves with the phrase
    int want = wantTop(si) - 2;
    int pairs[4][2] = {{th, se}, {se, th + 12}, {7, 14}, {th, 9}};
    int a = 0, b = 0, bs = 99;
    for (int k = 0; k < 4; k++) {
      if (k == 2 && !cur_.has((cur_.root + 2) % 12)) continue;
      if (k == 3 && cur_.kind != K_MAJ && cur_.kind != K_DOM) continue;
      int up = nearestPc(cur_.root + pairs[k][1], want);
      int lo = up - (((pairs[k][1] - pairs[k][0]) % 12 + 12) % 12);
      if (lo == up) lo -= 12;
      int d = absi(up - want) + (k == 0 ? 0 : 1);
      if (d < bs) { bs = d; a = lo; b = up; }
    }
    uint32_t t = tAt(si, L_COMP);
    int v = vel(acc, si) - 4;
    uint32_t len = (uint32_t)(lenSteps * stepMs_ * (funk() ? 0.6f : 0.9f));
    bool blue = acc == 2 && (cur_.kind == K_DOM || cur_.kind == K_MAJ || cur_.kind == K_DOM7S9) && th == 4 && chance(0.4f);
    int lo = a < b ? a : b;
    if (blue) { note(t, lo - 1, v - 12, 40, L_COMP); t += 35; }
    note(t, a, v, len, L_COMP);
    note(t + 4, b, v + 3, len, L_COMP);
  }
  static int nearestPc(int pc, int near) {
    pc = ((pc % 12) + 12) % 12;
    int n = near - ((near % 12) + 12) % 12 + pc;
    if (n - near > 6) n -= 12;
    if (near - n > 6) n += 12;
    return n;
  }

  // ------------------------------------------------ block chords: a melody, each note harmonised
  void blockStep(uint32_t si, int rel) {
    int pos16 = rel & 15, bar = rel >> 4;
    int role = bar & 3;                     // motif, answer, motif again, ending; every 4 bars
    const Rhy* R = &MOTIF_RHY[phr_.motifR]; const Contour* C = &CONTOURS[phr_.motifC];
    static const Contour A2[] = {{2, {1, 0}}, {2, {-1, 0}}};
    static const Contour A3[] = {{3, {-1, 1, 0}}, {3, {2, 1, 0}}};
    if (role == 1) { R = &ANSWER_RHY[(phr_.lickSeed + bar) % 3]; C = R->n == 2 ? &A2[bar & 1] : &A3[bar & 1]; }
    if (role == 3) { R = &ENDING_RHY[phr_.lickSeed % 3]; C = nullptr; }
    if (pos16 == 0 && !((int)si - lastStruckSi_ < 2) && (role == 1 || role == 3)) {
      revoice(si);
      strike(tAt(si, L_COMP), vel(1, si) - 10, (uint32_t)(stepMs_ * 8), 0, rollMs());
      lastStruckSi_ = (int)si;
    }
    if (role == 3) return;                  // the answer bar breathes: the chord rings
    for (int i = 0; i < R->n && i < C->n; i++) {
      if (R->st[i] != pos16) continue;
      int shift = role == 2 ? 2 : 0;
      int tgt = target(phr_.centre + 2 + shift, true);
      int p = stepScale(tgt, C->s[i]);
      while (p > 84) p -= 12;
      while (p < 64) p += 12;
      blockChord(si, p, R->ln[i], i == R->n - 1);
      break;
    }
  }
  void blockChord(uint32_t si, int top, int lenSteps, bool landing) {
    uint32_t t = tAt(si, L_COMP);
    uint32_t len = (uint32_t)(lenSteps * stepMs_ * (funk() ? 0.7f : 0.95f));
    int v = vel(landing ? 2 : 1, si);
    int8_t vn[6]; int cnt = 0;
    killLayer(L_COMP, t);
    if (cur_.has(top % 12) && voiceChord(cur_, 4, top, vn, cnt, top)) {
      blockN_ = cnt; for (int i = 0; i < cnt; i++) blockShape_[i] = (int8_t)(vn[i] - top);
      strikeShape(t, vn, cnt, v, len, 6);
    } else if (blockN_ > 0) {                // a passing note: slide the last shape to it
      for (int i = 0; i < blockN_; i++) vn[i] = (int8_t)(top + blockShape_[i]);
      strikeShape(t, vn, blockN_, v - 8, len, 6);
    } else {
      note(t, top, v, len, L_COMP);
    }
    lastStruckSi_ = (int)si;
  }

  // ------------------------------------------------ lick, then the chords answer (2-bar units)
  void lickIdeaStep(uint32_t si, int rel) {
    int w = rel & 31, unit = rel >> 5;
    if (w == 0) {                            // a soft chord under the call
      if (!((int)si - lastStruckSi_ < 2)) {
        revoice(si);
        strike(tAt(si, L_COMP), vel(1, si) - 10, (uint32_t)(stepMs_ * 10), voiceN_ > 3 ? 1 : 0, rollMs());
        lastStruckSi_ = (int)si;
      }
      startLick(si + 2 + phr_.lickShift, phr_.lickSeed + (unit & 1 ? 0 : 0), unit & 1);
    }
    if (w >= 16) {                           // the answer: two or three short chords
      static const int8_t ANS[3][3] = {{18, 22, 26}, {16, 22, -1}, {20, 24, 28}};
      const int8_t* a = ANS[(phr_.lickSeed + unit) % 3];
      for (int i = 0; i < 3; i++) {
        if (a[i] != w) continue;
        if (i == 0) revoice(si);
        int from = voiceN_ > 3 ? voiceN_ - 3 : 0;
        strike(tAt(si, L_COMP), vel(i == 0 ? 2 : 1, si), (uint32_t)(stepMs_ * (funk() ? 1.5f : 3.0f)), from, rollMs());
        lastStruckSi_ = (int)si;
      }
    }
    lickNoteStep(si);
  }

  int pickLick(uint8_t seed) const {
    int c[NLICK], n = 0;
    for (int i = 0; i < NLICK; i++) if (LICKS[i].kinds & (1 << cur_.kind)) c[n++] = i;
    if (!n) return -1;
    return c[seed % n];
  }
  // start a lick at step `at`; variant 1 = the same lick cut short (the answer to itself)
  void startLick(uint32_t at, uint8_t seed, int variant) {
    lickIdx_ = pickLick(seed);
    if (lickIdx_ < 0) return;
    const Lick& L = LICKS[lickIdx_];
    int lc = phr_.centre + 7; if (lc < 74) lc = 74; if (lc > 82) lc = 82;
    int last = L.iv[L.n - 1];
    int base = cur_.root + 12 * 4;
    while (base + last < lc - 3) base += 12;
    while (base + last > lc + 8) base -= 12;
    lickBase_ = base; lickStartSi_ = (int)at; lickN_ = variant ? L.n - (L.n > 3 ? 2 : 1) : L.n;
  }
  void lickNoteStep(uint32_t si) {
    if (lickIdx_ < 0 || lickStartSi_ < 0) return;
    const Lick& L = LICKS[lickIdx_];
    int off = L.n - lickN_;                  // a cut-short lick drops its first notes
    int rel = (int)si - lickStartSi_;
    if (rel < 0) return;
    bool any = false;
    for (int i = off; i < L.n; i++) {
      int st = L.st[i] - L.st[off];
      if (st > rel) any = true;
      if (st != rel) continue;
      uint32_t t = tAt(si, L_LEAD);
      int p = lickBase_ + L.iv[i];
      int v = vel(1, si) + 6;
      if (L.ln[i] == 0) { note(t, p, v - 14, 45, L_LEAD); continue; }
      if (i > off && L.ln[i - 1] == 0 && L.st[i - 1] == L.st[i]) t += 40;
      int ln = L.ln[i];
      if (ln >= 2 && !allowed(p)) p = nearestAllowed(p);
      note(t, p, v + (i == L.n - 1 ? 4 : 0), (uint32_t)(ln * stepMs_ * (funk() ? 0.75f : 0.95f)), L_LEAD);
      lastMel_ = p;
    }
    if (!any && rel > 16) lickStartSi_ = -1;
  }
  int nearestAllowed(int p) const {
    for (int d = 1; d < 4; d++) { if (allowed(p - d) && cur_.has((p - d) % 12)) return p - d; if (allowed(p + d) && cur_.has((p + d) % 12)) return p + d; }
    for (int d = 1; d < 4; d++) { if (allowed(p - d)) return p - d; if (allowed(p + d)) return p + d; }
    return p;
  }

  // ================================================ phrase endings
  void endingStep(uint32_t si, int rel) {
    int L = phLenSteps_;
    Chord home = diatonic(home_, colour());
    switch (phr_.ending) {
      case E_ANTIC:
        if (rel == L - 2) {                    // the next phrase's chord comes early
          if (!cur_.same(home)) changeChord(home, tAt(si, L_COMP), true);
          else { revoice(si); strike(tAt(si, L_COMP), vel(2, si), (uint32_t)(stepMs_ * (funk() ? 2 : 10)), 0, rollMs()); lastStruckSi_ = (int)si; }
          antDone_ = true;
        }
        break;
      case E_SLIDE:
        if (rel == L - 1) {                    // the next chord's shape from a half step below
          int8_t vn[6]; int cnt;
          if (voiceChord(home, maxNotes(), wantTop(si), vn, cnt)) {
            for (int i = 0; i < cnt; i++) vn[i]--;
            killLayer(L_COMP, tAt(si, L_COMP));
            strikeShape(tAt(si, L_COMP), vn, cnt, vel(1, si) - 6, (uint32_t)(stepMs_ * 0.9f), funk() ? 2 : 6);
          }
        }
        break;
      case E_BREATH:
        if (rel == endStart_) killLayer(L_COMP, tAt(si, L_COMP));
        break;
      case E_FILL:
        if (rel == endStart_) {
          killLayer(L_COMP, tAt(si, L_COMP) + (uint32_t)(stepMs_ * 4));
          startLick(si, phr_.fillSeed, 0);
        }
        lickNoteStep(si);
        break;
      case E_RUN: runStep(si, rel); break;
      case E_TREM: tremStep(si, rel); break;
      default: break;
    }
  }

  // a run on the key's pentatonic scale into the next downbeat
  void runStep(uint32_t si, int rel) {
    int L = phLenSteps_, k = rel - endStart_, n = L - endStart_;
    if (k < 0 || k >= n) return;
    static const int8_t MAJP[5] = {0, 2, 4, 7, 9};
    static const int8_t BLU[6] = {0, 3, 5, 6, 7, 10};
    const int8_t* sc = funk() ? BLU : MAJP; int sn = funk() ? 6 : 5;
    int tgt = phr_.centre + 9;               // where the run lands
    int idx = 0, cnt = 0;
    int notes[24];
    for (int p = 55; p <= 96 && cnt < 24; p++) {
      int r = ((p - key_) % 12 + 12) % 12;
      for (int i = 0; i < sn; i++) if (sc[i] == r) { notes[cnt++] = p; break; }
    }
    for (int i = 0; i < cnt; i++) if (notes[i] <= tgt) idx = i;
    int j = phr_.runUp ? idx - (n - k) : idx + (n - k);
    j = clampi(j, 0, cnt - 1);
    int v = vel(1, si) - 4 + k * 2;
    if (k == 0) killLayer(L_COMP, tAt(si, L_COMP) + (uint32_t)(stepMs_ * 2));
    note(tAt(si, L_LEAD), notes[j], v, (uint32_t)(stepMs_ * 0.9f), L_LEAD);
  }

  // octave (or sixth) tremolo on the top note, swelling into the next phrase
  void tremStep(uint32_t si, int rel) {
    int k = rel - endStart_;
    if (k == 0) { revoice(si); strike(tAt(si, L_COMP), vel(1, si) - 8, (uint32_t)(stepMs_ * 16), 0, rollMs()); lastStruckSi_ = (int)si; }
    if (voiceN_ < 2 || k < 2) return;
    int top = voice_[voiceN_ - 1];
    int low = (phr_.lickSeed & 1) ? top - 12 : voice_[voiceN_ - 2];
    int v = vel(0, si) + k * 2;
    uint32_t t = tAt(si, L_COMP);
    int sub = e_ > 0.55f ? 2 : 1;
    for (int s = 0; s < sub; s++) {
      uint32_t ts = t + (uint32_t)(s * stepMs_ / sub);
      note(ts, ((k * sub + s) & 1) ? low : top, v, (uint32_t)(stepMs_ / sub * 0.8f), L_COMP);
    }
  }

  // the fill pad: a lick right now, over whatever is playing
  void fillStep(uint32_t si) {
    if (!fillNow_) return;
    if (si == fillAt_) { killLayer(L_LEAD, tAt(si, L_LEAD)); startLick(si, (uint8_t)irand(256), 0); }
    if (si >= fillAt_) {
      if (phr_.idea != I_LICK && phr_.ending != E_FILL) lickNoteStep(si);
      if (si > fillAt_ + 16) fillNow_ = false;
    }
  }

  // ================================================ left hand: a soft low root (and 7th)
  void lhStrike(uint32_t t) {
    killLayer(L_LH, t);
    int n = 36 + cur_.root; if (n < 38) n += 12;
    int v = 40 + (int)(50 * e_) - (funk() ? 4 : 10);
    if (funk()) {
      note(t, n, v, (uint32_t)(stepMs_ * 1.5f), L_LH);
      if (e_ > 0.5f) note(t, n + 12, v - 8, (uint32_t)(stepMs_ * 1.5f), L_LH);
    } else {
      uint32_t len = (uint32_t)(stepMs_ * 30);
      note(t, n, v, len, L_LH);
      if (zone() >= 1 && cur_.kind != K_DIM) { int s = cur_.seventh(); note(t + 6, n + (s > 0 ? s : 7), v - 8, len, L_LH); }
    }
  }

  // ================================================ melody helpers
  bool allowed(int pc) const {
    pc = ((pc % 12) + 12) % 12;
    for (int i = 0; i < voiceN_; i++) if ((voice_[i] + 1) % 12 == pc) return false;
    if ((cur_.root + 1) % 12 == pc) return false;
    if (cur_.has(pc)) return true;
    static const int8_t NS_SC[] = {0, 2, 4, 7, 9};
    static const int8_t FK_SC[] = {0, 3, 5, 7, 10, 2, 9};
    bool inSc = false;
    const int8_t* sc = funk() ? FK_SC : NS_SC; int n = funk() ? 7 : 5;
    for (int i = 0; i < n; i++) if ((key_ + sc[i]) % 12 == pc) inSc = true;
    if (!inSc) return false;
    int below = (pc + 11) % 12, r = cur_.root;
    if (below == r) return false;
    int th = cur_.third(), se = cur_.seventh();
    if (th >= 0 && (r + th) % 12 == below) return false;
    if (se >= 0 && (r + se) % 12 == below) return false;
    if ((r + 7) % 12 == below && cur_.kind != K_HDIM && cur_.kind != K_DIM) return false;
    return true;
  }
  int stepScale(int n, int steps) const {
    int guard = 0;
    while (steps > 0 && guard++ < 40) { n++; while (!allowed(n) && guard++ < 40) n++; steps--; }
    while (steps < 0 && guard++ < 80) { n--; while (!allowed(n) && guard++ < 80) n--; steps++; }
    return n;
  }
  int target(int centre, bool landing) {
    int best = centre, bs = 1000;
    for (int n = centre - 6; n <= centre + 6; n++) {
      int r = ((n - cur_.root) % 12 + 12) % 12;
      if (!cur_.has(n % 12) || !allowed(n)) continue;
      int pref = (r == 3 || r == 4) ? 0 : (r == 2 || r == 7) ? 1 : (r == 10 || r == 11 || r == 9) ? 2 : (r == 0 ? (landing ? 1 : 3) : 3);
      if (cur_.kind == K_DIM || r == 6 || r == 8 || r == 1) pref += 2;
      int s = absi(n - centre) * 2 + pref * 3 + irand(3);
      if (s < bs) { bs = s; best = n; }
    }
    return best;
  }

  // ================================================ counter-melody (zone 3): a slow line that
  // moves against the top line of the chords
  void counterMove(uint32_t t, bool change) {
    int prev = counterNote_ ? counterNote_ : 79;
    int against = 79 - (int)(shapeAt(progress(si_)) * 4);
    int best = prev, bs = 1000;
    int th = cur_.third(), se = cur_.seventh();
    for (int n = prev - 5; n <= prev + 5; n++) {
      int r = ((n - cur_.root) % 12 + 12) % 12;
      bool good = (r == th) || (r == se) || ((r == 2 || r == 9) && cur_.has((cur_.root + r) % 12));
      if (!good || !allowed(n)) continue;
      int s = absi(n - prev) + absi(n - against) * 2 + irand(3);
      if (n == prev) s += change ? 1 : 4 + counterSame_ * 4;
      if (n < 72 || n > 87) s += 20;
      if (s < bs) { bs = s; best = n; }
    }
    if (best == prev && counterNote_ && !change) return;
    killLayer(L_COUNTER, t);
    int d = best - prev;
    if (counterNote_ && absi(d) >= 3 && chance(0.5f)) {     // a passing note on the way
      int pass = stepScale(prev, d > 0 ? 1 : -1);
      if (pass != best) { uint32_t two = (uint32_t)(stepMs_ * 2); note(t, pass, vel(1, si_) - 10, two, L_COUNTER); t += two; }
    }
    counterSame_ = best == counterNote_ ? counterSame_ + 1 : 0;
    counterNote_ = best;
    note(t, best, vel(1, si_) - 4, (uint32_t)(stepMs_ * 24), L_COUNTER);
  }
  void counterStep(uint32_t si) {
    if (zone() != 3) { if (counterNote_) { killLayer(L_COUNTER, tAt(si, L_COUNTER)); counterNote_ = 0; } return; }
    if ((int)si - lastChangeSi_ < 4) return;
    int pos = si & 15;
    if (pos == 0 && (counterNote_ == 0 || chance(0.6f))) counterMove(tAt(si, L_COUNTER), counterNote_ == 0);
    else if (pos == 8 && chance(0.35f + 0.3f * e_)) counterMove(tAt(si, L_COUNTER), false);
  }

  // ================================================ lead melody (zone 4)
  void leadStep(uint32_t si) {
    if (zone() != 4 || phr_.idea == I_LICK || phr_.idea == I_BLOCK) return;
    int rel = (int)(si - phStart_);
    if (rel >= endStart_ && phr_.ending >= E_FILL) return;
    int pos = rel & 15, bar = rel >> 4;
    if (pos == 0) planLeadBar(bar);
    if (!barR_ || !barC_) return;
    for (int i = 0; i < barR_->n && i < barC_->n; i++) {
      if (barR_->st[i] != pos) continue;
      if (!barTgtValid_) { barTgt_ = target(barCentre_, true); barTgtValid_ = true; }
      int p = stepScale(barTgt_, barC_->s[i]);
      while (p < 70) p += 12;
      while (p > 86) p -= 12;
      bool landing = i == barR_->n - 1;
      uint32_t t = tAt(si, L_LEAD);
      int v = vel(1, si) + 8 + (landing ? 5 : 0);
      if (landing && barR_->ln[i] >= 4 && chance(0.4f)) {   // grace from below; the blue crush on a major 3rd
        int g = p - 1;
        if (!cur_.has(g % 12)) { note(t, g, v - 14, 45, L_LEAD); t += 40; }
      }
      note(t, p, v, (uint32_t)(barR_->ln[i] * stepMs_ * (funk() ? 0.7f : 0.95f)), L_LEAD);
      lastMel_ = p;
    }
  }
  void planLeadBar(int bar) {
    barR_ = nullptr; barC_ = nullptr; barTgtValid_ = false;
    int role = bar & 3;
    int lc = phr_.centre + 7; if (lc > 82) lc = 82; if (lc < 74) lc = 74;
    if (role == 0 || role == 2) {
      barR_ = &MOTIF_RHY[phr_.motifR]; barC_ = &CONTOURS[phr_.motifC];
      barCentre_ = lc + (role == 2 ? 3 : 0);
    } else if (role == 1) {
      if (chance(0.45f)) return;              // breathe
      barR_ = &ANSWER_RHY[irand(3)];
      static const Contour A2[] = {{2, {1, 0}}, {2, {-1, 0}}};
      static const Contour A3[] = {{3, {-1, 1, 0}}, {3, {2, 1, 0}}};
      barC_ = barR_->n == 2 ? &A2[irand(2)] : &A3[irand(2)];
      barCentre_ = lc - 1;
    } else {
      if (chance(0.3f)) return;
      barR_ = &ENDING_RHY[irand(3)];
      int c[20], cn = 0;
      for (int i = 0; i < NCONTOURS; i++) if (CONTOURS[i].n == barR_->n && CONTOURS[i].s[0] > 0) c[cn++] = i;
      barC_ = cn ? &CONTOURS[c[irand(cn)]] : nullptr;
      if (!barC_) barR_ = nullptr;
      barCentre_ = lc - 2;
    }
  }

  // ================================================ move pads
  Chord surpriseChord() const {
    int d = cur_.degree < 0 ? 0 : cur_.degree;
    int lv = colour();
    if (funk()) return kindChord(cur_.root + 10, K_DOM, lv);
    switch (d) {
      case 3: case 1: return kindChord(key_ + 5, K_MIN, lv);
      case 4: return kindChord(key_ + 10, K_DOM, lv);
      case 6: return kindChord(key_ + 4, K_DOM7S9, lv);
      case 2: return kindChord(key_ + 3, K_MAJ, lv);
      default: return kindChord(key_ + 8, K_MAJ, lv);
    }
  }
  void startSurprise(uint32_t now) {
    changeChord(surpriseChord(), now, true);
    surpriseOn_ = true;
    uint32_t end = ((si_ | 15) + 1) + 16;        // two beats to a bar and a bit, back on a bar line
    int rel = (int)(si_ - phStart_);
    for (int i = 0; i < cevN_; i++) if (cev_[i].at > rel) { uint32_t a = phStart_ + cev_[i].at; if (a < end) end = a; break; }
    ovEnd_ = end;
  }
  // chords placed so the last one lands on a bar line
  void schedule(const Chord* cs, int n, const Chord& landing, uint32_t now, int spacing, bool newPhraseAtLanding) {
    uint32_t land = (si_ | 15) + 1;
    while (land < si_ + (uint32_t)(n * spacing / 2 + 4)) land += 16;
    ovN_ = 0; surpriseOn_ = false;
    changeChord(cs[0], now, true);
    for (int i = 1; i < n; i++) {
      uint32_t at = land - (uint32_t)((n - i) * spacing);
      if (at <= si_) continue;
      ov_[ovN_++] = {at, cs[i]};
    }
    ov_[ovN_++] = {land, landing};
    ovNewPhrase_ = newPhraseAtLanding;
  }
  void startTurnaround(uint32_t now) {
    Chord cs[4]; int n = 0, lv = colour();
    Chord home = diatonic(home_, lv);
    int hr = home.root;
    if (funk()) {
      if (zone() >= 2) { cs[n++] = kindChord(hr + 2, K_MIN, lv); cs[n++] = kindChord(hr + 1, K_DOM, lv); }
      else { cs[n++] = kindChord(hr + 8, K_DOM, lv); cs[n++] = kindChord(hr + 7, K_DOM, lv); }
      schedule(cs, n, home, now, 8, true);
    } else if (zone() >= 2) {
      cs[n++] = kindChord(hr + 4, K_MIN, lv);
      cs[n++] = kindChord(hr + 9, K_DOM7S9, lv);
      cs[n++] = kindChord(hr + 2, K_MIN, lv);
      cs[n++] = zone() >= 3 ? kindChord(hr + 1, K_MAJ, 3) : kindChord(hr + 7, K_DOM, lv);
      schedule(cs, n, home, now, 4, true);
    } else {
      cs[n++] = kindChord(hr + 2, K_MIN, lv); cs[n++] = kindChord(hr + 7, K_DOM, lv);
      schedule(cs, n, home, now, 8, true);
    }
  }
  void startWalkUp(uint32_t now) {
    static const int8_t TARGET[7] = {3, 4, 5, 4, 0, 1, 2};
    int d = cur_.degree < 0 ? home_ : cur_.degree;
    int tg = TARGET[d], lv = colour();
    Chord target = diatonic(tg, lv);
    Chord cs[6]; int n = 0;
    if (funk()) {
      cs[n++] = kindChord(target.root + 10, K_DOM, lv);
      cs[n++] = kindChord(target.root + 11, K_DOM, lv);
      schedule(cs, n, target, now, 2, false);
      return;
    }
    int x = d;
    while (n < 5) {
      int nx = (x + 1) % 7;
      int r1 = (key_ + MAJOR[x]) % 12, r2 = (key_ + MAJOR[nx]) % 12;
      if (nx == tg) { if (((r2 - r1 + 12) % 12) == 2 && zone() >= 2) cs[n++] = kindChord(r2 + 11, K_DIM, 1); break; }
      cs[n++] = diatonic(nx, lv);
      x = nx;
      if (zone() >= 2) {
        int nn = (x + 1) % 7;
        int a = (key_ + MAJOR[x]) % 12, b = (key_ + MAJOR[nn]) % 12;
        if (((b - a + 12) % 12) == 2 && n < 5) cs[n++] = kindChord(b + 11, K_DIM, 1);
        if (nn == tg) break;
      }
    }
    if (n == 0) cs[n++] = kindChord(target.root + 11, K_DIM, 1);
    schedule(cs, n, target, now, n >= 3 ? 2 : 4, false);
  }
};

}  // namespace jam3
