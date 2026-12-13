// jam2.h - jam mode v2: a keys player (piano / Rhodes) that comps on the chord you choose.
//
// Pads (0-based):  0..6 = the 7 chords of the key, 7 = settings (hold + knob/slider, handled outside),
//                  8 = surprise chord, 9 = turnaround, 10 = walk-up, 11 = fill.
// Knob   = fullness: plain chords -> richer colours -> small moves, ornaments, fills
//          -> counter-melody -> lead melody.
// Slider = energy: soft, even, long, laid back -> loud, accented, short, busy, pushing.
//
// Header-only, no heap, no STL: the same file is meant to run on the ESP32 later.
#pragma once
#include <stdint.h>
#include <string.h>

namespace jam2 {

typedef void (*OutFn)(uint8_t note, uint8_t vel);   // vel 0 = note-off

enum { NEOSOUL = 0, GOSPEL, SOUL, BLUES, JAZZ, FUNK, NUM_STYLES };
enum { PAD_SETTINGS = 7, PAD_SURPRISE = 8, PAD_TURN = 9, PAD_WALK = 10, PAD_FILL = 11 };
enum { L_COMP = 0, L_LH, L_COUNTER, L_LEAD, NUM_LAYERS };

static const int8_t MAJOR[7] = {0, 2, 4, 5, 7, 9, 11};

// ---------------------------------------------------------------- chord colours
// Upper tones in semitones above the root, most important first (3rd, 7th, then colour).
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

// Diatonic chords per style: 7 degrees x 4 levels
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
// Chord kind of each degree (for moves that need "the chord on degree x")
static const int8_t NS_KIND[7] = {K_MAJ, K_MIN, K_MIN, K_MAJ, K_DOM, K_MIN, K_HDIM};
static const int8_t FK_KIND[7] = {K_DOM, K_MIN, K_MIN, K_DOM, K_DOM, K_MIN, K_HDIM};

struct Chord {
  int8_t root;     // absolute pitch class
  int8_t n;
  int8_t iv[5];    // upper tones above root
  int8_t degree;   // 0..6 if diatonic, -1 if borrowed / passing
  int8_t kind;
  bool has(int pc) const {   // pc absolute
    int r = ((pc - root) % 12 + 12) % 12;
    if (r == 0) return true;
    for (int i = 0; i < n; i++) if (iv[i] % 12 == r) return true;
    return false;
  }
  int third() const { for (int i = 0; i < n; i++) if (iv[i] == 3 || iv[i] == 4 || iv[i] == 5) return iv[i]; return -1; }
  int seventh() const { for (int i = 0; i < n; i++) if (iv[i] == 9 && kind == K_DIM) return 9; for (int i = 0; i < n; i++) if (iv[i] == 10 || iv[i] == 11) return iv[i]; return -1; }
};

// ---------------------------------------------------------------- comp rhythm cells
// One cell = 2 bars of 16ths. Hit: step, length in steps, accent (0 ghost, 1 normal, 2 accent).
struct Hit { int8_t step, len, acc; };
struct Cell { int8_t n; Hit h[16]; };

static const Cell NS_CELLS[] = {   // sparse -> busy
  {2, {{0, 26, 2}, {26, 6, 0}}},
  {3, {{0, 14, 2}, {14, 12, 1}, {26, 6, 0}}},
  {5, {{0, 6, 2}, {6, 8, 1}, {14, 8, 1}, {22, 4, 0}, {26, 6, 1}}},
  {8, {{0, 4, 2}, {6, 4, 1}, {10, 2, 0}, {14, 6, 1}, {20, 2, 0}, {22, 4, 1}, {27, 2, 0}, {29, 3, 1}}},
  {12, {{0, 3, 2}, {3, 2, 0}, {6, 2, 1}, {8, 2, 0}, {10, 3, 1}, {14, 2, 1}, {16, 2, 0}, {19, 3, 1}, {22, 2, 1}, {24, 2, 0}, {26, 3, 1}, {30, 2, 1}}},
};
static const Cell FK_CELLS[] = {
  {4, {{0, 2, 2}, {10, 2, 1}, {16, 2, 2}, {26, 2, 1}}},
  {6, {{0, 2, 2}, {6, 1, 1}, {10, 2, 1}, {16, 2, 2}, {22, 1, 1}, {26, 2, 1}}},
  {10, {{0, 1, 2}, {3, 1, 0}, {6, 1, 1}, {10, 1, 1}, {12, 1, 0}, {14, 2, 1}, {16, 1, 2}, {19, 1, 0}, {22, 1, 1}, {27, 1, 1}}},
  {14, {{0, 1, 2}, {3, 1, 0}, {4, 1, 1}, {7, 1, 0}, {10, 1, 1}, {12, 1, 0}, {14, 1, 1}, {16, 1, 2}, {19, 1, 0}, {20, 1, 1}, {22, 1, 1}, {26, 1, 0}, {27, 1, 1}, {30, 1, 0}}},
  {16, {{0, 1, 2}, {2, 1, 0}, {3, 1, 1}, {6, 1, 1}, {7, 1, 0}, {8, 1, 0}, {10, 1, 2}, {11, 1, 0}, {13, 1, 1}, {14, 1, 0}, {16, 1, 2}, {18, 1, 0}, {19, 1, 1}, {22, 1, 1}, {26, 1, 2}, {29, 1, 1}}},
};

// ---------------------------------------------------------------- melody material
// Motif rhythms within one bar: up to 6 notes (step, len). Contours end on the target (0),
// counted in scale steps.
struct Rhy { int8_t n; int8_t st[6]; int8_t ln[6]; };
static const Rhy MOTIF_RHY[] = {
  {3, {2, 4, 6}, {2, 2, 6}},
  {4, {0, 2, 3, 4}, {2, 1, 1, 6}},
  {3, {8, 10, 12}, {2, 2, 4}},
  {4, {6, 8, 9, 10}, {2, 1, 1, 6}},
  {5, {2, 3, 4, 6, 8}, {1, 1, 2, 2, 8}},
  {3, {4, 7, 10}, {3, 3, 6}},
  {4, {2, 4, 6, 8}, {2, 2, 2, 8}},
};
static const Rhy ANSWER_RHY[] = {
  {2, {6, 8}, {2, 8}},
  {2, {10, 12}, {2, 4}},
  {3, {4, 6, 8}, {2, 2, 6}},
};
static const Rhy ENDING_RHY[] = {
  {4, {0, 2, 4, 8}, {2, 2, 4, 8}},
  {3, {2, 4, 8}, {2, 4, 8}},
  {5, {0, 2, 3, 4, 6}, {2, 1, 1, 2, 10}},
};
struct Contour { int8_t n; int8_t s[6]; };
static const Contour CONTOURS[] = {   // grouped by length
  {2, {1, 0}}, {2, {-1, 0}}, {2, {2, 0}},
  {3, {2, 1, 0}}, {3, {-1, 1, 0}}, {3, {1, 2, 0}}, {3, {-2, -1, 0}}, {3, {0, 1, 0}},
  {4, {3, 2, 1, 0}}, {4, {-1, 0, 2, 0}}, {4, {1, 0, -1, 0}}, {4, {2, 3, 1, 0}}, {4, {-2, -1, 1, 0}},
  {5, {4, 3, 2, 1, 0}}, {5, {0, 1, 2, 1, 0}}, {5, {2, 1, -1, 1, 0}}, {5, {-1, 0, 1, 2, 0}},
};

// Licks for the fill pad (one bar, 16ths): contour + rhythm
static const Rhy FILL_RHY[] = {
  {6, {0, 1, 2, 3, 4, 6}, {1, 1, 1, 1, 2, 10}},
  {6, {2, 3, 4, 5, 6, 8}, {1, 1, 1, 1, 2, 8}},
  {5, {0, 2, 3, 4, 6}, {2, 1, 1, 2, 10}},
};
static const Contour FILL_CONT[] = {
  {6, {5, 4, 3, 2, 1, 0}},      // run down to the target
  {6, {-3, -2, -1, 1, 2, 0}},   // up and around
  {5, {4, 2, 3, 1, 0}},         // falling in steps of two
  {6, {2, 1, 0, 1, 2, 0}},      // turn
};

// ---------------------------------------------------------------- engine
class Engine {
public:
  OutFn out = nullptr;

