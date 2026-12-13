// =========================================================================================
// JAM MODE - a small improviser.
// You hold pads (notes C..B). It works out a chord from them (in the chosen key, remembering
// where the music has been), and plays phrases over it: a short idea, repeated, varied and
// answered, with pauses, small chords, bass notes, blue notes, runs and turnarounds.
//   adventure (knob):  calm, simple, even, tidy  ->  bold, jazzy, dynamic, loose
//   speed (slider):    slow and sparse           ->  fast and packed
// Plain C++ (no Arduino calls), so it can be tested on a computer.
// =========================================================================================
#pragma once
#include <stdint.h>
#include <string.h>

namespace jam {

#ifdef JAM_STATS
struct Stats { int maxQ, dropped, ta[6], runs, graces, dyads, stabs, approaches, newIdeas, keeps, mutates; };
inline Stats stats;
#define JS(x) (stats.x++)
#else
#define JS(x) ((void)0)
#endif

// ---------------------------------------------------------------- small helpers
struct Rng {
  uint32_t s = 0x9E3779B9u;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float f() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
  int i(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }
  bool p(float x) { return f() < x; }
};
inline int pcOf(int n) { return ((n % 12) + 12) % 12; }
inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline int clampi(int x, int a, int b) { return x < a ? a : (x > b ? b : x); }

// ---------------------------------------------------------------- chords
enum Quality : uint8_t { MAJ7, MIN7, DOM7, HDIM, DIM7, SUS7, MIN6, NQ };
const int8_t Q_TONES[NQ][4] = {
  { 0, 4, 7, 11 },   // maj7
  { 0, 3, 7, 10 },   // m7
  { 0, 4, 7, 10 },   // 7
  { 0, 3, 6, 10 },   // m7b5
  { 0, 3, 6, 9 },    // dim7
  { 0, 5, 7, 10 },   // 7sus4
  { 0, 3, 7, 9 },    // m6
};
// Colour notes that sound good on each chord (9th, 11th/#11, 13th), if the key has no opinion
const int8_t Q_TENS[NQ][3] = {
  { 2, 6, 9 }, { 2, 5, 9 }, { 2, 9, 6 }, { 2, 5, 8 }, { 2, 5, 8 }, { 2, 9, 4 }, { 2, 5, 11 },
};
// Which chord quality each step of a major key naturally has (-1 = none)
const int8_t DIATONIC_Q[12] = { MAJ7, -1, MIN7, -1, MIN7, MAJ7, -1, DOM7, -1, MIN7, -1, HDIM };
const uint16_t MAJOR_SCALE = 0xAB5;      // pcs 0 2 4 5 7 9 11 (bit = pc)

struct Chord {
  int8_t root = -1;                      // pc, -1 = none
  uint8_t q = MAJ7;
  bool valid() const { return root >= 0; }
  uint16_t mask() const {
    uint16_t m = 0;
    for (int k = 0; k < 4; k++) m |= 1u << pcOf(root + Q_TONES[q][k]);
    return m;
  }
  bool operator==(const Chord &o) const { return root == o.root && q == o.q; }
};

// Borrowed and "soul" chords that sound familiar in a major key (relative root, quality)
struct Fam { uint8_t rel, q; };
const Fam FAMILIAR[] = {
  { 3, MAJ7 }, { 5, MIN7 }, { 5, MIN6 }, { 8, MAJ7 }, { 10, DOM7 },   // borrowed from minor
  { 2, DOM7 }, { 9, DOM7 }, { 4, DOM7 }, { 11, DOM7 },                // lead-ins to ii..vi
  { 1, DOM7 }, { 0, DOM7 }, { 5, DOM7 },                              // slippery V, blues I7 and IV7
  { 7, SUS7 }, { 2, MIN7 }, { 1, DIM7 }, { 6, HDIM }, { 6, DIM7 },    // sus V, passing chords
  { 0, MIN7 }, { 0, MIN6 }, { 7, MIN7 },                             // home turned minor, minor v
};

// ---------------------------------------------------------------- engine
typedef void (*NoteFn)(uint8_t note, uint8_t vel);   // vel 0 = note off

class Engine {
 public:
  NoteFn out = nullptr;

