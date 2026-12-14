/* =========================================================================================
 * NMSVE "Noise Machine" - BLE MIDI controller firmware
 * Hardware: DFRobot FireBeetle ESP32-WROOM-32 · ESP32 Arduino Core 2.0.17
 * Version name and change list: version.txt and README.md (built by GitHub Actions)
 * =========================================================================================
 * PLAYING (one mode at a time; switching on starts in the mode used last)
 * NORMAL MODE
 * - 12 pads send notes. Knob = 4 zones (octaves 1-4; lowest: Pad 1 = C1 = MIDI 24).
 *   Green LED on in zones 1 and 3.
 * - Slider = velocity for all pads and CC 100. While a pad is held: CC 50 + pad + zone*12.
 * CC MODE
 * - Pads = CCs, momentary (127 on press, 0 on release), in 4 pages chosen with the knob:
 *   page 1 = CC 101-112, page 2 = CC 14-25, page 3 = CC 26-37, page 4 = CC 38-49.
 *   Green LED on in pages 1 and 3. The knob sends nothing itself.
 * - Slider = CC 100 (while a pad is held: CC 50 + pad + page*12).
 * CHORD MODE 1 "free colors" (green LED off)
 * - Pad = root note (C..B). Slider = 8 chord colors. Knob = 4 voicings.
 * CHORD MODE 2 "always fits" (green LED off)
 * - Pad = chord that fits the key. Slider = 5 richness levels. Knob = 4 voicings.
 * - Chords play at velocity 100. Slider and knob send nothing in chord modes.
 * JAM MODE (jam.h, "Jam 7.0"; green LED blinks on the beat while playing)
 * - A keys player improvises in the key and style, in time with the app's MIDI clock
 *   (own tempo 90 BPM without one). Styles: neo-soul, gospel, soul, blues, jazz, funk.
 * - Pads 1-7 = the key's 7 chords. Hold one to play: it starts there, wanders along known
 *   chord paths and comes back. The pad pressed last is home. Let go of all = stop.
 * - Pad 8 held: knob = key (12 zones), slider = style (6 zones), a soft preview on each change.
 *   Taps on pad 8 = tap tempo (only without a clock).
 * - Pads 9-12 = moves: surprise chord, turnaround, walk-up, fill.
 * - Knob = the head, what it plays (linear -> wild). Slider = the hands, how (monotone -> expressive).
 * - Blue LED: blinking = not connected, on = connected (short blink every beat of MIDI clock).
 *
 * POWER-ON (hold while switching on)
 * - Nothing = the mode used last · Pad 1-8 = MIDI channel 1-8 (mode used last)
 * - Pad 9 = CC · Pad 10 = chord 1 · Pad 11 = chord 2 · Pad 12 = jam (and it is remembered)
 *   Chord 2 then asks for the key: green blinks fast, press the key's pad within 3 s
 *   (Pad 1 = C ... Pad 12 = B; no press keeps the last key)
 * - At every power-on, green blinks calmly to show the mode: CC 1, chord 1 2, chord 2 3, jam 4
 *   times; normal mode no blinks.
 * - Pad 1 + Pad 4 (2 s) = update mode (ota_recovery.cpp)
 * - Mode, channel, key, jam style and the knob and slider ends are stored and survive power-off
 *   and updates.
 * - The knob is read as it is, with a small dead zone at each end. Its ends are learned by
 *   themselves: after an update, turn it all the way left and right once.
 *
 * MENU (hold the 4 corner pads for 3 s while connected; all notes off first)
 * - Pad 1-8 = channel · Pad 9 = CC · Pad 10 = chord 1 · Pad 11 = chord 2 · Pad 12 = jam
 * - Choosing the mode you are in goes back to normal mode. Chord 2 asks for the key.
 * - The mode chosen here is remembered for the next power-on.
 *
 * PINS
 * - Slider 36 · Knob 39 · LEDs blue 14, green 4
 * - Pads 1-12: 16, 17, 18, 21, 19, 25, 22, 23, 27, 26, 35, 34 (34 also battery sense)
 * ========================================================================================= */

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <Preferences.h>
#include <esp_task_wdt.h>
#include "jam.h"

// Version name, written by the cloud build (version.txt). Readable over Bluetooth.
#if __has_include("build_info.h")
#include "build_info.h"
#endif
#ifndef NMSVE_BUILD
#define NMSVE_BUILD "local-build"
#endif

// --- TUNING ---
const uint8_t SEND_INTERVAL = 12;        // slider CC at most every 12 ms
const uint8_t PAD_DEBOUNCE_MS = 6;       

#define SERVICE_UUID "03b80e5a-ede8-4b33-a751-6ce34ec4c700"
#define CHARACTERISTIC_UUID "7772e5db-3868-4112-a1a9-f2669d106bf3"

const uint8_t PIN_SLIDER = 36;
const uint8_t PIN_ROTARY = 39;
const uint8_t LED_BLUE = 14;
const uint8_t LED_GREEN = 4;
const uint8_t NUM_PADS = 12;
const uint8_t PAD_PINS[NUM_PADS] = { 16, 17, 18, 21, 19, 25, 22, 23, 27, 26, 35, 34 };

Preferences prefs;
uint8_t midiCh = 1;
enum Mode : uint8_t { MODE_NORMAL = 0, MODE_CC = 1, MODE_CHORD1 = 2, MODE_CHORD2 = 3, MODE_JAM = 4 };
uint8_t mode = MODE_NORMAL;           // stored as "lmode": switching on starts in the mode used last
uint8_t chordKey = 0;                 // key for chord mode 2 and jam: 0 = C ... 11 = B (stored as "key")
bool isChordMode() { return mode == MODE_CHORD1 || mode == MODE_CHORD2; }


uint8_t nON, nOFF, sCC;
volatile bool connected = false;      // set by the Bluetooth task, read by loop()

uint8_t currentZone = 0;              // knob zone 0..3: octave (normal mode) or CC page (CC mode)
const uint8_t CC_PAGE[4] = { 101, 14, 26, 38 };   // CC mode: first CC of each page (Pads 1-12 add 0-11)
uint8_t globalVel = 100;