  void setKey(int k) { key_ = ((k % 12) + 12) % 12; }
  void setStyle(int s) { style_ = (s == FUNK) ? FUNK : NEOSOUL; }   // only two styles built so far
  void setControls(uint8_t full127, uint8_t energy127) { full_ = full127 / 127.0f; energy_ = energy127 / 127.0f; }
  void seed(uint32_t s) { rng_ = s ? s : 1; }
  bool isPlaying() const { return playing_; }

  // A pad was pressed (0..11). Takes effect at once.
  void pressPad(uint8_t pad, uint32_t now) {
    if (pad < 7 || pad == PAD_SURPRISE) {
      heldMask_ |= (1u << pad);
      moveN_ = 0;                              // a chord press cancels a running move
      Chord c = (pad < 7) ? diatonic(pad) : surprise();
      if (!playing_) { cur_.root = (int8_t)key_; cur_.degree = 0; voiceN_ = 0; planPhrase(); pickCell(); planBar(); counterNote_ = 0; }
      changeChord(c, now, true);
      playing_ = true;
      return;
    }
    if (!playing_) return;                     // moves need a chord to start from
    if (pad == PAD_TURN) startTurnaround(now);
    else if (pad == PAD_WALK) startWalkUp(now);
    else if (pad == PAD_FILL) startFill(now);
  }

  void releasePad(uint8_t pad, uint32_t now) {
    if (pad < 7 || pad == PAD_SURPRISE) heldMask_ &= ~(1u << pad);
    if (heldMask_ == 0 && moveN_ == 0 && stopOnRelease) stop(now);
  }
  bool stopOnRelease = true;

  void stop(uint32_t now) {
    playing_ = false;
    for (int l = 0; l < NUM_LAYERS; l++) killLayer(l, now + 250);   // let the last chord ring a moment
    moveN_ = 0; fillActiveUntil_ = 0;
  }

  // Called once per 16th note. stepIndex counts 16ths from the song start (bar = stepIndex / 16).
  void step(uint32_t si, uint32_t now, float stepMs) {
    si_ = si; stepMs_ = stepMs; stepTime_ = now;
    if (!playing_) return;
    int pos = si & 15, pos32 = si & 31;

    // moves: scheduled chords
    for (int i = 0; i < moveN_; i++) {
      if (move_[i].at == si) {
        bool last = (i == moveN_ - 1);
        changeChord(move_[i].c, tAt(si, L_COMP), false);
        if (last) moveN_ = 0;
        break;
      }
    }

    if ((si & 31) == 0) pickCell();
    if ((si & 63) == 0) planPhrase();
    if (pos == 0) planBar();

    compStep(si, pos32);
    lhStep(si, pos);
    counterStep(si, pos);
    melodyStep(si);
  }

  // Sends notes whose time has come. Call often (every ms or so).
  void service(uint32_t now) {
    for (int i = 0; i < qn_; ) {
      if ((int32_t)(now - q_[i].t) >= 0) {
        Ev e = q_[i];
        q_[i] = q_[--qn_];
        send(e);
      } else i++;
    }
  }

  // stats for tests
  uint32_t dropped = 0, maxQueue = 0;
  uint8_t dbgLayer = 0;   // layer of the note being sent (for tests)
  Chord current() const { return cur_; }

private:
  struct Ev { uint32_t t; uint16_t id; uint8_t note, vel, layer; };
  struct MoveStep { uint32_t at; Chord c; };