  // ---- inputs ----
  void setKey(uint8_t k) { key = k % 12; }
  void setControls(uint8_t adv127, uint8_t speed127) {
    adv = adv127 / 127.0f;
    speed = speed127 / 127.0f;
  }
  // Held pads (bit i = pad i = pitch class i). Order: which pad was pressed first.
  void setHeld(uint16_t mask, int8_t first) {
    mask &= 0x0FFF;
    if (mask == held) return;
    uint16_t added = mask & ~held;
    held = mask;
    firstHeld = (first >= 0 && (mask >> first) & 1) ? first : lowestBit(mask);
    if (held) {
      Chord c = chooseChord();
      if (!(c == target)) { target = c; chordChanged = true; barsOnChord = 0; }
      if (added && playing) reactPending = true;
    }
  }
  void seed(uint32_t s) { rng.s = s ? s : 1; }

  // ---- time ----
  // Call once at every 16th note of the beat grid (stepIndex counts 16ths; 16 per bar).
  void step(uint32_t stepIndex, uint32_t now, float stepMsIn) {
    stepMs = stepMsIn;
    uint8_t pos = stepIndex & 15;
    if (!held) {
      if (playing) stopAll();
      return;
    }
    uint32_t barIdx = stepIndex >> 4;
    if (!playing) {                       // first press: start right away
      playing = true;
      phraseBar = 0;
      stepsPlayed = 0;
      curBar = barIdx;
      playPickup(now);
      startBar(pos, now, true);
    } else if (barIdx != curBar) {        // a new bar (also if the beat grid jumped)
      curBar = barIdx;
      nextBar();
      startBar(pos, now, false);
    } else if (chordChanged) {
      taFrom = taSplit = 16;              // a planned turnaround would clash: drop it
      realize(pos);                       // new chord: refit the rest of this bar
    }
    if (chordChanged) {
      chordChanged = false;
      if (reactPending && stepsPlayed > 2) reactToChange(pos, now);
    }
    reactPending = false;
    playStep(pos, now);
    stepsPlayed++;
  }

  // Call often: sends notes that are due
  void service(uint32_t now) {
    for (uint8_t i = 0; i < qn;) {
      if ((int32_t)(now - q[i].t) >= 0) {
        Ev e = q[i];
        q[i] = q[--qn];
        fire(e);
      } else i++;
    }
  }

  // All notes off now (pads released, mode change)
  void stopAll() {
    qn = 0;
    for (int n = 0; n < 128; n++) if (sounding[n]) { sounding[n] = 0; send(n, 0); }
    playing = false;
  }
  // Forget everything without sending (connection lost)
  void silentReset() {
    qn = 0;
    memset(sounding, 0, sizeof(sounding));
    playing = false;
    held = 0;
  }
  bool isPlaying() const { return playing; }
  uint16_t heldMask() const { return held; }
  Chord currentChord() const { return target; }
  Chord soundingChord() const { return chordAt(lastPos); }

 private:
  // ------------------------------------------------ state
  Rng rng;
  uint8_t key = 0;
  float adv = 0.3f, speed = 0.5f, stepMs = 160.0f;
  uint16_t held = 0;
  int8_t firstHeld = -1;
  bool playing = false, chordChanged = false, reactPending = false;
  Chord target;
  uint8_t barsOnChord = 0;
  uint32_t stepsPlayed = 0, curBar = 0;
  float pcWeight[12] = { 0 };            // how much each note was used lately ("where we've been")

  // Phrase: 4 bars. Bar 0 = idea, 1 = idea again, 2 = idea varied, 3 = answer.
  struct Onset { uint8_t step, len; int8_t delta; uint8_t flags; };
  enum { F_STRONG = 1, F_LAND = 2, F_RUN = 4 };
  struct Motif { Onset o[16]; uint8_t n = 0; float madeAtSpeed = -1; };
  Motif idea, bar;                       // the phrase's idea, and this bar's version
  uint8_t phraseBar = 0;
  int lastPitch = 67;                    // melody memory (MIDI note)

  // Turnaround (approach chord) at the end of a phrase: steps [taFrom..15]
  Chord ta1, ta2; uint8_t taFrom = 16, taSplit = 16;

  // This bar, realized
  int8_t pitch[16];                      // melody note per step (-1 = none)
  uint8_t len[16];
  int8_t dyad[16];
  uint8_t grace[16];
  uint8_t lastPos = 0;

  // ------------------------------------------------ output queue
  struct Ev { uint32_t t; uint16_t id; uint8_t n, v; };
  Ev q[96];
  uint8_t qn = 0;
  uint16_t sounding[128] = { 0 };       // 0 = silent, else the id of the note playing
  uint16_t idCtr = 0;

