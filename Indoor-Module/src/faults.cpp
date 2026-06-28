// ============================================================
//  faults.cpp — Fault Management
//
//  LCD layout:
//    Row 0: current mode — or "!!CHECK E-STOP!!" when e-stop active
//    Row 1: rotates through active faults every FAULT_ROTATE_MS
//           — if no faults: shows mode-specific default status
// ============================================================
#include "faults.h"
#include "config.h"
#include "state.h"
#include "buzzer.h"
#include "display.h"
#include "modes.h"
#include <Arduino.h>

static unsigned long lastFaultBlink  = 0;
static bool          faultLedState   = false;
static bool          buzzerFired     = false;
static bool          wasFaulted      = false;

static unsigned long lastFaultRotate = 0;
static uint8_t       faultRotateIdx  = 0;
static const uint32_t FAULT_ROTATE_MS = 3000;

// ============================================================
//  faultsUpdate() — call every loop()
// ============================================================
void faultsUpdate() {
  // Startup grace — suppress until WiFi + ESP-NOW have had time to connect
  static unsigned long bootMs = 0;
  if (bootMs == 0) bootMs = millis();
  if (millis() - bootMs < 12000) return;

  bool faulted = anyFaultActive();

  // ── Fault onset ──────────────────────────────────────────────
  if (faulted && !wasFaulted) {
    if (!faultEStop) buzzerFired = false;
    wasFaulted     = true;
    faultRotateIdx = 0;
    lastFaultRotate = millis();
    Serial.println("[FAULT] Fault onset detected.");
    faultsPrintSerial();
  }

  // ── One-shot buzzer ──────────────────────────────────────────
  if (faulted && !buzzerFired) {
    buzzerPlay(faultEStop ? 3 : 1, faultEStop ? 1000 : 800, faultEStop ? 200 : 150);
    buzzerFired = true;
  }

  // ── Fault LED blink ──────────────────────────────────────────
  if (faulted) {
    if (millis() - lastFaultBlink >= INTERVAL_FAULT_BLINK) {
      lastFaultBlink = millis();
      faultLedState  = !faultLedState;
      digitalWrite(FAULT_LED, faultLedState);
    }
  } else {
    digitalWrite(FAULT_LED, LOW);
    faultLedState = false;
  }

  // ── Row 0 ────────────────────────────────────────────────────
  if (faultEStop) {
    displaySetRow0("!!CHECK E-STOP!!");
  } else {
    updateLCD();
  }

  // ── Row 1: rotate faults or show status ──────────────────────
  const char *faultMsgs[8];
  uint8_t     faultCount = 0;

  if (faultEStop)         faultMsgs[faultCount++] = "FLT:E-STOP";
  if (faultSensorINA)     faultMsgs[faultCount++] = "FLT:INA219";
  if (faultSensorDHT)     faultMsgs[faultCount++] = "FLT:DHT22";
  if (faultLDR)           faultMsgs[faultCount++] = "FLT:LDR SENSOR";
  if (faultEspNow)        faultMsgs[faultCount++] = "FLT:NO OUTDOOR";
  if (faultNoWifi)        faultMsgs[faultCount++] = "FLT:NO WIFI";
  if (stormLockoutActive) faultMsgs[faultCount++] = "STORM LOCKOUT";

  if (faultCount > 0) {
    if (millis() - lastFaultRotate >= FAULT_ROTATE_MS) {
      lastFaultRotate = millis();
      faultRotateIdx  = (faultRotateIdx + 1) % faultCount;
    }
    if (faultRotateIdx >= faultCount) faultRotateIdx = 0;
    displaySetRow1(String(faultMsgs[faultRotateIdx]));
  } else {
    displayModeStatus();
  }

  // ── All faults cleared ───────────────────────────────────────
  if (!faulted && wasFaulted) {
    wasFaulted     = false;
    buzzerFired    = false;
    faultRotateIdx = 0;
    Serial.println("[FAULT] All faults cleared.");
    buzzerPlay(1, 1500, 150);
    digitalWrite(FAULT_LED, LOW);
    faultLedState = false;
  }
}

// ============================================================
//  faultsPrintSerial()
// ============================================================
void faultsPrintSerial() {
  Serial.println("[FAULT] Active faults:");
  if (faultEStop)     Serial.println("         E-STOP triggered / 12V rail lost");
  if (faultSensorINA) Serial.println("         INA219 current sensor fail");
  if (faultSensorDHT) Serial.println("         DHT22 sensor fail");
  if (faultLDR)       Serial.println("         LDR photoresistor stuck/disconnected");
  if (faultEspNow)    Serial.println("         ESP-NOW — no packet from outdoor module");
  if (faultNoWifi)    Serial.println("         WiFi not connected");
}