uint8_t padState[NUM_PADS] = { 0 };
uint8_t padOffNote[NUM_PADS] = { 0 };
uint8_t padOffStat[NUM_PADS] = { 0 };
unsigned long padDebounce[NUM_PADS] = { 0 };

// --- ADVERTISING ---
// Fast for 30 s after switching on or after a disconnect (quick reconnect),
// then slow to save battery.
volatile unsigned long advStart = 0;
volatile bool advertisingSlow = false;

bool inMenuMode = false;
bool menuReady = false;
unsigned long menuTimer = 0;

BLECharacteristic *pChar;
uint8_t packet[5] = { 0x80, 0x80, 0x00, 0x00, 0x00 };

// --- MIDI CLOCK SYNC ---
uint8_t clockCount = 0;
volatile unsigned long lastClockBlink = 0;
volatile bool clockBlinkState = false;
// For jam mode: clock ticks counted from the app's Start, and when each beat arrived
volatile uint32_t clkTicks = 0xFFFFFFFF;
volatile uint32_t clkBeatNum = 0, clkBeatUs = 0, clkLastMs = 0;

// --- KNOB ENGINE ---
// Trimmed mean: sort the samples, average the middle half. Removes ADC spikes.
int trimmedMean(int *s, int n) {
  for (int i = 1; i < n; i++) {
    int v = s[i], j = i - 1;
    while (j >= 0 && s[j] > v) { s[j + 1] = s[j]; j--; }
    s[j + 1] = v;
  }
  long sum = 0;
  int a = n / 4, b = n - n / 4;
  for (int i = a; i < b; i++) sum += s[i];
  return (int)(sum / (b - a));
}

// The slider: raw reading 0..4095 -> position -> value 0..127.
// "Dead band" follower: the value follows at once (no catching up);
// tiny jitter inside the dead band is ignored. The range learns itself and is stored.
const float FADER_DEADBAND = 14.0f;     // in ADC steps; small = reactive (a little jitter is OK)

struct Fader {
  const char *keyMin, *keyMax;          // where the range is stored
  float endLow, endHigh;                // part of the travel at each end that always gives 0 / 127
  int kMin = 250, kMax = 3850;          // range in raw ADC steps (widened automatically)
  float pos = -1.0f;                    // position (raw ADC steps)
  uint8_t midi = 0;                     // current value 0..127
  int savedMin = 0, savedMax = 0;       // range as last stored
  unsigned long lastSave = 0, outSince = 0;

  Fader(const char *a, const char *b, float lo, float hi) : keyMin(a), keyMax(b), endLow(lo), endHigh(hi) {}

  void setRange(int lo, int hi) {
    kMin = lo; kMax = hi;
    if (kMax - kMin < 600) { kMin = 250; kMax = 3850; }
    savedMin = kMin; savedMax = kMax;
  }
  void load() { setRange(prefs.getInt(keyMin, 250), prefs.getInt(keyMax, 3850)); }
  void store() { prefs.putInt(keyMin, kMin); prefs.putInt(keyMax, kMax); savedMin = kMin; savedMax = kMax; }

  void update(int raw) {
    if (pos < 0) pos = (float)raw;
    if (raw > pos + FADER_DEADBAND) pos = (float)raw - FADER_DEADBAND;
    else if (raw < pos - FADER_DEADBAND) pos = (float)raw + FADER_DEADBAND;

    // Range widens by itself if it stays beyond the known ends (~0.2 s),
    // so a single glitch can never stretch it
    int p = (int)pos;
    if (p < kMin || p > kMax) {
      if (outSince == 0) outSince = millis() | 1;
      else if (millis() - outSince > 200) {
        if (p < kMin) kMin = p;
        if (p > kMax) kMax = p;
        outSince = 0;
      }
    } else outSince = 0;

    float x = (pos - (float)kMin) / (float)(kMax - kMin);
    x = (x - endLow) / (1.0f - endLow - endHigh);
    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
    float t = x * 127.0f;

    // Hysteresis: only change when clearly past the next step (no flicker)
    if (t > midi + 0.6f || t < midi - 0.6f) midi = (uint8_t)lroundf(t);
    if (t >= 126.5f) midi = 127;
    if (t <= 0.5f) midi = 0;
  }

  // Remember a widened range after power-off (rare write, at most every 30 s)
  void saveIfWider() {
    if (millis() - lastSave < 30000) return;
    if (kMin > savedMin - 20 && kMax < savedMax + 20) return;
    store();
    lastSave = millis();
  }
};

// Knob: read as it is (a few quick readings averaged, nothing smoothed over time).
// Its two ends are learned by itself: the lowest and highest readings the knob stays at (stored,
// so one full turn each way after an update is enough). A small dead zone at each end (5% of that
// range) always gives the end value; the rest is split into 4 equal zones (octaves, CC pages,
// voicings), with a tiny gap at each border so a knob resting on a border does not flip.
const int KNOB_ZONE_GAP = 24;           // ADC steps (0.6% of the full reading)
const int KNOB_END_PCT = 5;             // dead zone at each end, % of the learned range
struct Knob {
  int raw = 0;                          // 0..4095
  uint8_t midi = 0;                     // 0..127
  uint8_t zone = 0;                     // 0..3
  int lo = 4095, hi = 0;                // learned ends (nothing learned yet)
  int savedLo = 4095, savedHi = 0;
  unsigned long outSince = 0, lastSave = 0;

  void load() { lo = prefs.getInt("klo", 4095); hi = prefs.getInt("khi", 0); savedLo = lo; savedHi = hi; }

  void update(int r) {
    raw = r;
    // A reading beyond the known ends for 0.2 s moves that end out (a single glitch never does)
    if (r < lo || r > hi) {
      if (outSince == 0) outSince = millis() | 1;
      else if (millis() - outSince > 200) {
        if (r < lo) lo = r;
        if (r > hi) hi = r;
        outSince = 0;
      }
    } else outSince = 0;
    int a = lo, b = hi;
    if (b - a < 1500) { a = 250; b = 3850; }   // ends not learned yet: a safe guess
    int dz = (b - a) * KNOB_END_PCT / 100;
    a += dz; b -= dz;                          // the part between the dead zones
    int width = b - a, p = r - a;
    int pc = p < 0 ? 0 : (p > width ? width : p);
    midi = (uint8_t)((pc * 127L + width / 2) / width);
    int w = width / 4;
    int cand = pc / w; if (cand > 3) cand = 3;
    // Stay in the current zone while the reading is inside it (or within the tiny gap
    // past its borders); otherwise take the zone the reading is in.
    if (p < zone * w - KNOB_ZONE_GAP || p >= (zone + 1) * w + KNOB_ZONE_GAP) zone = (uint8_t)cand;
  }