  void send(uint8_t n, uint8_t v) { if (out) out(n, v); }

  void fire(const Ev &e) {
    if (e.v) {
      if (sounding[e.n]) send(e.n, 0);  // same note again: restart it cleanly
      sounding[e.n] = e.id;
      send(e.n, e.v);
    } else if (sounding[e.n] == e.id) {  // only end the note this off belongs to
      sounding[e.n] = 0;
      send(e.n, 0);
    }
  }
  // A note from t to t+dur (ms)
  void note(int n, int vel, uint32_t t, float dur) {
#ifdef JAM_STATS
    if (qn > 94) stats.dropped++;
    if (qn + 2 > stats.maxQ) stats.maxQ = qn + 2;
#endif
    if (n < 0 || n > 127 || qn > 94) return;
    for (uint8_t i = 0; i < qn; i++) if (q[i].v && q[i].n == n && q[i].t + 20 > t && q[i].t < t + 20) return;  // already coming
    if (dur < 30) dur = 30;
    if (++idCtr == 0) idCtr = 1;
    q[qn++] = { t, idCtr, (uint8_t)n, (uint8_t)clampi(vel, 1, 127) };
    q[qn++] = { t + (uint32_t)dur, idCtr, (uint8_t)n, 0 };
  }

  static int8_t lowestBit(uint16_t m) { for (int i = 0; i < 12; i++) if ((m >> i) & 1) return i; return -1; }
  static int bits(uint16_t m) { int c = 0; while (m) { c += m & 1; m >>= 1; } return c; }

  // ------------------------------------------------ harmony
  // The notes that fit right now: the key, bent by what you've been playing
  uint16_t contextScale() const {
    uint16_t s = (uint16_t)(((MAJOR_SCALE << key) | (MAJOR_SCALE >> (12 - key))) & 0xFFF);
    for (int pc = 0; pc < 12; pc++) {
      if (pcWeight[pc] > 1.5f && !((s >> pc) & 1)) {
        s |= 1u << pc;                    // a borrowed note you keep using joins the scale...
        // ...and replaces the key note it alters: Eb, Ab, Bb push out E, A, B; F# pushes out F
        int nb = pcOf(pc - key) == 6 ? pcOf(pc - 1) : pcOf(pc + 1);
        if (!((s >> nb) & 1) || pcWeight[nb] >= 0.5f) nb = -1;
        if (nb >= 0) s &= ~(1u << nb);
      }
    }
    return s;
  }

  bool isGoodTension(const Chord &c, int pc, uint16_t ctx) const {
    int rel = pcOf(pc - c.root);
    // the chord's own colour notes: always when bold, when calm only if the key has them
    if (adv > 0.62f || ((ctx >> pc) & 1))
      for (int k = 0; k < 3; k++) if (Q_TENS[c.q][k] == rel) return true;
    // other key notes that don't rub against a chord note
    if ((ctx >> pc) & 1) {
      uint16_t m = c.mask();
      if (((m >> pcOf(pc - 1)) & 1) && c.q != DOM7) return false;   // half step above a chord note
      return true;
    }
    return false;
  }

  float famBonus(int rel, uint8_t qq) const {
    if (DIATONIC_Q[rel] == (int8_t)qq) return 2.0f;
    for (const Fam &f : FAMILIAR) if (f.rel == rel && f.q == qq) {
      if (qq == DOM7 && (rel == 0 || rel == 5)) return 0.1f + adv * 1.1f;   // bluesy I7 / IV7: only when you ask for it
      bool minorAsked = ((held >> pcOf(key + 3)) & 1) || ((held >> pcOf(key + 10)) & 1);
      if (!minorAsked && (rel == 0 || (rel == 7 && qq == MIN7))) return 0.1f + adv * 0.7f;  // home or V turned minor: only when you hint at it
      return 0.4f + adv * 1.6f;
    }
    return -1.0f + adv * 0.8f;
  }