  int key_ = 0, style_ = NEOSOUL;
  float full_ = 0.3f, energy_ = 0.4f;
  uint32_t rng_ = 12345;
  bool playing_ = false;
  uint32_t heldMask_ = 0;
  uint32_t si_ = 0, stepTime_ = 0;
  float stepMs_ = 125;

  Chord cur_ = {0, 0, {0}, 0, 0};
  int8_t voice_[6]; int voiceN_ = 0;           // current right-hand voicing (MIDI notes)
  int lastStruckSi_ = -100;
  int forceAt_ = -1, skipAt_ = -1;                           // force a comp hit at this step (after a small move)
  bool susNext_ = false;

  int cellIdx_ = 0, dropHit_ = -1; bool addAnt_ = false;

  MoveStep move_[6]; int moveN_ = 0;

  // melody
  int motifRhy_ = 0, motifCont_ = 0, center_ = 79;
  int barRole_ = 0;          // 0 motif, 1 answer/rest, 2 motif again, 3 ending
  int barRhy_ = -1; const Rhy* barR_ = nullptr; const Contour* barC_ = nullptr;
  int barShift_ = 0, barCenter_ = 79; bool barIsLead_ = false;
  uint32_t fillActiveUntil_ = 0;   // step index
  const Rhy* fillR_ = nullptr; const Contour* fillC_ = nullptr; uint32_t fillStart_ = 0; int fillCenter_ = 79;
  int counterNote_ = 0;
  int barTgt_ = 0, fillTgt_ = 0; bool barTgtValid_ = false, fillTgtValid_ = false;
  int lastMel_ = 0;

  Ev q_[160]; int qn_ = 0;
  uint16_t nextId_ = 1;
  uint16_t sounding_[128];   // id of the note currently on, 0 = off
  uint8_t soundLayer_[128];
  bool init_ = false;

  // ------------------------------------------------ helpers
  uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
  float frand() { return (rnd() & 0xFFFF) / 65536.0f; }
  int irand(int n) { return n > 0 ? (int)(rnd() % (uint32_t)n) : 0; }
  bool chance(float p) { return frand() < p; }
  static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
  bool funk() const { return style_ == FUNK; }

  int level() const { return full_ < 0.18f ? 0 : full_ < 0.42f ? 1 : full_ < 0.8f ? 2 : 3; }

  Chord makeChord(int rootPc, const Col& col, int degree, int kind) const {
    Chord c; c.root = (int8_t)(((rootPc % 12) + 12) % 12); c.n = col.n; c.degree = (int8_t)degree; c.kind = (int8_t)kind;
    for (int i = 0; i < 5; i++) c.iv[i] = i < col.n ? col.iv[i] : 0;
    return c;
  }
  Chord diatonic(int d, int lv = -1) const {
    d = ((d % 7) + 7) % 7;
    if (lv < 0) lv = level();
    const Col& col = funk() ? FK_DIA[d][lv] : NS_DIA[d][lv];
    return makeChord(key_ + MAJOR[d], col, d, funk() ? FK_KIND[d] : NS_KIND[d]);
  }
  Chord kindChord(int rootPc, int kind, int lv = -1) const {
    if (lv < 0) lv = level();
    return makeChord(rootPc, KIND_COL[kind][lv], -1, kind);
  }

  // The bittersweet chord borrowed from the minor key, chosen to fit where you are
  Chord surprise() const {
    int d = cur_.degree < 0 ? 0 : cur_.degree;
    if (funk()) return kindChord(cur_.root + 10, K_DOM);              // same chord a whole step down (C9 -> Bb9)
    switch (d) {
      case 3: case 1: return kindChord(key_ + 5, K_MIN);            // iv minor (Fm9 in C)
      case 4: return kindChord(key_ + 10, K_DOM);                   // bVII9 (backdoor)
      case 6: return kindChord(key_ + 4, K_DOM7S9);                 // III7#9 -> leads to vi
      case 2: return kindChord(key_ + 3, K_MAJ);                    // bIIImaj9
      default: return kindChord(key_ + 8, K_MAJ);                   // bVImaj9
    }
  }

  // ------------------------------------------------ time and feel
  float swing() const { return funk() ? 0.52f : 0.57f; }
  int laidBack(int layer) const {
    if (funk()) return layer == L_LEAD ? 0 : (int)(2 - 6 * energy_);
    if (layer == L_COMP) return (int)(24 - 12 * energy_);
    if (layer == L_LH) return (int)(12 - 6 * energy_);
    return (int)(10 - 4 * energy_);
  }
  // Time of step si for a layer, with swing, laid-back feel and a little human wobble
  uint32_t tAt(uint32_t si, int layer) {
    float t = (float)stepTime_ + ((int32_t)(si - si_)) * stepMs_;
    if (si & 1) t += (swing() - 0.5f) * 2.0f * stepMs_;
    t += laidBack(layer);
    t += (int)irand(7) - 3;
    if (t < stepTime_) t = stepTime_;
    return (uint32_t)t;
  }
  int baseVel() const { return 46 + (int)(56 * energy_); }
  int accVel(int acc) const {
    int v = baseVel();
    if (acc == 2) v += 6 + (int)(14 * energy_);
    if (acc == 0) v -= 8 + (int)(26 * energy_);
    return v;
  }