  // Remember wider ends after power-off (rare: only when they moved out, at most every 5 s)
  void saveIfWider() {
    if (lo >= savedLo - 20 && hi <= savedHi + 20) return;
    if (millis() - lastSave < 5000) return;
    prefs.putInt("klo", lo); prefs.putInt("khi", hi);
    savedLo = lo; savedHi = hi; lastSave = millis();
  }
};
Knob knob;
// Slider: small 3% end zones
Fader slider("smin", "smax", 0.03f, 0.03f);
uint8_t lastSliderValue = 255;
unsigned long lastSliderSend = 0;

// --- CHORD ENGINE ---
const uint8_t CHORD_VELOCITY = 100;
const uint8_t CHORD_ROOT = 48;          // Pad 1 = C3 (MIDI 48)
#define END 99                          // end of an interval list

// Chord mode 1: 8 colors (slider), intervals in semitones from the root
const int8_t COLORS1[8][7] = {
  { 0, 4, 7, 11, 14, END },        // maj9
  { 0, 4, 7, 9, 14, END },         // 6/9
  { 0, 4, 11, 14, 18, END },       // maj7#11
  { 0, 3, 7, 10, 14, END },        // m9
  { 0, 3, 10, 14, 17, END },       // m11
  { 0, 4, 10, 14, 21, END },       // 13
  { 0, 4, 10, 15, END },           // 7#9
  { 0, 5, 7, 10, 14, END },        // 9sus4
};

// Chord mode 2: chord type for each pad, counted in semitones from the key
enum Q : uint8_t { Q_MAJ, Q_MIN, Q_MIN3, Q_DOM, Q_HDIM };
const uint8_t DEGREE_Q[12] = {
  Q_MAJ,   // I      home
  Q_DOM,   // bII7   jazzy step down to I
  Q_MIN,   // ii
  Q_MAJ,   // bIII   borrowed
  Q_MIN3,  // iii
  Q_MAJ,   // IV
  Q_HDIM,  // #iv m7b5
  Q_DOM,   // V
  Q_MAJ,   // bVI    borrowed
  Q_MIN,   // vi
  Q_DOM,   // bVII   borrowed (gospel)
  Q_HDIM,  // vii m7b5
};
// 5 richness levels (slider) per chord type
const int8_t RICH[5][5][7] = {
  { // Q_MAJ
    { 0, 4, 7, END }, { 0, 4, 7, 11, END }, { 0, 4, 7, 11, 14, END },
    { 0, 4, 11, 14, 21, END }, { 0, 4, 11, 14, 18, END } },
  { // Q_MIN
    { 0, 3, 7, END }, { 0, 3, 7, 10, END }, { 0, 3, 7, 10, 14, END },
    { 0, 3, 10, 14, 17, END }, { 0, 3, 7, 9, 14, END } },
  { // Q_MIN3 (no 9th: it would clash in the key)
    { 0, 3, 7, END }, { 0, 3, 7, 10, END }, { 0, 3, 7, 10, 17, END },
    { 0, 3, 10, 17, 19, END }, { 0, 3, 7, 10, 17, END } },
  { // Q_DOM
    { 0, 4, 7, END }, { 0, 4, 7, 10, END }, { 0, 4, 7, 10, 14, END },
    { 0, 4, 10, 14, 21, END }, { 0, 4, 10, 15, 20, END } },
  { // Q_HDIM (11th instead of 9th: the 9th would clash in the key)
    { 0, 3, 6, END }, { 0, 3, 6, 10, END }, { 0, 3, 6, 10, 17, END },
    { 0, 6, 10, 15, 17, END }, { 0, 3, 6, 9, END } },
};

uint8_t colorZone = 0;                  // slider zone in chord modes
uint8_t voicingZone = 0;                // knob zone in chord modes
uint8_t chordNotes[12][8];              // notes each pad is holding
uint8_t chordLen[12] = { 0 };
uint8_t noteRef[128] = { 0 };           // how many pads hold each note (shared notes)

// Zone 0..n-1 from a 0..127 value, with a little overlap so it never flickers
uint8_t zoneOf(uint8_t m, uint8_t n, uint8_t cur) {
  if (cur >= n) cur = n - 1;
  float w = 128.0f / n;
  uint8_t cand = (uint8_t)(m / w); if (cand >= n) cand = n - 1;
  if (cand > cur && m >= cand * w + 3) return cand;
  if (cand < cur && m <= (cand + 1) * w - 4) return cand;
  return cur;
}

// Build the chord for a pad: notes[] (sorted), returns how many
uint8_t buildChord(uint8_t pad, uint8_t *notes) {
  const int8_t *iv;
  if (mode == MODE_CHORD1) iv = COLORS1[colorZone < 8 ? colorZone : 7];
  else iv = RICH[DEGREE_Q[(pad + 12 - chordKey) % 12]][colorZone < 5 ? colorZone : 4];

  int root = CHORD_ROOT + pad;
  int n[8]; uint8_t len = 0;
  for (uint8_t k = 0; k < 7 && iv[k] != END; k++) n[len++] = root + iv[k];

  // Voicing (knob): 0 close · 1 inverted (lowest note up an octave)
  //                 2 open (drop-2: second-highest note down an octave) · 3 open + bass note
  if (voicingZone == 1) n[0] += 12;
  if (voicingZone >= 2 && len >= 3) n[len - 2] -= 12;
  for (uint8_t i = 1; i < len; i++) {           // sort (insertion)
    int v = n[i], j = i - 1;
    while (j >= 0 && n[j] > v) { n[j + 1] = n[j]; j--; }
    n[j + 1] = v;
  }
  if (voicingZone == 3) {                        // deep bass note below everything
    int bass = root - 12;
    while (bass >= n[0]) bass -= 12;
    for (int i = len; i > 0; i--) n[i] = n[i - 1];
    n[0] = bass; len++;
  }
  uint8_t out = 0;
  for (uint8_t i = 0; i < len; i++) if (n[i] >= 0 && n[i] <= 127) notes[out++] = (uint8_t)n[i];
  return out;
}