  Chord chooseChord() {
    uint16_t ctx = contextScale();
    float best = -1e9f; Chord bc;
    for (int r = 0; r < 12; r++) {
      for (int qq = 0; qq < NQ; qq++) {
        Chord c; c.root = r; c.q = qq;
        uint16_t m = c.mask();
        float s = 0;
        for (int h = 0; h < 12; h++) {
          if (!((held >> h) & 1)) continue;
          if ((m >> h) & 1) s += 3.0f;
          else if (isGoodTension(c, h, ctx)) s += 1.2f;
          else s -= 5.0f;
        }
        if (r == firstHeld) s += 2.6f - adv * 1.6f;         // first pad = the bass, if calm
        else if ((held >> r) & 1) s += 0.6f;
        int out = bits(m & ~ctx);
        s -= out * (1.2f - adv * 0.8f);
        s += famBonus(pcOf(r - key), qq);
        if (qq == DIM7 || qq == MIN6 || qq == SUS7) s -= 0.6f;
        if (target.valid()) {
          int mv = pcOf(r - target.root);
          if (c == target) s += 1.0f;
          if (mv == 5) s += 1.0f;                            // down a fifth: strongest move
          if (mv == 1 || mv == 11) s += 0.3f * adv;
          s += 0.25f * bits(m & target.mask());
        }
        s += rng.f() * adv * 1.8f;
        if (s > best) { best = s; bc = c; }
      }
    }
    return bc;
  }

  Chord chordAt(uint8_t pos) const {
    if (pos >= taFrom) return pos >= taSplit ? ta2 : ta1;
    return target;
  }

  // Scale for melody over a chord: chord notes + fitting colour notes
  uint16_t chordScale(const Chord &c) const {
    uint16_t ctx = contextScale();
    uint16_t m = c.mask();
    uint16_t s = m;
    for (int pc = 0; pc < 12; pc++) if (!((m >> pc) & 1) && isGoodTension(c, pc, ctx)) s |= 1u << pc;
    return s;
  }

  // ------------------------------------------------ phrase building
  uint8_t gridUnit() const { return speed < 0.22f ? 4 : (speed < 0.5f ? 2 : 1); }

  void makeRhythm(Motif &m, bool answer) {
    float s = speed;
    uint8_t g = gridUnit();
    bool on[16] = { false };
    for (int st = 0; st < 16; st++) {
      float p;
      if (st == 0) p = 0.85f;
      else if (st % 4 == 0) p = 0.35f + s * 0.6f;
      else if (st % 2 == 0) p = clampf(s * 1.5f - 0.15f, 0, 0.9f);
      else p = clampf((s - 0.45f) * 1.7f, 0, 0.85f);
      if (st % g) p = 0;
      if (s < 0.22f && st % 8 && st % 4 == 0) p *= 0.6f;     // slow: mostly half notes
      on[st] = rng.p(p);
    }
    if (answer) {                                // the answer breathes: ends early, lands
      int land = s < 0.35f ? 8 : (rng.p(0.5f) ? 8 : 12);
      for (int st = land; st < 16; st++) on[st] = false;
      on[land] = true;
    }
    int cnt = 0; for (int st = 0; st < 16; st++) cnt += on[st];
    if (cnt < 2) { on[0] = true; on[8] = true; }
    m.n = 0;
    for (int st = 0; st < 16; st++) if (on[st]) m.o[m.n++] = { (uint8_t)st, 1, 0, (uint8_t)((st % 4 == 0) ? F_STRONG : 0) };
    for (int k = 0; k < m.n; k++) {
      int nx = k + 1 < m.n ? m.o[k + 1].step : 16;
      m.o[k].len = (uint8_t)(nx - m.o[k].step);
    }
    if (answer) { m.o[m.n - 1].flags |= F_LAND | F_STRONG; m.o[m.n - 1].len = (uint8_t)(16 - m.o[m.n - 1].step); }
    m.madeAtSpeed = s;
  }

  void makeContour(Motif &m) {
    // mostly steps, a leap now and then (more when adventurous), an arc up and back
    int sum = 0;
    for (int k = 0; k < m.n; k++) {
      int d;
      float r = rng.f();
      if (r < 0.18f) d = 0;
      else if (r < 0.78f - adv * 0.1f) d = 1;
      else if (r < 0.95f - adv * 0.2f) d = 2;
      else d = 3 + rng.i(adv > 0.6f ? 3 : 2);
      bool up = (k < m.n / 2) ? rng.p(0.7f) : rng.p(0.3f);
      m.o[k].delta = (int8_t)(up ? d : -d);
      sum += m.o[k].delta;
    }
    // come back near where it started, so repeating the idea doesn't drift away
    for (int k = m.n - 1; k > 0 && (sum > 1 || sum < -1); k--) {
      int fix = sum > 0 ? -1 : 1;
      if ((m.o[k].delta + fix) * (m.o[k].delta + fix) <= 9) { m.o[k].delta = (int8_t)(m.o[k].delta + fix); sum += fix; }
    }
  }

