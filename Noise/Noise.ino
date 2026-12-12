/* =========================================================================================
 * NMSVE "Noise Machine" - BLE MIDI controller firmware
 * Hardware: DFRobot FireBeetle ESP32-WROOM-32 · ESP32 Arduino Core 2.0.17
 * Version name and change list: version.txt and README.md (built by GitHub Actions)
 * =========================================================================================
 * PLAYING
 * NORMAL MODE
 * - 12 pads send notes. Slider = 4 zones (octaves 1-4). Green LED on in zones 1 and 3.
 * - Knob = velocity for all pads and CC 100. While a pad is held: CC 50 + pad + zone*12.
 * CC MODE (green LED steadily on)
 * - Pads = CC 101-112, momentary (127 on press, 0 on release).
 * - Slider = CC 113 (0-127). Knob = CC 100. While a pad is held: knob = CC 50 + pad.
 * - Blue LED: blinking = not connected, on = connected (short blink every beat of MIDI clock).
 *
 * SETTINGS (hold while switching on)
 * - Pad 1-8 = MIDI channel 1-8 · Pad 9 = knob calibration (15 s, optional) · Pad 12 = CC mode on/off
 * - All settings are stored and survive power-off and updates.
 * - Pad 1 + Pad 4 (2 s) = update mode (Wi-Fi "NMSVE-Update", see ota_recovery.cpp)
 *
 * MENU (hold the 4 corner pads for 3 s while connected)
 * - All notes off, then: Pad 1-8 = channel, Pad 9 = calibration, Pad 12 = CC mode on/off.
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
const uint8_t ROTARY_SEND_INTERVAL = 12; // knob CC at most every 12 ms
const uint8_t PAD_DEBOUNCE_MS = 6;       
const uint8_t SLIDER_CHECK_INTERVAL = 40; 

const int SLIDER_Z0_MAX = 400;
const int SLIDER_Z1_MIN = 450;
const int SLIDER_Z1_MAX = 1600;
const int SLIDER_Z2_MIN = 1650;
const int SLIDER_Z2_MAX = 3400;
const int SLIDER_Z3_MIN = 3450;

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
bool ccMode = false;                  // CC mode on/off (stored as "ccmode")


uint8_t nON, nOFF, sCC;
volatile bool connected = false;      // set by the Bluetooth task, read by loop()

unsigned long lastRotSend = 0;
unsigned long lastSliderCheck = 0;
uint8_t lastMidiValue = 255;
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

// Knob: 0 / 127 reached 10% before each end (the knob creeps at its ends)
Fader knob("rmin", "rmax", 0.10f, 0.10f);
// Slider in CC mode: small 3% end zones
Fader slider("smin", "smax", 0.03f, 0.03f);
uint8_t lastSliderValue = 255;
unsigned long lastSliderSend = 0;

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

void triggerPanic() {
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (padState[i] == HIGH) sendMidi(padOffStat[i], padOffNote[i], 0);
  }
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
  
  if (readPad(8) == HIGH) {
    runCalibration();
  } else if (readPad(11) == HIGH) {
    ccMode = !prefs.getBool("ccmode", false);
    prefs.putBool("ccmode", ccMode);
    for (int i = 0; i < (ccMode ? 4 : 2); i++) {
      digitalWrite(LED_GREEN, HIGH); delay(150); digitalWrite(LED_GREEN, LOW); delay(150);
    }
  } else {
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
  ccMode = prefs.getBool("ccmode", false);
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
  if (ccMode) {
    currentZone = 0;                    // no octave zones in CC mode
    digitalWrite(LED_GREEN, HIGH);      // green steadily on = CC mode
  } else if (millis() - lastSliderCheck > SLIDER_CHECK_INTERVAL) {
    int pot = analogRead(PIN_SLIDER);
    if (pot < SLIDER_Z0_MAX) currentZone = 0;
    else if (pot > SLIDER_Z1_MIN && pot < SLIDER_Z1_MAX) currentZone = 1;
    else if (pot > SLIDER_Z2_MIN && pot < SLIDER_Z2_MAX) currentZone = 2;
    else if (pot > SLIDER_Z3_MIN) currentZone = 3;
    digitalWrite(LED_GREEN, (currentZone == 0 || currentZone == 2));
    lastSliderCheck = millis();
  }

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
      sendMidi(padOffStat[i], padOffNote[i], 0);
      padState[i] = LOW;
    }
  }

  // 3. Presses (note ons)
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (changed[i] && nextStates[i] == HIGH) {
      if (ccMode) {
        // CC mode: momentary CC 101-112 (127 now, 0 on release)
        padOffStat[i] = sCC; padOffNote[i] = 101 + i;
        sendMidi(sCC, 101 + i, 127);
      } else {
        // Velocity = current knob value
        padOffStat[i] = nOFF; padOffNote[i] = 36 + (currentZone * 12) + i;
        sendMidi(nON, padOffNote[i], globalVel);
      }
      padState[i] = HIGH;
    }
  }
}

void handleRotary() {
  // Knob engine: 32 samples, pads checked between blocks (low pad latency)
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
  if (knob.midi == lastMidiValue) knob.saveIfWider();  // only while the knob rests

  if (ccMode) handleSliderCC();

  uint8_t v = knob.midi;
  globalVel = v < 1 ? 1 : v;

  // Send only when the value changed, at most every ROTARY_SEND_INTERVAL ms
  if (v != lastMidiValue && millis() - lastRotSend > ROTARY_SEND_INTERVAL) {
    int act = -1;
    for (uint8_t i = 0; i < NUM_PADS; i++) if (padState[i] == HIGH) { act = i; break; }
    if (act != -1) sendMidi(sCC, 50 + act + (currentZone * 12), v);
    else sendMidi(sCC, 100, v);
    lastMidiValue = v; lastRotSend = millis();
  }
}

// CC mode: slider = CC 113
void handleSliderCC() {
  int s[16];
  for (int i = 0; i < 16; i++) { s[i] = analogRead(PIN_SLIDER); delayMicroseconds(20); }
  slider.update(trimmedMean(s, 16));
  if (slider.midi == lastSliderValue) slider.saveIfWider();
  if (slider.midi != lastSliderValue && millis() - lastSliderSend > ROTARY_SEND_INTERVAL) {
    sendMidi(sCC, 113, slider.midi);
    lastSliderValue = slider.midi; lastSliderSend = millis();
  }
}

void checkCornerMenu() {
  if (readPad(0) && readPad(3) && readPad(8) && readPad(11)) {
    if (menuTimer == 0) menuTimer = millis();
    if (millis() - menuTimer > 3000) { triggerPanic(); inMenuMode = true; menuReady = false; menuTimer = 0; }
  } else { menuTimer = 0; }
}

void handleMenuMode() {
  digitalWrite(LED_BLUE, (millis() / 250) % 2); digitalWrite(LED_GREEN, !((millis() / 250) % 2));
  bool anyPressed = false;
  for (uint8_t i = 0; i < NUM_PADS; i++) if (readPad(i) == HIGH) anyPressed = true;
  if (!menuReady) { if (!anyPressed) menuReady = true; return; }
  for (uint8_t i = 0; i < 8; i++) {
    if (readPad(i) == HIGH) {
      midiCh = i + 1; prefs.putUChar("ch", midiCh);
      nON = 0x90 + (midiCh - 1); nOFF = 0x80 + (midiCh - 1); sCC = 0xB0 + (midiCh - 1);
      exitMenu(); return;
    }
  }
  if (readPad(8) == HIGH) { runCalibration(); exitMenu(); return; }
  if (readPad(11) == HIGH) {
    ccMode = !ccMode; prefs.putBool("ccmode", ccMode);
    lastSliderValue = 255;              // CC mode: send the slider position right away
    exitMenu(); return;
  }
}

void exitMenu() {
  inMenuMode = false; digitalWrite(LED_BLUE, HIGH); digitalWrite(LED_GREEN, LOW);
  // Pads still held from the menu: mark as pressed, but send nothing on release
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    padState[i] = readPad(i);
    if (padState[i] == HIGH) padOffStat[i] = 0;
  }
  delay(200);
}
