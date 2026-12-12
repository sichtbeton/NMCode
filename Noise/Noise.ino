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
const uint8_t ROTARY_SEND_INTERVAL = 15; // Restored to v13.0.0 stable 15ms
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

// --- BLE CALLBACKS ---
class NMSVEServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *pS) {
    connected = true;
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
  int tMin = 4095, tMax = 0;
  unsigned long start = millis();
  while (millis() - start < 15000) {
    esp_task_wdt_reset();
    digitalWrite(LED_BLUE, (millis() / 50) % 2);
    int v = analogRead(PIN_ROTARY);
    if (v < tMin) tMin = v;
    if (v > tMax) tMax = v;
    delay(5);
  }
  rMin = tMin + 30; rMax = tMax - 30; 
  if (rMax <= rMin) { rMin = 0; rMax = 4095; }
  rotFactor = 128.0f / (float)(rMax - rMin); 
  prefs.putInt("min", rMin); prefs.putInt("max", rMax);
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
        // DIRECT VELOCITY SNAP: Capture fresh linearized velocity at moment of impact
        int snapRaw = analogRead(PIN_ROTARY);
        snapRaw = linearizeADC(snapRaw);
        int v = constrain(snapRaw, rMin, rMax);
        uint8_t vel = (uint8_t)((v - rMin) * rotFactor);
        if (vel > 127) vel = 127;
        if (vel < 1) vel = 1;

        padOffStat[i] = nOFF; padOffNote[i] = 36 + (currentZone * 12) + i;
        sendMidi(nON, padOffNote[i], vel);
      }
      padState[i] = HIGH;
    }
  }
}

void handleRotary() {
  static bool isMoving = false;
  static unsigned long stabilityTimer = 0;
  
  int rawSum = 0;
  
  // INTERLEAVED SAMPLING: 4 blocks of 8 samples to eliminate button latency
  for (int block = 0; block < 4; block++) {
    // VELOCITY UNLOCKED: Update globalVel at the start of every block for instant capture
    int snappyRaw = analogRead(PIN_ROTARY);
    int tempVal = constrain(snappyRaw, rMin, rMax);
    uint8_t currentMidi = (uint8_t)((tempVal - rMin) * rotFactor);
    if (currentMidi > 127) currentMidi = 127;
    if (currentMidi < 1) currentMidi = 1;
    globalVel = currentMidi; 

    for (int i = 0; i < 8; i++) {
      rawSum += analogRead(PIN_ROTARY);
      delayMicroseconds(100); // ADC SETTLE TIME: 100us for ultra-stable readings
    }
    handleButtons(); // Check pads every ~800us during knob scan
  }

  int raw = rawSum >> 5;
  raw = linearizeADC(raw);

  int diff = abs(raw - lastRawValue);
  // ... rest of handleRotary ...
  if (!isMoving) {
    if (diff > 25) {
      isMoving = true;
      stabilityTimer = millis();
    } else {
      return; 
    }
  }

  if (filteredRotary < 0) filteredRotary = (float)raw;
  filteredRotary = (0.2f * (float)raw) + (0.8f * filteredRotary);
  
  if (millis() - lastRotSend > ROTARY_SEND_INTERVAL) {
    int val = (int)(filteredRotary + 0.5f);
    val = constrain(val, rMin, rMax);
    
    uint8_t midiVal = (uint8_t)((val - rMin) * rotFactor);
    if (midiVal > 127) midiVal = 127;

    if (diff < 10) {
      if (millis() - stabilityTimer > 300) {
        isMoving = false; 
      }
    } else {
      stabilityTimer = millis(); 
    }

    // CC THROTTLING: Only send if the integer MIDI value has changed
    if (midiVal != lastMidiValue) {
      int act = -1;
      for (uint8_t i = 0; i < NUM_PADS; i++) if (padState[i] == HIGH) { act = i; break; }
      if (act != -1) sendMidi(sCC, 50 + act + (currentZone * 12), midiVal);
      else { sendMidi(sCC, 100, midiVal); }
      lastMidiValue = midiVal; lastRawValue = val; lastRotSend = millis();
    }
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