  void newIdea() { makeRhythm(idea, false); makeContour(idea); }

  void mutate(Motif &m, float amount) {
    for (int k = 0; k < m.n; k++) {
      if (rng.p(amount)) m.o[k].delta = (int8_t)(m.o[k].delta + (rng.p(0.5f) ? 1 : -1));
    }
    if (rng.p(amount)) {                         // drop a note, or add one (keeps the amount steady)
      uint8_t g = gridUnit();
      if (m.n > 3 && rng.p(0.5f)) {
        int k = 1 + rng.i(m.n - 1);
        for (int j = k; j < m.n - 1; j++) m.o[j] = m.o[j + 1];
        m.n--;
      } else if (m.n < 15) {
        int st = (1 + rng.i(16 / g - 1)) * g;
        bool used = false;
        for (int k = 0; k < m.n; k++) if (m.o[k].step == st) used = true;
        if (!used) {
          int k = m.n;
          while (k > 0 && m.o[k - 1].step > st) { m.o[k] = m.o[k - 1]; k--; }
          m.o[k] = { (uint8_t)st, 1, (int8_t)(rng.p(0.5f) ? 1 : -1), (uint8_t)(st % 4 == 0 ? F_STRONG : 0) };
          m.n++;
        }
      }
    }
    for (int k = 0; k < m.n; k++) {
      int nx = k + 1 < m.n ? m.o[k + 1].step : 16;
      m.o[k].len = (uint8_t)(nx - m.o[k].step);
    }
  }

  void nextBar() {
    phraseBar = (phraseBar + 1) & 3;
    barsOnChord++;
    // remember the notes you held (slowly forgets)
    for (int pc = 0; pc < 12; pc++) { pcWeight[pc] *= 0.8f; if ((held >> pc) & 1) pcWeight[pc] += 0.6f; }
    if (phraseBar == 0) {                        // new phrase: keep, vary or replace the idea
      float keep = (1.0f - adv) * (1.0f - adv);
      if (rng.p(keep)) { JS(keeps); if (rng.p(0.25f)) mutate(idea, 0.15f); }
      else if (rng.p(0.4f + adv * 0.5f)) { JS(newIdeas); newIdea(); }
      else { JS(mutates); mutate(idea, 0.2f + adv * 0.4f); }
    }
  }

  void startBar(uint8_t fromPos, uint32_t now, bool fresh) {
    (void)now;
    if (fresh) for (int st = 0; st < 16; st++) pitch[st] = -1;
    if (idea.n == 0) newIdea();
    else if (fabsf_(idea.madeAtSpeed - speed) > 0.15f) {
      makeRhythm(idea, false);                   // speed changed: new rhythm...
      makeContour(idea);                         // ...and a shape to go with it
    }
    bar = idea;
    if (phraseBar == 2) mutate(bar, 0.25f + adv * 0.35f);
    if (phraseBar == 3) { makeRhythm(bar, true); makeContour(bar); }
    planTurnaround();
    if (phraseBar == 3) planRun();
    realize(fromPos);
  }

  // ------------------------------------------------ turnarounds ("back door" & friends)
  void planTurnaround() {
    taFrom = taSplit = 16;
    if (phraseBar != 3 || barsOnChord < 3 || adv < 0.25f) return;
    if (!rng.p(0.25f + adv * 0.55f)) return;
    Chord t = target;
    Chord a, b;
    int kind;
    if (adv < 0.5f) kind = rng.i(2);            // calm: classic
    else if (adv < 0.8f) kind = 1 + rng.i(3);
    else kind = 2 + rng.i(4);
    switch (kind) {
      case 0:  a.root = (int8_t)pcOf(t.root + 7); a.q = DOM7; b = a; break;                 // V7
      case 1:  a.root = (int8_t)pcOf(t.root + 2); a.q = MIN7;                               // ii - V
               b.root = (int8_t)pcOf(t.root + 7); b.q = DOM7; break;
      case 2:  a.root = (int8_t)pcOf(t.root + 5); a.q = MIN6;                               // back door
               b.root = (int8_t)pcOf(t.root + 10); b.q = DOM7; break;
      case 3:  a.root = (int8_t)pcOf(t.root + 11); a.q = DIM7; b = a; break;                // passing dim
      case 4:  a.root = (int8_t)pcOf(t.root + 2); a.q = MIN7;                               // slippery V
               b.root = (int8_t)pcOf(t.root + 1); b.q = DOM7; break;
      default: a.root = (int8_t)pcOf(t.root + 1); a.q = t.q; b = a; break;                  // slide
    }
    ta1 = a; ta2 = b; JS(ta[kind]);
    taFrom = (speed < 0.3f) ? 8 : (rng.p(0.5f) ? 8 : 12);
    taSplit = (a == b) ? 16 : (uint8_t)(taFrom == 8 ? 12 : 14);
  }