// --- BLE CALLBACKS ---
class NMSVEServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *pS) {
    connected = true;
  }
  void onDisconnect(BLEServer *pS) {
    connected = false;
    BLEAdvertising *pAdv = pS->getAdvertising();
    pAdv->setMinInterval(0x20); pAdv->setMaxInterval(0x40);  // fast again
    advStart = millis();
    advertisingSlow = false;
    pAdv->start();
  }
};

void handleSmartAdvertising() {
  if (connected || advertisingSlow) return;
  if (millis() - advStart > 30000) {
    BLEAdvertising *pAdv = BLEDevice::getAdvertising();
    pAdv->stop();
    pAdv->setMinInterval(0x320); // ~500ms
    pAdv->setMaxInterval(0x640); // ~1s
    pAdv->start();
    advertisingSlow = true;
  }
}

class NMSVECharacteristicCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pC) {
    // BLE-MIDI packet: [header] then [timestamp][status] pairs (+ data bytes).
    // Only real status bytes count as clock, never timestamp bytes.
    std::string rx = pC->getValue();
    size_t len = rx.length();
    for (size_t i = 1; i < len; i++) {
      uint8_t b = (uint8_t)rx[i];
      if (!(b & 0x80)) continue;                    // data byte
      if (i + 1 < len && ((uint8_t)rx[i + 1] & 0x80)) {
        i++;                                        // b was a timestamp; next is the status
        uint8_t st = (uint8_t)rx[i];
        if (st == 0xF8) {
          uint32_t tk = clkTicks + 1;
          clkTicks = tk;
          clkLastMs = millis();
          if (tk % 24 == 0) { clkBeatUs = micros(); clkBeatNum = tk / 24; }
          if (++clockCount >= 24) {
            clockCount = 0;
            lastClockBlink = millis();
            clockBlinkState = true;
          }
        } else if (st == 0xFA) {                    // Start: the next tick is beat 1
          clkTicks = 0xFFFFFFFF;
          clockCount = 23;
        }
      }
    }
  }
};

class NMSVESecurity : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() { return 0; }
  void onPassKeyNotify(uint32_t pass_key) {}
  bool onConfirmPIN(uint32_t pass_key) { return true; }
  bool onSecurityRequest() { return true; }
  void onAuthenticationComplete(esp_ble_auth_cmpl_t cmpl) {}
};

// --- HELPER: READ PADS ---
uint8_t readPad(uint8_t i) {
  return digitalRead(PAD_PINS[i]);
}

void sendMidi(uint8_t stat, uint8_t d1, uint8_t d2) {
  if (!connected || stat < 0x80) return;  // never send an invalid message
  // Real BLE-MIDI timestamp (13-bit millisecond clock)
  uint16_t ts = millis() & 0x1FFF;
  packet[0] = 0x80 | (ts >> 7);
  packet[1] = 0x80 | (ts & 0x7F);
  packet[2] = stat;
  packet[3] = d1;
  packet[4] = d2;
  pChar->setValue(packet, 5);
  pChar->notify();
}

// Several notes in few Bluetooth packets (4 complete messages per packet, fits any connection)
void sendNotes(uint8_t stat, const uint8_t *notes, uint8_t len, uint8_t vel) {
  if (!connected || len == 0) return;
  uint8_t buf[17];
  uint8_t i = 0;
  while (i < len) {
    uint16_t ts = millis() & 0x1FFF;
    uint8_t b = 0;
    buf[b++] = 0x80 | (ts >> 7);
    for (uint8_t k = 0; k < 4 && i < len; k++, i++) {
      buf[b++] = 0x80 | (ts & 0x7F);
      buf[b++] = stat; buf[b++] = notes[i]; buf[b++] = vel;
    }
    pChar->setValue(buf, b);
    pChar->notify();
  }
}

void playChord(uint8_t pad) {
  uint8_t notes[8], on[8], cnt = 0;
  uint8_t len = buildChord(pad, notes);
  for (uint8_t i = 0; i < len; i++) {
    if (noteRef[notes[i]]++ == 0) on[cnt++] = notes[i];   // already sounding from another pad: keep it
  }
  memcpy(chordNotes[pad], notes, len); chordLen[pad] = len;
  sendNotes(nON, on, cnt, CHORD_VELOCITY);
}

void releaseChord(uint8_t pad) {
  uint8_t off[8], cnt = 0;
  for (uint8_t i = 0; i < chordLen[pad]; i++) {
    uint8_t nt = chordNotes[pad][i];
    if (noteRef[nt] > 0 && --noteRef[nt] == 0) off[cnt++] = nt;  // only when no other pad holds it
  }
  chordLen[pad] = 0;
  sendNotes(nOFF, off, cnt, 0);
}

void jamStop();

void triggerPanic() {
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (padState[i] != HIGH) continue;
    if (chordLen[i]) releaseChord(i);
    else sendMidi(padOffStat[i], padOffNote[i], 0);
  }
  memset(noteRef, 0, sizeof(noteRef));
  jamStop();
  sendMidi(sCC, 123, 0);
}

// --- JAM MODE GLUE ---
jam::Engine jamEng;
uint32_t jamPressNo[7] = { 0 };          // chord pads 1-7: when each was pressed (0 = not held)
uint32_t jamPressCtr = 0;
uint32_t jamStep = 0;                   // next 16th step of the beat grid
uint32_t jamNextUs = 0;                 // when it is due
uint32_t jamStepUs = 166667;            // 16th length (90 BPM until the app sends a clock or taps come)
uint32_t jamLastBeat = 0xFFFFFFFF;
uint32_t jamBeatHist[8], jamBeatHistNum[8];   // the last 8 beats: tempo over 2 bars is steady
uint8_t jamBeatHistN = 0;
bool jamBeatLed = false;
const int32_t JAM_LEAD_US = 10000;      // play 10 ms early on a clock (Bluetooth delay both ways)
// Pad 8: held = knob chooses the key, slider the style; a short tap = tap tempo (no clock only)
bool jamSetHeld = false, jamSetUsed = false;
uint8_t jamSetKnob0 = 0, jamSetSlider0 = 0, jamKeyZone = 0, jamStyleZone = 0;
bool jamKeyActive = false, jamStyleActive = false;
unsigned long jamSetDownMs = 0;
uint32_t jamTapUs[4];
uint8_t jamTapN = 0;
// What the player gets from knob and slider. After pad 8 they stay where they were until moved.
uint8_t jamHead = 40, jamHands = 40;
bool jamKnobFrozen = false, jamSliderFrozen = false;
uint8_t jamFrozenKnob = 0, jamFrozenSlider = 0;