  // ------------------------------------------------ note queue
  void push(uint32_t t, uint8_t note, uint8_t vel, uint8_t layer, uint16_t id) {
    if (qn_ >= (int)(sizeof(q_) / sizeof(q_[0]))) { dropped++; return; }
    q_[qn_++] = {t, id, note, vel, layer};
    if ((uint32_t)qn_ > maxQueue) maxQueue = qn_;
  }
  void note(uint32_t t, int n, int vel, uint32_t lenMs, int layer) {
    if (!init_) { memset(sounding_, 0, sizeof(sounding_)); init_ = true; }
    while (n < 24) n += 12;
    while (n > 100) n -= 12;
    vel = clampi(vel + irand(7) - 3, 8, 127);
    uint16_t id = nextId_++; if (!nextId_) nextId_ = 1;
    if (lenMs < 30) lenMs = 30;
    push(t, (uint8_t)n, (uint8_t)vel, (uint8_t)layer, id);
    push(t + lenMs, (uint8_t)n, 0, (uint8_t)layer, id);
  }
  void send(const Ev& e) {
    if (!init_) { memset(sounding_, 0, sizeof(sounding_)); init_ = true; }
    if (e.vel) {
      if (sounding_[e.note] && out) out(e.note, 0);          // re-strike: release first
      sounding_[e.note] = e.id; soundLayer_[e.note] = e.layer;
      dbgLayer = e.layer;
      if (out) out(e.note, e.vel);
    } else if (sounding_[e.note] == e.id) {
      sounding_[e.note] = 0;
      if (out) out(e.note, 0);
    }
  }
  // Silence a layer: cancel what has not started, end what is sounding at time t
  void killLayer(int layer, uint32_t t) {
    if (!init_) { memset(sounding_, 0, sizeof(sounding_)); init_ = true; }
    for (int i = 0; i < qn_; ) {
      if (q_[i].layer == layer && q_[i].vel) {      // a note not started yet: drop it and its off
        uint16_t id = q_[i].id; q_[i] = q_[--qn_];
        for (int j = 0; j < qn_; j++) if (q_[j].id == id) { q_[j] = q_[--qn_]; break; }
        i = 0; continue;
      }
      i++;
    }
    for (int n = 0; n < 128; n++) {
      if (sounding_[n] && soundLayer_[n] == layer) {
        uint16_t id = sounding_[n];
        for (int j = 0; j < qn_; j++) if (q_[j].id == id && q_[j].vel == 0) { if ((int32_t)(q_[j].t - t) > 0) q_[j].t = t; }
      }
    }
  }

  // ------------------------------------------------ voicing
  // Pick the right-hand shape for chord c: top note inside the style's window, moving as
  // little as possible from the last shape.
  void voiceChord(const Chord& c, int maxNotes, int8_t* outN, int& outCount) {
    int topLo, topHi, centre;
    bool melody = full_ >= 0.6f;
    if (funk()) { topLo = 63; topHi = 75; centre = 71; }
    else if (melody) { topLo = 63; topHi = 74; centre = 69; }
    else { topLo = 65; topHi = 77; centre = 72; }
    int n = c.n < maxNotes ? c.n : maxNotes;
    int pcs[5];
    for (int i = 0; i < n; i++) pcs[i] = (c.root + c.iv[i]) % 12;
    // sort pitch classes
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (pcs[j] < pcs[i]) { int t = pcs[i]; pcs[i] = pcs[j]; pcs[j] = t; }
    float best = 1e9f; int8_t bestN[6]; int bestC = 0;
    for (int r = 0; r < n; r++) {
      for (int spread = 0; spread < 2; spread++) {
        if (spread && (n < 4 || funk())) continue;
        int cand[6];
        int prev = -100;
        for (int i = 0; i < n; i++) {
          int pc = pcs[(r + i) % n];
          int v = pc; while (v <= prev) v += 12;
          cand[i] = v; prev = v;
        }
        if (spread) {                               // drop 2: second from top goes down an octave
          int t = cand[n - 2] - 12;
          for (int i = n - 2; i > 0; i--) cand[i] = cand[i - 1];
          cand[0] = t;
        }
        for (int oct = 2; oct <= 7; oct++) {
          int shift = oct * 12;
          int top = cand[n - 1] + shift;
          if (top < topLo || top > topHi) continue;
          float s = 0;
          int8_t cn[6];
          for (int i = 0; i < n; i++) cn[i] = (int8_t)(cand[i] + shift);
          if (voiceN_ > 0) {
            for (int i = 0; i < n; i++) { int m = 99; for (int j = 0; j < voiceN_; j++) { int d = cn[i] - voice_[j]; if (d < 0) d = -d; if (d < m) m = d; } s += m; }
            for (int j = 0; j < voiceN_; j++) { int m = 99; for (int i = 0; i < n; i++) { int d = cn[i] - voice_[j]; if (d < 0) d = -d; if (d < m) m = d; } s += 0.5f * m; }
            int tj = cn[n - 1] - voice_[voiceN_ - 1]; if (tj < 0) tj = -tj;
            if (tj > 4) s += (tj - 4) * 1.5f;
          }
          int dc = cn[n - 1] - centre; if (dc < 0) dc = -dc;
          s += dc * 0.35f;
          for (int i = 0; i + 1 < n; i++) {
            int iv = cn[i + 1] - cn[i];
            if (cn[i] < 57 && iv <= 3) s += 6;            // muddy low cluster
            if (iv == 1 && i + 1 == n - 1) s += 3;        // half step at the very top sounds harsh
            if (iv == 1 && funk()) s += 4;                // funk shapes stay open and clear
          }
          for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (cn[j] - cn[i] == 13) s += 5;  // minor 9ths
          if (cn[0] < 52) s += 8;
          s += frand() * 1.2f;
          if (s < best) { best = s; bestC = n; for (int i = 0; i < n; i++) bestN[i] = cn[i]; }
        }
      }
    }
    outCount = bestC;
    for (int i = 0; i < bestC; i++) outN[i] = bestN[i];
  }

  int maxNotes() const {
    if (funk()) return level() >= 2 ? 4 : 3;
    return level() == 0 ? 3 : 4;
  }