  // Gospel / soul run at the end of the answer
  uint8_t runFrom = 16;
  void planRun() {
    runFrom = 16;
    if (adv < 0.55f || !rng.p((adv - 0.45f) * 1.1f)) return;
    JS(runs);
    runFrom = (uint8_t)(rng.p(0.5f) ? 10 : 12);
    // the answer stops before the run; the run fills the rest of the bar
    uint8_t k = 0;
    for (; k < bar.n && bar.o[k].step < runFrom - 1; k++) {}
    bar.n = k;
    for (uint8_t st = runFrom; st < 16 && bar.n < 16; st++)
      bar.o[bar.n++] = { st, 1, (int8_t)-1, F_RUN };
    if (bar.n) bar.o[bar.n - 1].flags |= F_LAND;
  }

  // ------------------------------------------------ turning shapes into notes
  int rangeLo() const { return 60 - (int)(adv * 6); }
  int rangeHi() const { return 76 + (int)(adv * 8); }

  // move n scale steps from p (in the given scale)
  int scaleMove(int p, int steps, uint16_t sc) const {
    int dir = steps > 0 ? 1 : -1, cnt = steps > 0 ? steps : -steps;
    while (cnt > 0) {
      p += dir;
      if ((sc >> pcOf(p)) & 1) cnt--;
    }
    return p;
  }
  int nearestIn(int p, uint16_t set, int pref) const {
    for (int d = 0; d < 12; d++) {
      int a = p + d * pref, b = p - d * pref;
      if ((set >> pcOf(a)) & 1) return a;
      if ((set >> pcOf(b)) & 1) return b;
    }
    return p;
  }