bool jamClockOn() { return millis() - clkLastMs < 1500; }

// Notes that happen together go out together (up to 4 per Bluetooth message)
uint8_t jamBuf[4][3];
uint8_t jamBufN = 0;

void jamFlush() {
  if (!jamBufN) return;
  if (connected) {
    uint8_t buf[17], b = 0;
    uint16_t ts = millis() & 0x1FFF;
    buf[b++] = 0x80 | (ts >> 7);
    for (uint8_t k = 0; k < jamBufN; k++) {
      buf[b++] = 0x80 | (ts & 0x7F);
      buf[b++] = jamBuf[k][0]; buf[b++] = jamBuf[k][1]; buf[b++] = jamBuf[k][2];
    }
    pChar->setValue(buf, b);
    pChar->notify();
  }
  jamBufN = 0;
}

void jamOut(uint8_t n, uint8_t v) {
  if (jamBufN == 4) jamFlush();
  jamBuf[jamBufN][0] = v ? nON : nOFF; jamBuf[jamBufN][1] = n; jamBuf[jamBufN][2] = v;
  jamBufN++;
}

// The chord pad pressed last (of those still held) is home; -1 = none held
int8_t jamHome() {
  int8_t best = -1; uint32_t bn = 0;
  for (uint8_t i = 0; i < 7; i++) if (jamPressNo[i] > bn) { bn = jamPressNo[i]; best = i; }
  return best;
}

void jamPadDown(uint8_t i) {
  if (i < 7) {
    // First chord pad without a clock: the grid starts here, so the press is the downbeat
    if (jamHome() < 0 && !jamEng.isPlaying() && !jamClockOn()) {
      jamStep = (jamStep + 15) & ~15u;
      jamNextUs = micros();
    }
    jamPressNo[i] = ++jamPressCtr;
  } else if (i == 7) {
    jamSetHeld = true; jamSetUsed = false; jamKeyActive = jamStyleActive = false;
    jamSetKnob0 = knob.midi; jamSetSlider0 = slider.midi;
    jamKeyZone = jamEng.getKey(); jamStyleZone = jamEng.getStyle();
    jamSetDownMs = millis();
    if (!jamClockOn()) {                         // tap tempo: 2 or more taps set the beat
      uint32_t now = micros();
      if (jamTapN && now - jamTapUs[jamTapN - 1] > 2000000) jamTapN = 0;
      if (jamTapN == 4) { for (uint8_t k = 0; k < 3; k++) jamTapUs[k] = jamTapUs[k + 1]; jamTapN = 3; }
      jamTapUs[jamTapN++] = now;
    }
  } else {
    jamEng.move(i - 8);                          // pads 9-12: surprise, turnaround, walk-up, fill
  }
}

void jamPadUp(uint8_t i) {
  if (i < 7) jamPressNo[i] = 0;
  else if (i == 7 && jamSetHeld) {
    jamSetHeld = false;
    if (jamSetUsed) {                            // key or style chosen: keep them, freeze the controls
      if (prefs.getUChar("key", 0) != jamEng.getKey()) { chordKey = jamEng.getKey(); prefs.putUChar("key", chordKey); }
      if (prefs.getUChar("jstyle", 0) != jamEng.getStyle()) prefs.putUChar("jstyle", jamEng.getStyle());
      jamTapN = 0;
    } else if (millis() - jamSetDownMs >= 400) {
      jamTapN = 0;                               // held, nothing chosen: not a tap
    } else if (!jamClockOn() && jamTapN >= 2) {
      uint32_t beat = (jamTapUs[jamTapN - 1] - jamTapUs[0]) / (jamTapN - 1);
      if (beat >= 333333 && beat <= 1000000) jamStepUs = beat / 4;   // 60-180 BPM
    }
    if (jamKeyActive) { jamKnobFrozen = true; jamFrozenKnob = knob.midi; }
    if (jamStyleActive) { jamSliderFrozen = true; jamFrozenSlider = slider.midi; }
  }
}

// Knob and slider (from handleRotary): pad 8 held = key and style, else head and hands
void jamControls() {
  uint8_t k = knob.midi, s = slider.midi;
  if (jamSetHeld) {
    if (!jamKeyActive && abs((int)k - (int)jamSetKnob0) > 6) jamKeyActive = true;
    if (!jamStyleActive && abs((int)s - (int)jamSetSlider0) > 6) jamStyleActive = true;
    if (jamKeyActive) {
      uint8_t z = zoneOf(k, 12, jamKeyZone);
      if (z != jamEng.getKey() || !jamSetUsed) { jamEng.setKey(z); jamEng.preview(millis()); }
      jamKeyZone = z; jamSetUsed = true;
    }
    if (jamStyleActive) {
      uint8_t z = zoneOf(s, jam::NSTYLE, jamStyleZone);
      if (z != jamEng.getStyle() || !jamSetUsed) { jamEng.setStyle(z); jamEng.preview(millis()); }
      jamStyleZone = z; jamSetUsed = true;
    }
    return;
  }
  if (jamKnobFrozen && abs((int)k - (int)jamFrozenKnob) > 6) jamKnobFrozen = false;
  if (jamSliderFrozen && abs((int)s - (int)jamFrozenSlider) > 6) jamSliderFrozen = false;
  if (!jamKnobFrozen) jamHead = k;
  if (!jamSliderFrozen) jamHands = s;
}