  // Play the current right-hand shape
  void strike(uint32_t t, int acc, float lenSteps, bool partial) {
    if (voiceN_ == 0) return;
    int vel = accVel(acc);
    if (melodyBusy()) vel -= 6;
    float legato = funk() ? (0.62f - 0.25f * energy_) : (1.0f - 0.22f * energy_);
    uint32_t len = (uint32_t)(lenSteps * stepMs_ * legato) + (funk() ? 0 : 30);
    int roll = funk() ? 2 : (int)(16 - 9 * energy_);
    int from = partial ? (voiceN_ > 2 ? voiceN_ - 2 : 0) : 0;
    if (partial && funk()) from = voiceN_ - 2;
    // sus: the 3rd is played as a 4th and resolves a moment later
    int th = cur_.third(), susIdx = -1;
    if (susNext_ && th >= 3 && th <= 4 && !partial) {
      for (int i = 0; i < voiceN_; i++) if ((voice_[i] - cur_.root + 120) % 12 == th) susIdx = i;
      susNext_ = false;
    }
    for (int i = from; i < voiceN_; i++) {
      int v = vel;
      if (i == voiceN_ - 1) v += funk() ? 2 : 7;          // top note sings
      else if (i > from) v -= 4;
      uint32_t ti = t + (i - from) * roll;
      if (i == susIdx) {
        uint32_t res = (uint32_t)(stepMs_ * 2);
        note(ti, voice_[i] + (5 - th), v - 4, res, L_COMP);
        note(ti + res, voice_[i], v - 6, len > res ? len - res : 60, L_COMP);
      } else {
        note(ti, voice_[i], v, len, L_COMP);
      }
    }
  }

  // Play some other chord shape briefly (small moves, approach chords)
  void strikeShape(uint32_t t, const int8_t* ns, int n, int vel, uint32_t len) {
    int roll = funk() ? 2 : 8;
    for (int i = 0; i < n; i++) note(t + i * roll, ns[i], vel - (i == n - 1 ? 0 : 4), len, L_COMP);
  }

  void changeChord(const Chord& c, uint32_t t, bool fromPress) {
    bool first = !playing_ || voiceN_ == 0;
    cur_ = c;
    killLayer(L_COMP, t);
    int8_t vn[6]; int cnt;
    voiceChord(c, maxNotes(), vn, cnt);
    // neo-soul: sometimes slide into the new chord from a half step below
    bool slide = fromPress && !funk() && !first && full_ >= 0.35f && chance(0.25f + 0.3f * full_);
    if (slide) {
      int8_t lo[6]; for (int i = 0; i < cnt; i++) lo[i] = vn[i] - 1;
      strikeShape(t, lo, cnt, accVel(1) - 10, 70);
      t += 70;
    }
    voiceN_ = cnt; for (int i = 0; i < cnt; i++) voice_[i] = vn[i];
    float len = funk() ? 2 : 8;
    strike(t, fromPress ? 2 : 1, len, false);
    lastStruckSi_ = (int)si_; lastChangeSi_ = (int)si_;
    lhStrike(t, true);
    barTgtValid_ = false; fillTgtValid_ = false;
    counterOnChange(t);
  }

  // ------------------------------------------------ comping
  void pickCell() {
    int n = funk() ? (int)(sizeof(FK_CELLS) / sizeof(Cell)) : (int)(sizeof(NS_CELLS) / sizeof(Cell));
    float x = energy_ * (n - 1) + (frand() - 0.5f) * 0.6f;
    int idx = (int)(x + 0.5f);
    cellIdx_ = clampi(idx, 0, n - 1);
    const Cell& c = funk() ? FK_CELLS[cellIdx_] : NS_CELLS[cellIdx_];
    dropHit_ = -1; addAnt_ = false;
    if ((si_ & 63) == 32) {                 // the second half of a phrase: vary the cell a little
      if (chance(0.45f) && c.n > 2) dropHit_ = 1 + irand(c.n - 1);
      if (chance(0.35f)) addAnt_ = true;
    }
  }

  bool melodyBusy() const { return barIsLead_ || fillActiveUntil_ > si_; }

  void compStep(uint32_t si, int pos32) {
    if (smallMoves(si)) return;
    const Cell& c = funk() ? FK_CELLS[cellIdx_] : NS_CELLS[cellIdx_];
    const Hit* hit = nullptr; int hitIdx = -1;
    for (int i = 0; i < c.n; i++) if (c.h[i].step == pos32) { hit = &c.h[i]; hitIdx = i; }
    Hit extra;
    if (!hit && addAnt_ && pos32 == 30) { extra = {30, 2, 1}; hit = &extra; }
    if (hitIdx >= 0 && hitIdx == dropHit_) hit = nullptr;
    if (hit && hit->acc == 0 && melodyBusy()) hit = nullptr;   // leave room for the melody
    if (hit && moveN_ > 0) hit = nullptr;                       // moves play their own chords
    if ((int)si - lastStruckSi_ < 2) hit = nullptr;            // just played on a press
    if (skipAt_ == (int)si) { hit = nullptr; skipAt_ = -1; }   // a small move plays here
    if (forceAt_ == (int)si) {
      forceAt_ = -1;
      if (!hit) { extra = {(int8_t)pos32, 4, 1}; hit = &extra; }
    }
    if (hit) {
      strike(tAt(si, L_COMP), hit->acc, hit->len, hit->acc == 0 && (voiceN_ > 3 || funk()));
      lastStruckSi_ = (int)si;
    }
  }

