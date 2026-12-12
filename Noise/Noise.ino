/* =========================================================================================
 * NMSVE "Noise Machine" - BLE MIDI controller firmware
 * Hardware: DFRobot FireBeetle ESP32-WROOM-32 · ESP32 Arduino Core 2.0.17
 * Version name and change list: version.txt and README.md (built by GitHub Actions)
 * =========================================================================================
 * PLAYING
 * - 12 pads send notes. Slider = 4 zones (octaves 1-4). Green LED on in zones 1 and 3.
 *   Top zone sends CC 101-112 instead (if Z4CC is on).
 * - Knob = velocity for all pads and CC 100. While a pad is held: CC 50 + pad + zone*12.
 * - Blue LED: blinking = not connected, on = connected (short blink every beat of MIDI clock).
 *
 * SETTINGS (hold while switching on)
 * - Pad 1-8 = MIDI channel 1-8 · Pad 9 = knob calibration (15 s, optional) · Pad 12 = Z4CC on/off
 * - Pad 1 + Pad 4 (2 s) = update mode (Wi-Fi "NMSVE-Update", see ota_recovery.cpp)
 *
 * MENU (hold the 4 corner pads for 3 s while connected)
 * - All notes off, then: Pad 1-8 = channel, Pad 9 = calibration, Pad 12 = Z4CC.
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
#include <esp_gatt_common_api.h>

// ===== TEST 2: Bluetooth set up like the manufacturer's original =====
// No pairing, no encryption, no big-packet request, no fast-connection request.
// Everything else is Noise 16.8. Set to 0 to get normal 16.8 Bluetooth back.
#define TEST2_PLAIN_BT 1

// Version name, written by the cloud build (version.txt). Readable over Bluetooth.
#if __has_include("build_info.h")
#include "build_info.h"
#endif
#ifndef NMSVE_BUILD
#define NMSVE_BUILD "local-build"
#endif

// --- TUNING ---
const uint8_t ROTARY_SEND_INTERVAL = 12; // knob CC at most every 12 ms (like the original)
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
bool z4cc = false;

// --- KNOB STATE ---
int kMin = 250, kMax = 3850;      // knob range in raw ADC steps 0..4095 (calibrated, and widened automatically)
float knobPos = -1.0f;            // knob position (raw ADC steps)
uint8_t knobMidi = 0;             // current knob value 0..127

uint8_t nON, nOFF, sCC;
bool connected = false;

unsigned long lastRotSend = 0;
unsigned long lastSliderCheck = 0;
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

BLEServer *pServer = nullptr;
BLECharacteristic *pChar;
uint8_t packet[5] = { 0x80, 0x80, 0x00, 0x00, 0x00 };

// --- MIDI CLOCK SYNC ---
uint8_t clockCount = 0;
unsigned long lastClockBlink = 0;
bool clockBlinkState = false;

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

// One knob reading (raw 0..4095) -> position -> knobMidi (0..127)
// "Dead band" follower: the value follows the knob at once (no catching up);
// tiny jitter inside the dead band is ignored.
const float KNOB_DEADBAND = 14.0f;      // in ADC steps; small = reactive (a little jitter is OK)
const float KNOB_END_ZONE = 0.03f;     // 3% at each end always gives 0 / 127
int savedMin = 0, savedMax = 0;        // range as last stored in memory
unsigned long lastRangeSave = 0;
unsigned long outOfRangeSince = 0;     // when the knob went beyond the known range (0 = it is not)

void updateKnob(int raw) {
  if (knobPos < 0) knobPos = (float)raw;
  if (raw > knobPos + KNOB_DEADBAND) knobPos = (float)raw - KNOB_DEADBAND;
  else if (raw < knobPos - KNOB_DEADBAND) knobPos = (float)raw + KNOB_DEADBAND;

  // Range widens by itself if the knob stays beyond the known ends (~0.2 s),
  // so a single glitch can never stretch it
  int p = (int)knobPos;
  if (p < kMin || p > kMax) {
    if (outOfRangeSince == 0) outOfRangeSince = millis() | 1;
    else if (millis() - outOfRangeSince > 200) {
      if (p < kMin) kMin = p;
      if (p > kMax) kMax = p;
      outOfRangeSince = 0;
    }
  } else outOfRangeSince = 0;

  float x = (knobPos - (float)kMin) / (float)(kMax - kMin);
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
  if (kMin > savedMin - 20 && kMax < savedMax + 20) return;
  prefs.putInt("rmin", kMin); prefs.putInt("rmax", kMax);
  savedMin = kMin; savedMax = kMax;
  lastRangeSave = millis();
}

// --- BLE CALLBACKS ---
class NMSVEServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *pS) {
    connected = true;
  }
  // Ask the iPad/iPhone for a fast connection (11.25-15 ms).
  // If iOS says no, it simply keeps its normal speed.
  void onConnect(BLEServer *pS, esp_ble_gatts_cb_param_t *param) {
#if !TEST2_PLAIN_BT
    pS->updateConnParams(param->connect.remote_bda, 0x09, 0x0C, 0, 200);
#endif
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
  kMin = tMin + m; kMax = tMax - m;
  if (kMax - kMin < 600) { kMin = 250; kMax = 3850; }
  prefs.putInt("rmin", kMin); prefs.putInt("rmax", kMax);
  savedMin = kMin; savedMax = kMax;
  knobPos = -1.0f;
  digitalWrite(LED_BLUE, LOW);
}

void setup() {
  delay(500);
  setCpuFrequencyMhz(240);  // full speed, like the original (Bluetooth keeps up with the knob)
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
  z4cc = prefs.getBool("z4cc", false);
  kMin = prefs.getInt("rmin", 250);   // raw-scale range (older "kmin"/"kmax" were millivolts)
  kMax = prefs.getInt("rmax", 3850);
  if (kMax - kMin < 600) { kMin = 250; kMax = 3850; }
  savedMin = kMin; savedMax = kMax;

  nON = 0x90 + (midiCh - 1);
  nOFF = 0x80 + (midiCh - 1);
  sCC = 0xB0 + (midiCh - 1);

  bootTime = millis();

  BLEDevice::init("NMSVE");
#if !TEST2_PLAIN_BT
  BLEDevice::setMTU(517);
#endif
  BLEDevice::setPower(ESP_PWR_LVL_P9); 
  
  BLEServer *pS = BLEDevice::createServer();
  pServer = pS;
  pS->setCallbacks(new NMSVEServerCB());
  
#if !TEST2_PLAIN_BT
  BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT);
  BLEDevice::setSecurityCallbacks(new NMSVESecurity());
  BLESecurity *pSecurity = new BLESecurity();
  pSecurity->setAuthenticationMode(ESP_LE_AUTH_BOND);
  pSecurity->setCapability(ESP_IO_CAP_NONE);
  pSecurity->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  pSecurity->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
#endif

  BLEService *pDIS = pS->createService(BLEUUID((uint16_t)0x180A));
  pDIS->createCharacteristic(BLEUUID((uint16_t)0x2A29), BLECharacteristic::PROPERTY_READ)->setValue("NMSVE");
  pDIS->createCharacteristic(BLEUUID((uint16_t)0x2A24), BLECharacteristic::PROPERTY_READ)->setValue(NMSVE_BUILD);
  pDIS->start();

  BLEService *pServ = pS->createService(SERVICE_UUID);
  pChar = pServ->createCharacteristic(CHARACTERISTIC_UUID, 
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pChar->setCallbacks(new NMSVECharacteristicCB());
#if !TEST2_PLAIN_BT
  pChar->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED);
#endif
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

      // handleButtons() runs inside handleRotary(), between knob readings
      handleRotary();
      checkCornerMenu();
    } else {
      handleMenuMode();
    }
    delay(1); // short breather (was 5 ms)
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
        // Velocity = current knob value
        padOffStat[i] = nOFF; padOffNote[i] = 36 + (currentZone * 12) + i;
        sendMidi(nON, padOffNote[i], globalVel);
      }
      padState[i] = HIGH;
    }
  }
}

// True when nothing is waiting in the Bluetooth send queue.
// The chip reports how many more packets it can take; the highest number
// ever seen means "empty". If the chip reports nothing (0), this is always true.
uint16_t bleMaxFree = 0;
bool bleLineFree() {
  uint16_t f = esp_ble_get_cur_sendable_packets_num(pServer->getConnId());
  if (f > bleMaxFree) bleMaxFree = f;
  return f >= bleMaxFree;
}

void handleRotary() {
  // Knob engine: 32 samples, pads checked between blocks (low pad latency)
  int samples[32];
  int n = 0;
  for (int block = 0; block < 4; block++) {
    for (int i = 0; i < 8; i++) {
      samples[n++] = analogRead(PIN_ROTARY);  // fast raw read, like the original
      delayMicroseconds(20);
    }
    handleButtons();
  }
  updateKnob(trimmedMean(samples, n));
  if (knobMidi == lastMidiValue) saveKnobRangeIfWider();  // only while the knob rests

  uint8_t v = knobMidi;
  globalVel = v < 1 ? 1 : v;

  // CC THROTTLING: only send when the value changed, at most every ROTARY_SEND_INTERVAL ms
  // Send only when the Bluetooth line is free, so knob values never pile up
  // (no catching up). Safety: after 100 ms it sends anyway.
  if (v != lastMidiValue && millis() - lastRotSend > ROTARY_SEND_INTERVAL &&
      (bleLineFree() || millis() - lastRotSend > 100)) {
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
  // Pads still held from the menu: mark as pressed, but send nothing on release
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    padState[i] = readPad(i);
    if (padState[i] == HIGH) padOffStat[i] = 0;
  }
  delay(200);
}