void jamTick() {
  uint32_t nowUs = micros();
  // Follow the app's tempo: smooth the beat length, gently pull the grid onto its beats
  uint32_t b = clkBeatNum, bUs = clkBeatUs;
  if (b != jamLastBeat && jamClockOn()) {
    bool snap = false;
    if (jamLastBeat == 0xFFFFFFFF || b <= jamLastBeat || b - jamLastBeat > 4) jamBeatHistN = 0;   // start / gap
    uint8_t slot = jamBeatHistN < 8 ? jamBeatHistN : 7;
    if (jamBeatHistN >= 8) for (uint8_t i = 0; i < 7; i++) { jamBeatHist[i] = jamBeatHist[i + 1]; jamBeatHistNum[i] = jamBeatHistNum[i + 1]; }
    jamBeatHist[slot] = bUs; jamBeatHistNum[slot] = b;
    if (jamBeatHistN < 8) jamBeatHistN++;
    if (jamBeatHistN >= 2) {
      uint8_t last = jamBeatHistN - 1;
      // newest two beats tell a tempo change quickly, the whole history tells it precisely
      float quick = (float)(jamBeatHist[last] - jamBeatHist[last - 1]) / (float)(jamBeatHistNum[last] - jamBeatHistNum[last - 1]) / 4.0f;
      float steady = (float)(jamBeatHist[last] - jamBeatHist[0]) / (float)(jamBeatHistNum[last] - jamBeatHistNum[0]) / 4.0f;
      float cur = (float)jamStepUs;
      if (quick > 40000.0f && quick < 500000.0f && (quick > cur * 1.12f || quick < cur * 0.88f) &&
          jamBeatHistN >= 3) {
        // clearly a new tempo (two beats agree): jump, and forget the old beats
        float q2 = (float)(jamBeatHist[last - 1] - jamBeatHist[last - 2]) / (float)(jamBeatHistNum[last - 1] - jamBeatHistNum[last - 2]) / 4.0f;
        if (q2 > quick * 0.85f && q2 < quick * 1.15f) {
          jamStepUs = (uint32_t)((quick + q2) * 0.5f);
          jamBeatHist[0] = jamBeatHist[last - 1]; jamBeatHistNum[0] = jamBeatHistNum[last - 1];
          jamBeatHist[1] = jamBeatHist[last]; jamBeatHistNum[1] = jamBeatHistNum[last];
          jamBeatHistN = 2;
          snap = true;                          // and line the grid up with this beat
        }
      } else if (steady > 40000.0f && steady < 500000.0f) {
        jamStepUs = (uint32_t)(cur + (steady - cur) * 0.5f);
      }
    }
    jamLastBeat = b;
    int32_t want = (int32_t)(bUs - JAM_LEAD_US);
    int64_t predicted = (int64_t)(int32_t)jamNextUs + (int64_t)(int32_t)(b * 4 - jamStep) * (int64_t)jamStepUs;
    int64_t err = (int64_t)want - predicted;
    int64_t stepLen = jamStepUs;
    if (snap || err > stepLen * 4 || err < -stepLen * 4) {
      // far off: line up on the beat; behind by under a 16th: skip notes rather than replay them
      uint32_t now0 = micros();
      jamStep = b * 4; jamNextUs = (uint32_t)want;
      while ((int32_t)(now0 - jamNextUs) > (int32_t)(stepLen / 2)) { jamStep++; jamNextUs += jamStepUs; }
    }
    else if (err > stepLen || err < -stepLen) jamNextUs += (int32_t)(err / 2);
    else jamNextUs += (int32_t)(err / 3);
  }
  // Far behind (after the menu, a reconnect): skip ahead quietly instead of rushing
  int32_t behind = (int32_t)(nowUs - jamNextUs);
  if (behind > (int32_t)jamStepUs * 2) {
    uint32_t k = (uint32_t)behind / jamStepUs;
    jamStep += k; jamNextUs += k * jamStepUs;
  }
  // Steps that are due
  jamEng.setHome(jamHome());
  uint8_t guard = 0;
  while ((int32_t)(nowUs - jamNextUs) >= 0 && guard++ < 4) {
    jamEng.setControls(jamHead, jamHands);
    jamEng.step(jamStep, millis(), jamStepUs / 1000.0f);
    jamBeatLed = jamEng.isPlaying() && (jamStep & 3) == 0;
    jamStep++;
    jamNextUs += jamStepUs;
  }
  if ((int32_t)(nowUs - (jamNextUs - jamStepUs)) > (int32_t)(jamStepUs / 3)) jamBeatLed = false;
  jamEng.service(millis());
  jamFlush();
}

void jamStop() {
  jamEng.stopAll();
  jamFlush();
  memset(jamPressNo, 0, sizeof(jamPressNo));
  jamSetHeld = false; jamKnobFrozen = jamSliderFrozen = false; jamTapN = 0;
}

// Power-on: choose the key (chord mode 2). Green blinks fast; no press keeps the key.
void chooseKeyAtStart() {
  unsigned long t0 = millis();
  while (millis() - t0 < 10000) {               // first let go of the mode pad
    esp_task_wdt_reset();
    bool any = false;
    for (uint8_t i = 0; i < NUM_PADS; i++) if (readPad(i) == HIGH) any = true;
    if (!any) break;
    delay(10);
  }
  delay(50);
  t0 = millis();
  while (millis() - t0 < 3000) {
    esp_task_wdt_reset();
    digitalWrite(LED_GREEN, (millis() / 100) % 2);
    for (uint8_t i = 0; i < NUM_PADS; i++) {
      if (readPad(i) == HIGH) {
        chordKey = i; prefs.putUChar("key", i);
        digitalWrite(LED_GREEN, HIGH); delay(300);
        t0 = millis() - 3000;                   // done
        break;
      }
    }
    delay(5);
  }
  digitalWrite(LED_GREEN, LOW);
}