  // Little moves inside a held chord: slide into beat 1 from a half step away, a quick visit to
  // the chord a 4th up and back, a sus that resolves. Returns true if this step's hit is taken.
  bool smallMoves(uint32_t si) {
    int pos = si & 15;
    if (full_ < 0.45f || moveN_ > 0 || pos != 0 || voiceN_ == 0) return false;
    if ((int)si - lastChangeSi_ < 8) return false;
    float p = (full_ - 0.45f) * 1.3f; if (p > 0.45f) p = 0.45f;
    if (!chance(p)) return false;
    int kind = irand(3);
    static const int8_t FLICK_OK[7] = {1, 1, 1, 0, 1, 1, 0};   // I->IV, ii->V, iii->vi, V->I, vi->ii
    if (kind == 1 && (cur_.degree < 0 || !FLICK_OK[cur_.degree])) kind = 0;
    if (kind == 0) {          // slide: the same shape a half step away on beat 1, then the chord
      int dir = chance(0.65f) ? -1 : 1;
      int8_t sh[6]; for (int i = 0; i < voiceN_; i++) sh[i] = voice_[i] + dir;
      strikeShape(tAt(si, L_COMP), sh, voiceN_, accVel(1) - 6, (uint32_t)(stepMs_ * 0.9f));
      forceAt_ = (int)(si + 1);
      return true;
    } else if (kind == 1) {   // flick to the chord a 4th up and back
      Chord f = diatonic(cur_.degree + 3, level() > 2 ? 2 : level());
      int8_t vn[6]; int cnt;
      voiceChord(f, voiceN_, vn, cnt);
      int at = funk() ? 6 : 10;
      strikeShape(tAt(si + at, L_COMP), vn, cnt, accVel(1) - 6, (uint32_t)(2 * stepMs_ * 0.9f));
      forceAt_ = (int)(si + at + 2);
      skipAt_ = (int)(si + at);
    } else {
      susNext_ = true;
    }
    return false;
  }

  // Left hand: a soft root (and 7th) under the chord. Not a bass line: it holds.
  int lhNote_ = 0;
  void lhStrike(uint32_t t, bool change) {
    killLayer(L_LH, t);
    int r = cur_.root; int n = 36 + r; if (n < 38) n += 12;          // E2..Eb3 area
    int vel = baseVel() - (funk() ? 4 : 10);
    if (funk()) {
      note(t, n, vel, (uint32_t)(stepMs_ * 1.5f), L_LH);
      if (energy_ > 0.5f) note(t, n + 12, vel - 8, (uint32_t)(stepMs_ * 1.5f), L_LH);
    } else {
      uint32_t len = (uint32_t)(stepMs_ * 32);
      note(t, n, vel, len, L_LH);
      if (full_ >= 0.25f) {
        int s = cur_.seventh(); int up = s > 0 ? s : 7;
        note(t + 6, n + up, vel - 8, len, L_LH);
      }
    }
    lhNote_ = n; (void)change;
  }
  void lhStep(uint32_t si, int pos) {
    if (pos != 0 || moveN_ > 0) return;
    if (lastStruckSi_ != (int)si || lastChangeSi_ == (int)si) return;   // only with a comp hit on beat 1
    if (funk() || (si & 31) == 0) lhStrike(tAt(si, L_LH), false);
  }
  int lastChangeSi_ = -100;

  // ------------------------------------------------ melody helpers
  // Notes the melody may use over the current chord: the style's scale plus the chord tones,
  // minus notes a half step above a chord tone (they clash).
  bool allowed(int pc) const {
    pc = ((pc % 12) + 12) % 12;
    // never a half step above a note the chord is sounding (the harsh flat-9 rub)
    for (int i = 0; i < voiceN_; i++) if ((voice_[i] + 1) % 12 == pc) return false;
    if ((cur_.root + 1) % 12 == pc) return false;
    if (cur_.has(pc)) return true;
    static const int8_t NS_SC[] = {0, 2, 4, 7, 9};
    static const int8_t FK_SC[] = {0, 3, 5, 7, 10, 2, 9};
    bool inSc = false;
    const int8_t* sc = funk() ? FK_SC : NS_SC; int n = funk() ? 7 : 5;
    for (int i = 0; i < n; i++) if ((key_ + sc[i]) % 12 == pc) inSc = true;
    if (!inSc) return false;
    int below = (pc + 11) % 12;
    int r = cur_.root;
    if (below == r) return false;
    int th = cur_.third(), se = cur_.seventh();
    if (th >= 0 && (r + th) % 12 == below) return false;
    if (se >= 0 && (r + se) % 12 == below) return false;
    if ((r + 7) % 12 == below && cur_.kind != K_HDIM && cur_.kind != K_DIM) return false;
    return true;
  }
  int stepScale(int note, int steps) const {
    int n = note;
    while (steps > 0) { n++; while (!allowed(n)) n++; steps--; }
    while (steps < 0) { n--; while (!allowed(n)) n--; steps++; }
    return n;
  }
  // A chord tone (3rd, 9th, 5th, 7th preferred over the root) close to the centre
  int target(int centre, bool landing) {
    int best = centre, bs = 1000;
    for (int n = centre - 6; n <= centre + 6; n++) {
      int r = ((n - cur_.root) % 12 + 12) % 12;
      if (!cur_.has(n % 12) || !allowed(n)) continue;
      int pref = (r == 3 || r == 4) ? 0 : (r == 2 || r == 7) ? 1 : (r == 10 || r == 11 || r == 9) ? 2 : (r == 0 ? (landing ? 1 : 3) : 3);
      if (cur_.kind == K_DIM || r == 6 || r == 8 || r == 1) pref += 2;
      int d = n - centre; if (d < 0) d = -d;
      int s = d * 2 + pref * 3 + irand(3);
      if (s < bs) { bs = s; best = n; }
    }
    return best;
  }