  void realize(uint8_t fromPos) {
    for (int st = fromPos; st < 16; st++) { pitch[st] = -1; len[st] = 0; dyad[st] = -1; grace[st] = 0; }
    int p = lastPitch;
    int mid = (rangeLo() + rangeHi()) / 2;
    if (fromPos == 0 && phraseBar == 0) {        // a new phrase starts near the middle
      while (p > mid + 7) p -= 12;
      while (p < mid - 7) p += 12;
    }
    if (fromPos > 0) {                            // continue from the last note played
      for (int st = fromPos - 1; st >= 0; st--) if (pitch[st] >= 0) { p = pitch[st]; break; }
    }
    int lo = rangeLo(), hi = rangeHi();
    for (int k = 0; k < bar.n; k++) {
      const Onset &o = bar.o[k];
      if (o.step < fromPos) continue;
      Chord c = chordAt(o.step);
      uint16_t sc = chordScale(c), ct = c.mask();
      int np;
      if (o.flags & F_RUN) {
        // run: down (or up) through the pentatonic-like chord notes
        uint16_t pent = ct | (1u << pcOf(c.root + 2)) | (1u << pcOf(c.root + 9));
        if (c.q == MIN7 || c.q == HDIM || c.q == MIN6) pent = ct | (1u << pcOf(c.root + 5));
        if (o.step == runFrom) p = clampi(p + 7, lo, hi + 4);
        np = scaleMove(p, -1, pent);
      } else {
        int d = o.delta;
        if (p + d * 2 > hi) d = -abs_(d) - 1;     // keep it in range, like a singer would
        if (p + d * 2 < lo) d = abs_(d) + 1;
        np = d ? scaleMove(p, d, sc) : p;
        if (!((sc >> pcOf(np)) & 1)) np = nearestIn(np, sc, 1);
      }
      bool strong = (o.flags & (F_STRONG | F_LAND)) && !(o.flags & F_RUN);
      if (strong || (o.flags & F_LAND)) {
        // land on a held note or a chord note (3rd and 7th preferred)
        uint16_t tgt = ct;
        uint16_t h = held & ct;
        if (o.step < taFrom && h && rng.p(0.6f - adv * 0.25f)) tgt = h;
        else if (rng.p(0.5f)) tgt = (uint16_t)((1u << pcOf(c.root + Q_TONES[c.q][1])) | (1u << pcOf(c.root + Q_TONES[c.q][3])));
        if (o.flags & F_LAND) tgt = (uint16_t)((1u << pcOf(c.root)) | (1u << pcOf(c.root + Q_TONES[c.q][1])));
        np = nearestIn(np, tgt, (o.delta >= 0) ? 1 : -1);
      }
      while (np > hi + 4) np -= 12;              // too high or low: same note, other octave
      while (np < lo - 3) np += 12;
      pitch[o.step] = (int8_t)np;
      len[o.step] = o.len;
      p = np;
    }
    // approach notes: sneak up on a strong note from a half step below or a step above
    if (adv > 0.3f) {
      for (int st = (fromPos > 0 ? fromPos : 1); st < 16; st++) {
        if (st % 4 || pitch[st] < 0 || (bar_flags(st) & F_RUN) || st - 1 < fromPos) continue;
        if (!rng.p((adv - 0.3f) * 0.55f)) continue;
        JS(approaches);
        Chord c = chordAt(st - 1);
        int a = rng.p(0.6f) ? pitch[st] - 1 : scaleMove(pitch[st], 1, chordScale(c));
        pitch[st - 1] = (int8_t)a;                 // replaces a note there, or adds a quick one
        len[st - 1] = 1;
        dyad[st - 1] = -1;
        if (st >= 2 && st - 2 >= fromPos && pitch[st - 2] < 0 && adv > 0.7f && rng.p(0.4f)) {
          // the full bebop "wrap": a step above, a half step below, then the note
          pitch[st - 2] = (int8_t)scaleMove(pitch[st], 1, chordScale(c));
          len[st - 2] = 1;
          dyad[st - 2] = -1;
          pitch[st - 1] = (int8_t)(pitch[st] - 1);
        }
      }
    }
    // blue notes and two-note harmonies
    for (int st = fromPos; st < 16; st++) {
      if (pitch[st] < 0) continue;
      Chord c = chordAt(st);
      int rel = pcOf(pitch[st] - c.root);
      if ((st % 4 == 0) && adv > 0.25f && (c.q == DOM7 || c.q == MIN7 || c.q == MIN6)) {
        bool approached = st > 0 && pitch[st - 1] == pitch[st] - 1;
        if (!approached && (rel == 4 || rel == 7 || rel == 3) && rng.p(0.2f + adv * 0.4f)) { grace[st] = 1; JS(graces); }   // slide in from below
      }
      float dp = (st % 4 == 0 ? 0.06f : 0.02f) + adv * (st % 4 == 0 ? 0.3f : 0.1f);
      if (speed < 0.3f) dp += 0.12f;
      if (!(bar_flags(st) & F_RUN) && rng.p(dp)) {
        uint16_t sc = chordScale(c);
        int d = scaleMove(pitch[st], adv > 0.6f && rng.p(0.4f) ? -5 : -2, sc);   // third (or sixth) below
        if (pitch[st] - d >= 3) { dyad[st] = (int8_t)d; JS(dyads); }
      }
    }
  }
  uint8_t bar_flags(int st) const { for (int k = 0; k < bar.n; k++) if (bar.o[k].step == st) return bar.o[k].flags; return 0; }
  static int abs_(int x) { return x < 0 ? -x : x; }
  static float fabsf_(float x) { return x < 0 ? -x : x; }

  // ------------------------------------------------ feel: timing and loudness
  uint32_t when(uint8_t pos, uint32_t now) {
    uint8_t g = gridUnit() == 1 ? 1 : 2;          // swing 16ths when busy, else 8ths
    float t = 0;
    if ((pos / g) % 2 == 1) t += swing() * g * stepMs / 3.0f;
    t += rng.f() * adv * 14.0f;                   // human, laid back
    if (pos % 4 == 2) t += adv * 6.0f;            // lazy offbeats
    return now + (uint32_t)t;
  }
  float swing() const { return clampf((adv - 0.15f) * 0.9f, 0, 0.75f); }

  int velocity(uint8_t pos, int base) {
    float v = (float)base;
    if (pos == 0) v += 3 + adv * 24;
    else if (pos % 4 == 0) v += 2 + adv * 12;
    else if (pos % 2 == 1) v -= adv * 34;         // ghost notes
    if (phraseBar == 2) v += adv * 8;             // the phrase rises...
    if (phraseBar == 3 && pos >= 8) v -= adv * 10; // ...and settles
    v += (rng.f() * 2 - 1) * (2 + adv * 14);
    return clampi((int)v, 22, 127);
  }

