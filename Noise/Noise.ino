/* =========================================================================================
 * NMSVE "Noise Machine" - BLE MIDI controller firmware
 * Hardware: DFRobot FireBeetle ESP32-WROOM-32 · ESP32 Arduino Core 2.0.17
 * Version name and change list: version.txt and README.md (built by GitHub Actions)
 * =========================================================================================
 * PLAYING (one mode at a time, chosen at power-on or in the menu)
 * NORMAL MODE
 * - 12 pads send notes. Knob = 4 zones (octaves 1-4). Green LED on in zones 1 and 3.
 * - Slider = velocity for all pads and CC 100. While a pad is held: CC 50 + pad + zone*12.
 * CC MODE (green LED steadily on)
 * - Pads = CC 101-112, momentary (127 on press, 0 on release).
 * - Slider = CC 100 (while a pad is held: CC 50 + pad). Knob = CC 113.
 * CHORD MODE 1 "free colors" (green LED off)
 * - Pad = root note (C..B). Slider = 8 chord colors. Knob = 4 voicings.
 * CHORD MODE 2 "always fits" (green LED off)
 * - Pad = chord that fits the key. Slider = 5 richness levels. Knob = 4 voicings.
 * - Chords play at velocity 100. Slider and knob send nothing in chord modes.
 * - Blue LED: blinking = not connected, on = connected (short blink every beat of MIDI clock).
 *
 * POWER-ON (hold while switching on)
 * - Pad 1-8 = MIDI channel 1-8 · Pad 9 = normal · Pad 10 = chord 1 · Pad 11 = chord 2 · Pad 12 = CC
 *   (green blinks 1/2/3/4 times = normal/chord 1/chord 2/CC)
 * - Pad 9 + Pad 12 = knob calibration (15 s) · Pad 1 + Pad 4 (2 s) = update mode (ota_recovery.cpp)
 * - All settings are stored and survive power-off and updates.
 *
 * MENU (hold the 4 corner pads for 3 s while connected; all notes off first)
 * - Pad 1-8 = channel · Pad 9 = normal · Pad 10 = chord 1 · Pad 12 = CC
 * - Pad 11 = chord 2, then press the pad of the key (green blinks fast; 3 s without a press keeps the key)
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

// Version name, written by the cloud build (version.txt). Readable over Bluetooth.
#if __has_include("build_info.h")
#include "build_info.h"
#endif
#ifndef NMSVE_BUILD
#define NMSVE_BUILD "local-build"
#endif

// --- TUNING ---
const uint8_t SEND_INTERVAL = 12;        // knob / slider CC at most every 12 ms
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
enum Mode : uint8_t { MODE_NORMAL = 0, MODE_CC = 1, MODE_CHORD1 = 2, MODE_CHORD2 = 3 };
uint8_t mode = MODE_NORMAL;           // stored as "mode"
uint8_t chordKey = 0;                 // chord mode 2 key: 0 = C ... 11 = B (stored as "key")
bool isChordMode() { return mode == MODE_CHORD1 || mode == MODE_CHORD2; }


uint8_t nON, nOFF, sCC;
volatile bool connected = false;      // set by the Bluetooth task, read by loop()

uint8_t lastKnobValue = 255;
unsigned long lastKnobSend = 0;
uint8_t currentZone = 0;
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

// A "fader" (knob or slider): raw reading 0..4095 -> position -> value 0..127.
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

// Knob: 0 / 127 reached 5% before each end (the knob creeps at its ends)
Fader knob("rmin", "rmax", 0.05f, 0.05f);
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
        if ((uint8_t)rx[i] == 0xF8 && ++clockCount >= 24) {
          clockCount = 0;
          lastClockBlink = millis();
          clockBlinkState = true;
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

void triggerPanic() {
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (padState[i] != HIGH) continue;
    if (chordLen[i]) releaseChord(i);
    else sendMidi(padOffStat[i], padOffNote[i], 0);
  }
  memset(noteRef, 0, sizeof(noteRef));
  sendMidi(sCC, 123, 0);
}

void runCalibration() {
  // Spike-free readings (trimmed mean), raw ADC steps
  int tMin = 10000, tMax = 0;
  int s[16];
  unsigned long start = millis();
  while (millis() - start < 15000) {
    esp_task_wdt_reset();
    digitalWrite(LED_BLUE, (millis() / 50) % 2);
    for (int i = 0; i < 16; i++) { s[i] = analogRead(PIN_ROTARY); delayMicroseconds(100); }
    int v = trimmedMean(s, 16);
    if (v < tMin) tMin = v;
    if (v > tMax) tMax = v;
    delay(5);
  }
  int m = (tMax - tMin) / 66;  // 1.5% inward at both ends
  knob.setRange(tMin + m, tMax - m);
  knob.store();
  knob.pos = -1.0f;
  digitalWrite(LED_BLUE, LOW);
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
  
  // Older versions stored only "CC mode on/off": carry it over once
  if (prefs.isKey("ccmode")) {
    if (!prefs.isKey("mode")) prefs.putUChar("mode", prefs.getBool("ccmode", false) ? MODE_CC : MODE_NORMAL);
    prefs.remove("ccmode");
  }

  int8_t pick = -1;                             // Pad 9-12 = mode
  if (readPad(8) == HIGH && readPad(11) == HIGH) {
    runCalibration();                           // Pad 9 + Pad 12 = knob calibration
  } else if (readPad(8) == HIGH) pick = MODE_NORMAL;
  else if (readPad(9) == HIGH) pick = MODE_CHORD1;
  else if (readPad(10) == HIGH) pick = MODE_CHORD2;
  else if (readPad(11) == HIGH) pick = MODE_CC;
  if (pick >= 0) {
    prefs.putUChar("mode", (uint8_t)pick);
    uint8_t blinks = pick == MODE_NORMAL ? 1 : pick == MODE_CHORD1 ? 2 : pick == MODE_CHORD2 ? 3 : 4;
    for (int i = 0; i < blinks; i++) {
      digitalWrite(LED_GREEN, HIGH); delay(150); digitalWrite(LED_GREEN, LOW); delay(150);
    }
  } else if (readPad(8) == LOW && readPad(11) == LOW) {
    for (uint8_t i = 0; i < 8; i++) {
      if (readPad(i) == HIGH) {
        midiCh = i + 1;
        prefs.putUChar("ch", midiCh);
        break;
      }
    }
  }

  // Remove knob settings left over from older versions (other scales, unused)
  const char *oldKeys[] = { "min", "max", "kmin", "kmax", "vmin", "vmax", "z4cc" };
  for (const char *k : oldKeys) if (prefs.isKey(k)) prefs.remove(k);

  midiCh = prefs.getUChar("ch", 1);
  mode = prefs.getUChar("mode", MODE_NORMAL);
  if (mode > MODE_CHORD2) mode = MODE_NORMAL;
  chordKey = prefs.getUChar("key", 0) % 12;
  knob.load();
  slider.load();

  nON = 0x90 + (midiCh - 1);
  nOFF = 0x80 + (midiCh - 1);
  sCC = 0xB0 + (midiCh - 1);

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
      padState[i] = LOW;
    }
  }

  // 3. Presses (note ons)
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (changed[i] && nextStates[i] == HIGH) {
      if (isChordMode()) {
        padOffStat[i] = 0;
        playChord(i);
      } else if (mode == MODE_CC) {
        // CC mode: momentary CC 101-112 (127 now, 0 on release)
        padOffStat[i] = sCC; padOffNote[i] = 101 + i;
        sendMidi(sCC, 101 + i, 127);
      } else {
        // Velocity = current slider value
        padOffStat[i] = nOFF; padOffNote[i] = 36 + (currentZone * 12) + i;
        sendMidi(nON, padOffNote[i], globalVel);
      }
      padState[i] = HIGH;
    }
  }
}

void handleRotary() {
  // Knob: 32 samples, pads checked between blocks (low pad latency)
  int samples[32];
  int n = 0;
  for (int block = 0; block < 4; block++) {
    for (int i = 0; i < 8; i++) {
      samples[n++] = analogRead(PIN_ROTARY);  // fast raw read
      delayMicroseconds(20);
    }
    handleButtons();
  }
  knob.update(trimmedMean(samples, n));
  if (knob.midi == lastKnobValue) knob.saveIfWider();   // only while it rests

  // Slider: 16 samples
  int s[16];
  for (int i = 0; i < 16; i++) { s[i] = analogRead(PIN_SLIDER); delayMicroseconds(20); }
  slider.update(trimmedMean(s, 16));
  if (slider.midi == lastSliderValue) slider.saveIfWider();

  if (isChordMode()) {
    // Chord modes: slider = color / richness, knob = voicing. Nothing is sent.
    digitalWrite(LED_GREEN, LOW);
    colorZone = zoneOf(slider.midi, mode == MODE_CHORD1 ? 8 : 5, colorZone);
    voicingZone = zoneOf(knob.midi, 4, voicingZone);
    lastKnobValue = knob.midi; lastSliderValue = slider.midi;
    return;
  }

  if (mode == MODE_CC) {
    // CC mode: no octaves, green steadily on, knob = CC 113
    currentZone = 0;
    digitalWrite(LED_GREEN, HIGH);
    if (knob.midi != lastKnobValue && millis() - lastKnobSend > SEND_INTERVAL) {
      sendMidi(sCC, 113, knob.midi);
      lastKnobValue = knob.midi; lastKnobSend = millis();
    }
  } else {
    // Normal mode: knob = octave (4 zones, a little overlap so it never flickers)
    uint8_t m = knob.midi;
    currentZone = zoneOf(m, 4, currentZone);
    digitalWrite(LED_GREEN, (currentZone == 0 || currentZone == 2));
    lastKnobValue = m;
  }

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
  mode = m; prefs.putUChar("mode", m);
  lastSliderValue = 255; lastKnobValue = 255;  // send current positions right away
}

void handleMenuMode() {
  bool anyPressed = false;
  for (uint8_t i = 0; i < NUM_PADS; i++) if (readPad(i) == HIGH) anyPressed = true;

  if (keyStep) {
    // Choose the key for chord mode 2: green blinks fast
    digitalWrite(LED_BLUE, LOW); digitalWrite(LED_GREEN, (millis() / 100) % 2);
    if (!menuReady) { if (!anyPressed) { menuReady = true; keyStepStart = millis(); } return; }
    for (uint8_t i = 0; i < NUM_PADS; i++) {
      if (readPad(i) == HIGH) { chordKey = i; prefs.putUChar("key", i); keyStep = false; exitMenu(); return; }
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
  if (readPad(8) == HIGH) { setMode(MODE_NORMAL); exitMenu(); return; }
  if (readPad(9) == HIGH) { setMode(MODE_CHORD1); exitMenu(); return; }
  if (readPad(10) == HIGH) { setMode(MODE_CHORD2); keyStep = true; menuReady = false; return; }
  if (readPad(11) == HIGH) { setMode(MODE_CC); exitMenu(); return; }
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