  // ------------------------------------------------ counter-melody: a slow singing line
  void counterOnChange(uint32_t t) {
    if (full_ < 0.6f || full_ >= 0.82f) { killLayer(L_COUNTER, t); counterNote_ = 0; return; }
    counterMove(t + (uint32_t)(stepMs_ * 2), true);
  }
  void counterMove(uint32_t t, bool change) {
    int prev = counterNote_ ? counterNote_ : 77;
    int best = prev, bs = 1000;
    int th = cur_.third(), se = cur_.seventh();
    for (int n = prev - 5; n <= prev + 5; n++) {
      int r = ((n - cur_.root) % 12 + 12) % 12;
      bool guide = (r == th) || (r == se) || (r == 2 && cur_.has((cur_.root + 2) % 12)) || (r == 9 && cur_.has((cur_.root + 9) % 12));
      if (!guide || !allowed(n)) continue;
      int d = n - prev; if (d < 0) d = -d;
      int s = d * 2 + (d == 0 && !change ? 6 : 0) + irand(3);
      if (n < 72 || n > 86) s += 20;
      if (s < bs) { bs = s; best = n; }
    }
    killLayer(L_COUNTER, t);
    int d = best - prev;
    if (counterNote_ && (d >= 3 || d <= -3) && full_ >= 0.66f) {
      int pass = stepScale(prev, d > 0 ? 1 : -1);
      if (pass != best) {
        uint32_t two = (uint32_t)(stepMs_ * 2);
        note(t, pass, baseVel() - 8, two, L_COUNTER);
        t += two;
      }
    }
    counterNote_ = best;
    note(t, best, baseVel() - 2, (uint32_t)(stepMs_ * 30), L_COUNTER);
  }
  void counterStep(uint32_t si, int pos) {
    if (full_ < 0.6f || full_ >= 0.82f) { if (counterNote_) { killLayer(L_COUNTER, tAt(si, L_COUNTER)); counterNote_ = 0; } return; }
    if ((int)si - lastChangeSi_ < 4) return;
    if (pos == 0 && (counterNote_ == 0 || chance(0.5f))) counterMove(tAt(si, L_COUNTER), counterNote_ == 0);
    else if (pos == 8 && full_ >= 0.7f && chance(0.45f)) counterMove(tAt(si, L_COUNTER), false);
  }

  // ------------------------------------------------ lead melody, motifs and fills
  void planPhrase() {
    if (chance(0.55f) || motifRhy_ < 0) {
      motifRhy_ = irand(sizeof(MOTIF_RHY) / sizeof(Rhy));
    }
    int n = MOTIF_RHY[motifRhy_].n;
    // a contour with the same number of notes
    int cands[20], cn = 0;
    for (int i = 0; i < (int)(sizeof(CONTOURS) / sizeof(Contour)); i++) if (CONTOURS[i].n == n) cands[cn++] = i;
    if (cn) motifCont_ = cands[irand(cn)];
    center_ = 76 + irand(4);
  }

  void planBar() {
    int b = (si_ >> 4) & 3;
    barIsLead_ = full_ >= 0.82f;
    barR_ = nullptr; barC_ = nullptr; barTgtValid_ = false;
    bool autoFill = !barIsLead_ && full_ >= 0.5f && b == 3 && chance(0.65f);
    if (!barIsLead_ && !autoFill) return;
    if (fillActiveUntil_ > si_) return;
    if (autoFill) {                       // a short pickup at the end of the phrase
      static const Rhy PICK[] = {{3, {10, 12, 14}, {2, 2, 2}}, {4, {11, 12, 13, 14}, {1, 1, 1, 2}}, {2, {12, 14}, {2, 2}}};
      static const Contour PC[] = {{3, {2, 1, 0}}, {4, {3, 2, 1, 0}}, {2, {-1, 0}}};
      int k = energy_ > 0.55f ? irand(3) : (irand(2) ? 0 : 2);
      barR_ = &PICK[k]; barC_ = &PC[k];
      barCenter_ = 74 + irand(5); barShift_ = 0;
      return;
    }
    if (b == 0 || b == 2) {
      barR_ = &MOTIF_RHY[motifRhy_]; barC_ = &CONTOURS[motifCont_];
      barCenter_ = center_ + (b == 2 ? 3 : 0); barShift_ = 0;
    } else if (b == 1) {
      if (chance(0.45f)) return;          // breathe
      int k = irand(sizeof(ANSWER_RHY) / sizeof(Rhy));
      barR_ = &ANSWER_RHY[k];
      static const Contour A2[] = {{2, {1, 0}}, {2, {-1, 0}}}; static const Contour A3[] = {{3, {-1, 1, 0}}, {3, {2, 1, 0}}};
      barC_ = barR_->n == 2 ? &A2[irand(2)] : &A3[irand(2)];
      barCenter_ = center_ - 1;
    } else {
      int k = irand(sizeof(ENDING_RHY) / sizeof(Rhy));
      barR_ = &ENDING_RHY[k];
      int cands[20], cn = 0;
      for (int i = 0; i < (int)(sizeof(CONTOURS) / sizeof(Contour)); i++) if (CONTOURS[i].n == barR_->n && CONTOURS[i].s[0] > 0) cands[cn++] = i;
      barC_ = cn ? &CONTOURS[cands[irand(cn)]] : nullptr;
      if (!barC_) barR_ = nullptr;
      barCenter_ = center_ - 2;
    }
  }

  void playMelNote(uint32_t si, int pitch, int lenSteps, bool landing, bool fill) {
    while (pitch < 70) pitch += 12;          // stay above the chords
    while (pitch > 91) pitch -= 12;
    uint32_t t = tAt(si, L_LEAD);
    int vel = baseVel() + 6 + (landing ? 6 : 0) + (fill ? -4 : 0);
    uint32_t len = (uint32_t)(lenSteps * stepMs_ * (funk() ? 0.7f : 0.95f));
    // ornaments: a grace note from below on landing notes; the crushed blue note in funk
    if (landing && lenSteps >= 4 && full_ >= 0.35f && chance(0.4f)) {
      int r = ((pitch - key_) % 12 + 12) % 12;
      int g = (funk() && r == 4) ? pitch - 1 : (!funk() ? pitch - 1 : pitch - 2);
      if (funk() || !cur_.has(g % 12)) { note(t, g, vel - 14, 45, L_LEAD); t += 40; }
    }
    note(t, pitch, vel, len, L_LEAD);
    lastMel_ = pitch;
  }