  float durMs(uint8_t steps, bool land) {
    float legato = 0.95f - adv * 0.45f * rng.f();
    if (land) legato = 1.0f;
    float d = steps * stepMs * legato;
    if (speed < 0.3f) d = steps * stepMs * 0.98f;
    return d < 40 ? 40 : d;
  }

  // ------------------------------------------------ small chords and bass
  void stab(const Chord &c, uint32_t t, float dur, int vel, bool withBass) {
    JS(stabs);
    int topLimit = (lastPitch > 60 ? lastPitch - 3 : 60);
    int third = Q_TONES[c.q][1], seventh = Q_TONES[c.q][3];
    int tens = Q_TENS[c.q][adv > 0.6f && rng.p(0.5f) ? 2 : 0];
    if (!isGoodTension(c, pcOf(c.root + tens), contextScale())) tens = Q_TONES[c.q][2];
    int notes[3] = { third, seventh, tens };
    int base = 48 + pcOf(c.root - 48);           // root in octave 3
    int cnt = adv < 0.3f ? 2 : 3;
    for (int k = 0; k < cnt; k++) {
      int n = base + notes[k];
      while (n > topLimit) n -= 12;
      while (n < 50) n += 12;
      if (adv > 0.65f && k == 1) n += 12;        // wider when adventurous
      note(n, vel - 6 * k, t + (uint32_t)(k * adv * 9), dur);   // a tiny roll
    }
    if (withBass) {
      int b = 36 + pcOf(c.root - 36);            // octave 2
      note(b, vel + 4, t, dur > stepMs * 8 ? dur : stepMs * 8);
    }
  }

  void playPickup(uint32_t now) {
    // first press: answer at once with your note
    int pc = firstHeld;
    int n = nearestIn(lastPitch, (uint16_t)(1u << pc), 1);
    while (n < rangeLo()) n += 12;
    while (n > rangeHi()) n -= 12;
    lastPitch = n;
    pickupNote = n;
    stab(target, now, stepMs * 8, 62 + (int)(adv * 20), true);
  }
  int pickupNote = -1;

  void reactToChange(uint8_t pos, uint32_t now) {
    // you changed the notes: confirm the new chord now (soft when calm)
    stab(target, now, stepMs * (16 - pos > 6 ? 8 : 16 - pos + 4), 58 + (int)(adv * 26), rng.p(0.55f + adv * 0.3f));
  }

  void playStep(uint8_t pos, uint32_t now) {
    lastPos = pos;
    uint32_t t = when(pos, now);
    // pickup note: the pad you pressed, right away
    if (pickupNote >= 0) {
      note(pickupNote, velocity(0, 86), now, stepMs * (gridUnit() > 1 ? gridUnit() : 2));
      pickupNote = -1;
      return;
    }
    // turnaround chord: show it
    if (pos == taFrom || (pos == taSplit && taSplit < 16)) {
      Chord c = chordAt(pos);
      if (rng.p(0.55f + adv * 0.35f)) stab(c, t, stepMs * (taSplit < 16 && pos == taFrom ? taSplit - taFrom : 16 - pos), velocity(pos, 70), false);
    }
    // groove chords: once a bar when calm, pushed and syncopated when bold
    if (pos != taFrom && pos != taSplit) {
      float pc = 0;
      if (pos == 0) pc = 0.22f + adv * 0.1f;
      else if (pos == 14 || pos == 6) pc = adv * 0.2f;
      else if (pos == 3 || pos == 10) pc = adv * adv * 0.12f;
      if (pc > 0 && rng.p(pc)) {
        float d = adv < 0.4f ? stepMs * 8 : stepMs * (1 + rng.i(3));
        stab(chordAt(pos), t, d, velocity(pos, 66), pos == 0 && rng.p(0.4f));
      }
    }
    if (pitch[pos] < 0) return;
    bool land = bar_flags(pos) & F_LAND;
    bool run = bar_flags(pos) & F_RUN;
    int v = velocity(pos, 86);
    if (run) v = clampi(70 + (pos - runFrom) * 4 + (int)(rng.f() * 8), 30, 120);
    float d = run ? stepMs * 0.9f : durMs(len[pos], land);
    if (grace[pos]) {
      note(pitch[pos] - 1, v - 12, t, 35);
      t += 35;
    }
    note(pitch[pos], v, t, d);
    if (dyad[pos] >= 0) note(dyad[pos], v - 14, t + (uint32_t)(adv * 6), d);
    lastPitch = pitch[pos];
  }
};

}  // namespace jam