void setup() {
  delay(500);
  setCpuFrequencyMhz(240);  // full speed: fastest knob response
  esp_task_wdt_init(5, true);
  esp_task_wdt_add(NULL);

  for (uint8_t i = 0; i < NUM_PADS; i++) pinMode(PAD_PINS[i], INPUT);
  pinMode(LED_BLUE, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  digitalWrite(LED_BLUE, HIGH); digitalWrite(LED_GREEN, HIGH);
  delay(400);
  digitalWrite(LED_BLUE, LOW); digitalWrite(LED_GREEN, LOW);

  prefs.begin("nmsve", false);
  
  chordKey = prefs.getUChar("key", 0) % 12;

  // Pad 9-12 = mode, and it is remembered. Nothing held = the mode from last time.
  mode = prefs.getUChar("lmode", MODE_NORMAL);
  if (mode > MODE_JAM) mode = MODE_NORMAL;
  int8_t pick = -1;
  if (readPad(8) == HIGH) pick = MODE_CC;
  else if (readPad(9) == HIGH) pick = MODE_CHORD1;
  else if (readPad(10) == HIGH) pick = MODE_CHORD2;
  else if (readPad(11) == HIGH) pick = MODE_JAM;
  if (pick >= 0) {
    mode = (uint8_t)pick;
    prefs.putUChar("lmode", mode);
  }
  // Which mode it is: calm green blinks (CC 1, chord 1 2, chord 2 3, jam 4; normal none)
  uint8_t blinks = mode == MODE_CC ? 1 : mode == MODE_CHORD1 ? 2 : mode == MODE_CHORD2 ? 3 : mode == MODE_JAM ? 4 : 0;
  if (blinks) delay(300);
  for (uint8_t i = 0; i < blinks; i++) {
    digitalWrite(LED_GREEN, HIGH); delay(200); digitalWrite(LED_GREEN, LOW); delay(350);
  }
  if (pick == MODE_CHORD2) chooseKeyAtStart();  // chord 2 picked now: choose the key
  if (pick < 0) {
    for (uint8_t i = 0; i < 8; i++) {
      if (readPad(i) == HIGH) {
        midiCh = i + 1;
        prefs.putUChar("ch", midiCh);
        break;
      }
    }
  }

  // Remove settings left over from older versions (old knob ranges and modes, unused)
  const char *oldKeys[] = { "min", "max", "kmin", "kmax", "vmin", "vmax", "rmin", "rmax", "z4cc", "ccmode", "mode" };
  for (const char *k : oldKeys) if (prefs.isKey(k)) prefs.remove(k);

  midiCh = prefs.getUChar("ch", 1);
  knob.load();
  slider.load();

  nON = 0x90 + (midiCh - 1);
  nOFF = 0x80 + (midiCh - 1);
  sCC = 0xB0 + (midiCh - 1);

  jamEng.out = jamOut;
  jamEng.seed(esp_random());
  jamEng.setKey(chordKey);
  jamEng.setStyle(prefs.getUChar("jstyle", 0) % jam::NSTYLE);
  jamNextUs = micros();

  advStart = millis();

  BLEDevice::init("NMSVE");
  BLEDevice::setPower(ESP_PWR_LVL_P9); 
  
  BLEServer *pS = BLEDevice::createServer();
  pS->setCallbacks(new NMSVEServerCB());
  
  // Pairing (bonding): the iPad remembers the controller and reconnects by itself
  BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT);
  BLEDevice::setSecurityCallbacks(new NMSVESecurity());
  BLESecurity *pSecurity = new BLESecurity();
  pSecurity->setAuthenticationMode(ESP_LE_AUTH_BOND);
  pSecurity->setCapability(ESP_IO_CAP_NONE);
  pSecurity->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  pSecurity->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);

  BLEService *pDIS = pS->createService(BLEUUID((uint16_t)0x180A));
  pDIS->createCharacteristic(BLEUUID((uint16_t)0x2A29), BLECharacteristic::PROPERTY_READ)->setValue("NMSVE");
  pDIS->createCharacteristic(BLEUUID((uint16_t)0x2A24), BLECharacteristic::PROPERTY_READ)->setValue(NMSVE_BUILD);
  pDIS->start();

  BLEService *pServ = pS->createService(SERVICE_UUID);
  pChar = pServ->createCharacteristic(CHARACTERISTIC_UUID, 
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pChar->setCallbacks(new NMSVECharacteristicCB());
  pChar->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED);
  pChar->addDescriptor(new BLE2902());
  pServ->start();

  BLEAdvertising *pAdv = BLEDevice::getAdvertising();
  BLEAdvertisementData oAdvData;
  oAdvData.setFlags(0x06);
  oAdvData.setCompleteServices(BLEUUID(SERVICE_UUID));
  pAdv->setAdvertisementData(oAdvData);
  BLEAdvertisementData oScanData;
  oScanData.setName("NMSVE");
  pAdv->setScanResponseData(oScanData);
  pAdv->setScanResponse(true);
  pAdv->setMinPreferred(0x06); pAdv->setMaxPreferred(0x12);
  pAdv->setMinInterval(0x20); pAdv->setMaxInterval(0x40);
  pAdv->start();
}

void loop() {
  esp_task_wdt_reset();

  if (!connected) {
    handleSmartAdvertising();
    if (jamEng.isPlaying()) { jamEng.silentReset(); jamBufN = 0; }   // notes can't be sent: forget them
    digitalWrite(LED_BLUE, (millis() / 1000) % 2);
    delay(20);  // nothing to do while waiting: save battery
  } else {
    if (!inMenuMode) {
      if (clockBlinkState) {
        digitalWrite(LED_BLUE, LOW); 
        if (millis() - lastClockBlink > 50) clockBlinkState = false;
      } else {
        digitalWrite(LED_BLUE, HIGH);
      }

      // handleButtons() runs inside handleRotary(), between knob readings
      handleRotary();
      checkCornerMenu();
    } else {
      handleMenuMode();
    }
    delay(1);   // short breather
  }
}

void handleButtons() {
  bool changed[NUM_PADS] = { false };
  uint8_t nextStates[NUM_PADS];

  // 1. Scan all pads for changes (debounced)
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    nextStates[i] = readPad(i);
    if (millis() - padDebounce[i] > PAD_DEBOUNCE_MS) {
      if (nextStates[i] != padState[i]) {
        changed[i] = true;
        padDebounce[i] = millis();
      }
    }
  }

  // 2. Releases first (note offs), so no note can hang
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (changed[i] && nextStates[i] == LOW) {
      if (chordLen[i]) releaseChord(i);
      else sendMidi(padOffStat[i], padOffNote[i], 0);
      if (mode == MODE_JAM) jamPadUp(i);
      padState[i] = LOW;
    }
  }

  // 3. Presses (note ons)
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (changed[i] && nextStates[i] == HIGH) {
      if (mode == MODE_JAM) {
        padOffStat[i] = 0;                       // the player plays; the pads steer it
        jamPadDown(i);
      } else if (isChordMode()) {
        padOffStat[i] = 0;
        playChord(i);
      } else if (mode == MODE_CC) {
        // CC mode: momentary CC (127 now, 0 on release), 4 pages of 12 chosen by the knob
        padOffStat[i] = sCC; padOffNote[i] = CC_PAGE[currentZone & 3] + i;
        sendMidi(sCC, padOffNote[i], 127);
      } else {
        // Velocity = current slider value
        // Lowest octave: Pad 1 = MIDI 24 (C1); each knob zone one octave higher
        padOffStat[i] = nOFF; padOffNote[i] = 24 + (currentZone * 12) + i;
        sendMidi(nON, padOffNote[i], globalVel);
      }
      padState[i] = HIGH;
    }
  }

  if (mode == MODE_JAM) jamTick();
}