  void melodyStep(uint32_t si) {
    int pos = si & 15;
    // fill pad
    if (fillActiveUntil_ > si && fillR_) {
      int rel = (int)(si - fillStart_);
      for (int i = 0; i < fillR_->n && i < fillC_->n; i++) {
        if (fillR_->st[i] == rel) {
          if (!fillTgtValid_) { fillTgt_ = target(fillCenter_, true); fillTgtValid_ = true; }
          int tgt = fillTgt_;
          int p = stepScale(tgt, fillC_->s[i]);
          playMelNote(si, p, fillR_->ln[i], i == fillR_->n - 1, true);
        }
      }
      return;
    }
    if (!barR_ || !barC_) return;
    if ((int)si - lastStruckSi_ < 1 && pos != 0) return;
    for (int i = 0; i < barR_->n && i < barC_->n; i++) {
      if (barR_->st[i] == pos) {
        if (!barTgtValid_) { barTgt_ = target(barCenter_, true); barTgtValid_ = true; }
        int tgt = barTgt_;
        int p = stepScale(tgt, barC_->s[i] + barShift_);
        playMelNote(si, p, barR_->ln[i], i == barR_->n - 1, false);
      }
    }
  }

  void startFill(uint32_t now) {
    (void)now;
    int k = irand(sizeof(FILL_RHY) / sizeof(Rhy));
    fillR_ = &FILL_RHY[k];
    int cands[8], cn = 0;
    for (int i = 0; i < (int)(sizeof(FILL_CONT) / sizeof(Contour)); i++) if (FILL_CONT[i].n == fillR_->n) cands[cn++] = i;
    fillC_ = &FILL_CONT[cands[irand(cn)]];
    fillStart_ = si_ + 1;
    fillActiveUntil_ = fillStart_ + 16;
    fillCenter_ = 71 + irand(4); fillTgtValid_ = false;
    killLayer(L_LEAD, tAt(si_ + 1, L_LEAD));
  }

  // ------------------------------------------------ turnaround and walk-up
  // Place a chain of chords so the last one lands on a bar line.
  void schedule(const Chord* cs, int n, const Chord& landing, uint32_t now, int spacing) {
    uint32_t si = si_;
    uint32_t land = (si | 15) + 1;                       // next bar line
    while (land < si + (uint32_t)(n * spacing / 2 + 4)) land += 16;
    moveN_ = 0;
    // first chord now, the rest backwards from the landing point
    changeChord(cs[0], now, true);
    for (int i = 1; i < n; i++) {
      uint32_t at = land - (uint32_t)((n - i) * spacing);
      if (at <= si) continue;
      move_[moveN_++] = {at, cs[i]};
    }
    move_[moveN_++] = {land, landing};
  }

  void startTurnaround(uint32_t now) {
    Chord cs[4]; int n = 0;
    Chord home = diatonic(0);
    if (funk()) {
      if (level() >= 2) { cs[n++] = diatonic(1); cs[n++] = kindChord(key_ + 1, K_DOM); }
      else { cs[n++] = kindChord(key_ + 8, K_DOM); cs[n++] = kindChord(key_ + 7, K_DOM); }
      schedule(cs, n, home, now, 8);
    } else if (level() >= 2) {
      cs[n++] = diatonic(2);
      cs[n++] = kindChord(key_ + 9, K_DOM7S9);
      cs[n++] = diatonic(1);
      cs[n++] = level() == 3 ? kindChord(key_ + 1, K_MAJ, 3) : diatonic(4);
      schedule(cs, n, home, now, 4);
    } else {
      cs[n++] = diatonic(1); cs[n++] = diatonic(4);
      schedule(cs, n, home, now, 8);
    }
  }

  void startWalkUp(uint32_t now) {
    static const int8_t TARGET[7] = {3, 4, 5, 4, 0, 1, 2};
    int d = cur_.degree < 0 ? 0 : cur_.degree;
    int tg = TARGET[d];
    Chord target = diatonic(tg);
    Chord cs[6]; int n = 0;
    if (funk()) {   // chromatic dominant slide up into the target
      cs[n++] = kindChord(target.root + 10, K_DOM);
      cs[n++] = kindChord(target.root + 11, K_DOM);
      schedule(cs, n, target, now, 2);
      return;
    }
    // gospel walk-up: the chords in between, step by step, with passing diminished chords
    int x = d;
    bool dims = full_ >= 0.5f;
    while (n < 5) {
      int nx = (x + 1) % 7;
      int r1 = (key_ + MAJOR[x]) % 12, r2 = (key_ + MAJOR[nx]) % 12;
      bool whole = ((r2 - r1 + 12) % 12) == 2;
      if (nx == tg) { if (whole && dims) cs[n++] = kindChord(r2 + 11, K_DIM); break; }
      cs[n++] = diatonic(nx);
      if (whole && dims && n < 5) { /* dim between this one and the next */ }
      x = nx;
      if (dims) {
        int nn = (x + 1) % 7;
        int a = (key_ + MAJOR[x]) % 12, b2 = (key_ + MAJOR[nn]) % 12;
        if (((b2 - a + 12) % 12) == 2 && n < 5) cs[n++] = kindChord(b2 + 11, K_DIM);
        if (nn == tg) break;
      }
    }
    if (n == 0) cs[n++] = kindChord(target.root + 11, K_DIM);
    schedule(cs, n, target, now, n >= 3 ? 2 : 4);
  }
};

}  // namespace jam2
