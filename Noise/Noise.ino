/* =========================================================================================
 * PROJECT: NMSVE (Noise Machine - Straight Vibing Edition)
 * VERSION: 14.2.0 (TITANIUM-REFINED)
 * HARDWARE: DFRobot FireBeetle ESP32-WROOM-32
 * CORE: ESP32 Arduino Core v2.0.17 (Optimized for ESP-IDF 4.4)
 * =========================================================================================
 * REFINED ENGINE (v14.2.0):
 * - DIRECT VELOCITY: Pad velocity captured via raw ADC snap at moment of impact.
 * - CC THROTTLING: CC 100 only sends on integer change to prevent BLE queue lag.
 * - LINEARIZED VELOCITY: Pad velocity uses the same correction curve as CC 100.
 * - HARDENED ARCHITECTURE: Reverted to v13.9.0 stable loop and BLE stack.
 * - NOTE-OFF PRIORITY: Release events processed first to ensure zero hanging notes.
 * =========================================================================================
 * 
 * [1] BUILD GUIDE (IDE SETTINGS)
 * -----------------------------------------------------------------------------------------
 * - Board: "FireBeetle-ESP32" (or "ESP32 Dev Module")
 * - CPU Frequency: 80MHz (Optimized for power & BLE stability)
 * - Flash Frequency: 80MHz
 * - Flash Mode: QIO
 * - Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"
 * - Core Debug Level: None
 * - Required Libraries: 
 *     - BLE (Built-in)
 *     - Preferences (Built-in)
 *     - esp_task_wdt (Built-in)
 * 
 * [2] USER MANUAL (HOW TO VIBE)
 * -----------------------------------------------------------------------------------------
 * - SLIDER ZONES:
 *     - Zone 0 (Bottom): Octave 1 (C1-B1) | Green LED ON
 *     - Zone 1: Octave 2 (C2-B2) | Green LED OFF
 *     - Zone 2: Octave 3 (C3-B3) | Green LED ON
 *     - Zone 3 (Top): Octave 4 (C4-B4) OR CC Mode (if Z4CC enabled)
 * 
 * - ROTARY KNOB:
 *     - Default: Controls Global Velocity (1-127).
 *     - Pad Held: Controls CC value for that specific pad (CC 50-61).
 * 
 * - BOOT MODIFIERS (Hold on Power-On):
 *     - Pad 1-8: Sets MIDI Channel (1-8).
 *     - Pad 9: Runs Rotary Calibration (15s, rotate knob fully).
 *     - Pad 12: Toggles Zone 4 CC Mode (Green LED blinks 4x for ON, 2x for OFF).
 * 
 * - MENU MODE (Hold 4 Corners for 3s):
 *     - Blue/Green LEDs alternate.
 *     - Pad 1-8: Change MIDI Channel.
 *     - Pad 9: Start Calibration.
 *     - Pad 12: Toggle Z4CC.
 *     - Device sends MIDI Panic (All Notes Off) on entry.
 * 
 * [3] DEVELOPER GUIDE (THE "TITANIUM" ENGINE)
 * -----------------------------------------------------------------------------------------
 * - ROTARY FILTERING:
 *     - 32-Sample Average: Deep oversampling with 100us settle time.
 *     - Sticky Hysteresis: 25-unit "Break-out" threshold.
 *     - Lockdown: ADC is ignored unless physical movement is confirmed.
 * 
 * - ADC LINEARIZATION:
 *     - 3-Segment Linear Correction: Fixes the ESP32's non-linear ADC curve for a 
 *       perfect 0-127 feel across the entire physical rotation.
 * 
 * - BLE & iOS STABILITY:
 *     - Bonding: Enabled via ESP_LE_AUTH_BOND for automatic reconnection.
 *     - No Heartbeat: Removed Active Sensing to prevent Koala timing conflicts.
 *     - MTU 517: Maximized for packet efficiency.
 *     - TX Power +9dBm: Maximum signal strength for reliable performance.
 * 
 * - PIN 34 CONFLICT:
 *     - Pin 34 is an Input-Only pin shared with the Battery Sense circuit.
 *     - Pad 12 uses digitalRead logic to detect presses reliably.
 * 
 * [4] PRODUCTION NOTES
 * -----------------------------------------------------------------------------------------
 * - 80MHz CPU: Selected for optimal BLE radio performance and reduced EMI.
 * - NO BATTERY MONITOR: Hardware reporting issues on this revision; removed.
 * - CALIBRATION: Essential for mapping physical knob limits to MIDI 0-127.
 * 
 * HARDWARE PINOUT:
 *   - SLIDER: Pin 36 (ADC1_CH0) | ROTARY: Pin 39 (ADC1_CH3)
 *   - PADS (1-12): 16, 17, 18, 21, 19, 25, 22, 23, 27, 26, 35, 34
 *   - LEDS: Blue (14), Green (4), Red (2)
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

#define DEBUG_MODE false

// --- TUNING-ZENTRALE ---
const uint8_t ROTARY_SEND_INTERVAL = 8;  // Noise 16.3: was 15 ms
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
int rMin = 0, rMax = 4095;
bool z4cc = false;
float rotFactor = 0.0;
float filteredRotary = -1.0;

// --- KNOB STATE ---
int kMinMv = 200, kMaxMv = 3000;  // knob range in millivolts (calibrated, and widened automatically)
float knobMv = -1.0f;             // smoothed knob position (mV)
uint8_t knobMidi = 0;             // current knob value 0..127

uint8_t nON, nOFF, sCC;
bool connected = false;

unsigned long lastRotSend = 0;
unsigned long lastSliderCheck = 0;
int lastRawValue = 0;
uint8_t lastMidiValue = 255;
uint8_t currentZone = 0;
uint8_t globalVel = 100;

uint8_t padState[NUM_PADS] = { 0 };
uint8_t padOffNote[NUM_PADS] = { 0 };
uint8_t padOffStat[NUM_PADS] = { 0 };
unsigned long padDebounce[NUM_PADS] = { 0 };

// --- HARDENING STATE ---
unsigned long bootTime = 0;
bool advertisingSlow = false;

bool inMenuMode = false;
bool menuReady = false;
unsigned long menuTimer = 0;

BLECharacteristic *pChar;
uint8_t packet[5] = { 0x80, 0x80, 0x00, 0x00, 0x00 };

// --- MIDI CLOCK SYNC ---
uint8_t clockCount = 0;
unsigned long lastClockBlink = 0;
bool clockBlinkState = false;

// --- ADC LINEARIZATION ---
int linearizeADC(int raw) {
  if (raw < 100) return map(raw, 0, 100, 0, 150);       
  if (raw > 3200) return map(raw, 3200, 4095, 3100, 4095); 
  return map(raw, 100, 3200, 150, 3100);               
}

// --- KNOB ENGINE (Noise 16.2) ---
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

// One knob reading (mV) -> position -> knobMidi (0..127)
// Noise 16.2: "dead band" follower instead of smoothing. The value follows the
// knob at once (no catching up); tiny jitter inside the dead band is ignored.
const float KNOB_DEADBAND_MV = 10.0f;   // small = reactive (a little jitter is OK)
const float KNOB_END_ZONE = 0.03f;     // 3% at each end always gives 0 / 127
int savedMinMv = 0, savedMaxMv = 0;    // range as last stored in memory
unsigned long lastRangeSave = 0;

void updateKnob(int mv) {
  if (knobMv < 0) knobMv = (float)mv;
  if (mv > knobMv + KNOB_DEADBAND_MV) knobMv = (float)mv - KNOB_DEADBAND_MV;
  else if (mv < knobMv - KNOB_DEADBAND_MV) knobMv = (float)mv + KNOB_DEADBAND_MV;

  // Range widens by itself if the knob goes further than the stored ends
  if ((int)knobMv < kMinMv) kMinMv = (int)knobMv;
  if ((int)knobMv > kMaxMv) kMaxMv = (int)knobMv;

  float x = (knobMv - (float)kMinMv) / (float)(kMaxMv - kMinMv);
  x = (x - KNOB_END_ZONE) / (1.0f - 2.0f * KNOB_END_ZONE);
  if (x < 0.0f) x = 0.0f;
  if (x > 1.0f) x = 1.0f;
  float t = x * 127.0f;

  // Hysteresis: only change when clearly past the next step (no flicker)
  if (t > knobMidi + 0.6f || t < knobMidi - 0.6f) knobMidi = (uint8_t)lroundf(t);
  if (t >= 126.5f) knobMidi = 127;
  if (t <= 0.5f) knobMidi = 0;
}

// Remember a widened range after power-off (rare write, at most every 30 s)
void saveKnobRangeIfWider() {
  if (millis() - lastRangeSave < 30000) return;
  if (kMinMv > savedMinMv - 15 && kMaxMv < savedMaxMv + 15) return;
  prefs.putInt("kmin", kMinMv); prefs.putInt("kmax", kMaxMv);
  savedMinMv = kMinMv; savedMaxMv = kMaxMv;
  lastRangeSave = millis();
}

// --- BLE CALLBACKS ---
class NMSVEServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *pS) {
    connected = true;
  }
  // Noise 16.4: ask the iPad/iPhone for a fast connection (11.25-15 ms).
  // If iOS says no, it simply keeps its normal speed.
  void onConnect(BLEServer *pS, esp_ble_gatts_cb_param_t *param) {
    pS->updateConnParams(param->connect.remote_bda, 0x09, 0x0C, 0, 200);
  }
  void onDisconnect(BLEServer *pS) {
    connected = false;
    advertisingSlow = false; // Reset for fast discovery on next disconnect
    pS->getAdvertising()->start(); 
  }
};

void handleSmartAdvertising() {
  if (connected || advertisingSlow) return;
  if (millis() - bootTime > 30000) {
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
    std::string rxValue = pC->getValue();
    if (rxValue.length() > 0) {
      for (int i = 0; i < rxValue.length(); i++) {
        uint8_t b = (uint8_t)rxValue[i];
        if (b == 0xF8) { 
          clockCount++;
          if (clockCount >= 24) { 
            clockCount = 0;
            lastClockBlink = millis();
            clockBlinkState = true;
          }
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
  if (!connected) return;
  // Noise 16.3: real BLE-MIDI timestamp (13-bit ms clock) instead of a fixed 0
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
  // Noise 16.1: spike-free readings (trimmed mean), stored in millivolts
  int tMin = 10000, tMax = 0;
  int s[16];
  unsigned long start = millis();
  while (millis() - start < 15000) {
    esp_task_wdt_reset();
    digitalWrite(LED_BLUE, (millis() / 50) % 2);
    for (int i = 0; i < 16; i++) { s[i] = analogReadMilliVolts(PIN_ROTARY); delayMicroseconds(100); }
    int v = trimmedMean(s, 16);
    if (v < tMin) tMin = v;
    if (v > tMax) tMax = v;
    delay(5);
  }
  int m = (tMax - tMin) / 66;  // 1.5% inward at both ends
  kMinMv = tMin + m; kMaxMv = tMax - m;
  if (kMaxMv - kMinMv < 500) { kMinMv = 200; kMaxMv = 3000; }
  prefs.putInt("kmin", kMinMv); prefs.putInt("kmax", kMaxMv);
  savedMinMv = kMinMv; savedMaxMv = kMaxMv;
  knobMv = -1.0f;
  digitalWrite(LED_BLUE, LOW);
}

void setup() {
  delay(500);
  setCpuFrequencyMhz(80);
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
    z4cc = !prefs.getBool("z4cc", false);
    prefs.putBool("z4cc", z4cc);
    for (int i = 0; i < (z4cc ? 4 : 2); i++) {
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

  midiCh = prefs.getUChar("ch", 1);
  rMin = prefs.getInt("min", 0);
  rMax = prefs.getInt("max", 4095);
  z4cc = prefs.getBool("z4cc", false);
  if (rMax <= rMin) { rMin = 0; rMax = 4095; }
  rotFactor = 128.0f / (float)(rMax - rMin);
  kMinMv = prefs.getInt("kmin", 200);
  kMaxMv = prefs.getInt("kmax", 3000);
  if (kMaxMv - kMinMv < 500) { kMinMv = 200; kMaxMv = 3000; }
  savedMinMv = kMinMv; savedMaxMv = kMaxMv;

  nON = 0x90 + (midiCh - 1);
  nOFF = 0x80 + (midiCh - 1);
  sCC = 0xB0 + (midiCh - 1);

  bootTime = millis();

  BLEDevice::init("NMSVE");
  BLEDevice::setMTU(517);
  BLEDevice::setPower(ESP_PWR_LVL_P9); 
  
  BLEServer *pS = BLEDevice::createServer();
  pS->setCallbacks(new NMSVEServerCB());
  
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
  } else {
    if (!inMenuMode) {
      if (clockBlinkState) {
        digitalWrite(LED_BLUE, LOW); 
        if (millis() - lastClockBlink > 50) clockBlinkState = false;
      } else {
        digitalWrite(LED_BLUE, HIGH);
      }

      // handleButtons() is now called INSIDE handleRotary() for interleaved sampling
      handleRotary();
      checkCornerMenu();
    } else {
      handleMenuMode();
    }
    delay(5); // Loop Throttle: Mimics manufacturer timing for BLE stability
  }
}

void handleButtons() {
  if (millis() - lastSliderCheck > SLIDER_CHECK_INTERVAL) {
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

  // 1. Scan all pads for state changes
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    nextStates[i] = readPad(i);
    if (millis() - padDebounce[i] > PAD_DEBOUNCE_MS) {
      if (nextStates[i] != padState[i]) {
        changed[i] = true;
        padDebounce[i] = millis();
      }
    }
  }

  // 2. PRIORITY: Process all RELEASES first (Note Offs)
  // This ensures Note Offs always get priority access to the BLE buffer
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (changed[i] && nextStates[i] == LOW) {
      sendMidi(padOffStat[i], padOffNote[i], 0);
      padState[i] = LOW;
    }
  }

  // 3. Process all PRESSES (Note Ons)
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    if (changed[i] && nextStates[i] == HIGH) {
      if (currentZone == 3 && z4cc) {
        padOffStat[i] = sCC; padOffNote[i] = 101 + i;
        sendMidi(sCC, 101 + i, 127);
      } else {
        // Noise 16.1: velocity = current knob value (same smooth engine as the CC)
        uint8_t vel = globalVel;

        padOffStat[i] = nOFF; padOffNote[i] = 36 + (currentZone * 12) + i;
        sendMidi(nON, padOffNote[i], vel);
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
      samples[n++] = analogReadMilliVolts(PIN_ROTARY);
      delayMicroseconds(20);
    }
    handleButtons();
  }
  updateKnob(trimmedMean(samples, n));
  if (knobMidi == lastMidiValue) saveKnobRangeIfWider();  // only while the knob rests

  uint8_t v = knobMidi;
  globalVel = v < 1 ? 1 : v;

  // CC THROTTLING: only send when the value changed, at most every ROTARY_SEND_INTERVAL ms
  if (v != lastMidiValue && millis() - lastRotSend > ROTARY_SEND_INTERVAL) {
    int act = -1;
    for (uint8_t i = 0; i < NUM_PADS; i++) if (padState[i] == HIGH) { act = i; break; }
    if (act != -1) sendMidi(sCC, 50 + act + (currentZone * 12), v);
    else sendMidi(sCC, 100, v);
    lastMidiValue = v; lastRotSend = millis();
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
  if (readPad(11) == HIGH) { z4cc = !z4cc; prefs.putBool("z4cc", z4cc); exitMenu(); return; }
}

void exitMenu() {
  inMenuMode = false; digitalWrite(LED_BLUE, HIGH); digitalWrite(LED_GREEN, LOW);
  for (uint8_t i = 0; i < NUM_PADS; i++) padState[i] = readPad(i);
  delay(200);
}