void handleRotary() {
  // Knob: 8 quick readings, plain average (pads checked in between: low pad latency)
  long sum = 0;
  for (int block = 0; block < 4; block++) {
    for (int i = 0; i < 2; i++) {
      sum += analogRead(PIN_ROTARY);
      delayMicroseconds(20);
    }
    handleButtons();
  }
  knob.update((int)(sum / 8));
  knob.saveIfWider();

  // Slider: 16 samples
  int s[16];
  for (int i = 0; i < 16; i++) { s[i] = analogRead(PIN_SLIDER); delayMicroseconds(20); }
  slider.update(trimmedMean(s, 16));
  if (slider.midi == lastSliderValue) slider.saveIfWider();

  if (mode == MODE_JAM) {
    // Jam mode: knob = the head, slider = the hands (pad 8 held: key and style). Nothing is sent.
    jamControls();
    digitalWrite(LED_GREEN, jamSetHeld ? HIGH : jamBeatLed);
    lastSliderValue = slider.midi;
    return;
  }

  if (isChordMode()) {
    // Chord modes: slider = color / richness, knob = voicing. Nothing is sent.
    digitalWrite(LED_GREEN, LOW);
    colorZone = zoneOf(slider.midi, mode == MODE_CHORD1 ? 8 : 5, colorZone);
    voicingZone = knob.zone;
    lastSliderValue = slider.midi;
    return;
  }

  // Normal mode: knob = octave. CC mode: knob = page. Green LED on in zones 1 and 3.
  currentZone = knob.zone;
  digitalWrite(LED_GREEN, (currentZone == 0 || currentZone == 2));

  // Slider = velocity and CC 100 (while a pad is held: that pad's own CC)
  uint8_t v = slider.midi;
  globalVel = v < 1 ? 1 : v;
  if (v != lastSliderValue && millis() - lastSliderSend > SEND_INTERVAL) {
    int act = -1;
    for (uint8_t i = 0; i < NUM_PADS; i++) if (padState[i] == HIGH) { act = i; break; }
    if (act != -1) sendMidi(sCC, 50 + act + (currentZone * 12), v);
    else sendMidi(sCC, 100, v);
    lastSliderValue = v; lastSliderSend = millis();
  }
}

void checkCornerMenu() {
  if (readPad(0) && readPad(3) && readPad(8) && readPad(11)) {
    if (menuTimer == 0) menuTimer = millis();
    if (millis() - menuTimer > 3000) { triggerPanic(); inMenuMode = true; menuReady = false; menuTimer = 0; }
  } else { menuTimer = 0; }
}

bool keyStep = false;                   // menu: waiting for the key (after Pad 11)
unsigned long keyStepStart = 0;

void setMode(uint8_t m) {
  if (m == mode) m = MODE_NORMAL;               // choosing the mode you are in = back to normal
  jamStop();
  mode = m;
  prefs.putUChar("lmode", mode);                // remembered for the next power-on
  lastSliderValue = 255;                        // send the slider position right away
}

void handleMenuMode() {
  bool anyPressed = false;
  for (uint8_t i = 0; i < NUM_PADS; i++) if (readPad(i) == HIGH) anyPressed = true;

  if (keyStep) {
    // Choose the key (chord mode 2): green blinks fast
    digitalWrite(LED_BLUE, LOW); digitalWrite(LED_GREEN, (millis() / 100) % 2);
    if (!menuReady) { if (!anyPressed) { menuReady = true; keyStepStart = millis(); } return; }
    for (uint8_t i = 0; i < NUM_PADS; i++) {
      if (readPad(i) == HIGH) { chordKey = i; prefs.putUChar("key", i); jamEng.setKey(i); keyStep = false; exitMenu(); return; }
    }
    if (millis() - keyStepStart > 3000) { keyStep = false; exitMenu(); }   // keep the key
    return;
  }

  digitalWrite(LED_BLUE, (millis() / 250) % 2); digitalWrite(LED_GREEN, !((millis() / 250) % 2));
  if (!menuReady) { if (!anyPressed) menuReady = true; return; }
  for (uint8_t i = 0; i < 8; i++) {
    if (readPad(i) == HIGH) {
      midiCh = i + 1; prefs.putUChar("ch", midiCh);
      nON = 0x90 + (midiCh - 1); nOFF = 0x80 + (midiCh - 1); sCC = 0xB0 + (midiCh - 1);
      exitMenu(); return;
    }
  }
  if (readPad(8) == HIGH) { setMode(MODE_CC); exitMenu(); return; }
  if (readPad(9) == HIGH) { setMode(MODE_CHORD1); exitMenu(); return; }
  if (readPad(10) == HIGH) {
    setMode(MODE_CHORD2);
    if (mode == MODE_NORMAL) { exitMenu(); return; }
    keyStep = true; menuReady = false; return;   // chord 2: choose the key
  }
  if (readPad(11) == HIGH) { setMode(MODE_JAM); exitMenu(); return; }   // jam: key and style on pad 8
}

void exitMenu() {
  inMenuMode = false; digitalWrite(LED_BLUE, HIGH); digitalWrite(LED_GREEN, LOW);
  // Pads still held from the menu: mark as pressed, but send nothing on release
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    padState[i] = readPad(i);
    if (padState[i] == HIGH) { padOffStat[i] = 0; chordLen[i] = 0; }
  }
  delay(200);
}
