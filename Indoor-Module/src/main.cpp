// ============================================================
//  main.cpp — Automatic Window Opener | Indoor Module
//  NZ Diploma in Engineering Level 6 | NZSE Auckland
//  Graduation: 26 June 2026
//
//  MCU: ESP32-WROOM-32 DevKit v1 (38-pin)
//
//  Architecture:
//    setup() — initialises all subsystems in order
//    loop()  — calls subsystem update functions; no blocking code
//
//  File structure:
//    config.h              — all pins, thresholds, timing constants,
//                            Google Sheets credentials, dashboard PIN
//    state.h/.cpp          — shared runtime variables (extern pattern)
//                            includes sp_* runtime-adjustable setpoints
//    buzzer.h/.cpp         — non-blocking PWM buzzer FSM
//    display.h/.cpp        — LCD1602 I2C row-level helpers
//    sensors.h/.cpp        — DHT22, LDR, INA219, E-stop
//    faults.h/.cpp         — fault LED blink, one-shot buzzer, LCD row 1
//    motor.h/.cpp          — BTS7960 drive commands + stall recovery FSM
//    wifi_manager.h/.cpp   — non-blocking WiFi connect/reconnect
//    espnow_manager.h/.cpp — ESP-NOW RX from outdoor module
//    modes.h/.cpp          — AUTO / MANUAL / LOCK + storm lockout
//    shared_data.h         — ESP-NOW packet struct (copy to outdoor too)
//    gsheets_logger.h/.cpp — Google Sheets data logging (every 5 min)
//    web_dashboard.h/.cpp  — local web dashboard + setpoint control
//
//  Serial commands (115200 baud):
//    'a' → AUTO mode     'm' → MANUAL mode     'l' → LOCK mode
//    'p' → Print sensors 's' → System status
// ============================================================
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>

#include "config.h"
#include "state.h"
#include "buzzer.h"
#include "display.h"
#include "sensors.h"
#include "faults.h"
#include "motor.h"
#include "wifi_manager.h"
#include "espnow_manager.h"
#include "modes.h"
#include "gsheets_logger.h"
#include "web_dashboard.h"

// ── LED and button pin arrays ────────────────────────────────
const int LEDS[]    = {POWER_LED, AUTO_LED, MANUAL_LED, LOCK_LED, FAULT_LED};
const int BUTTONS[] = {OPEN_BUTTON, CLOSE_BUTTON, OVERRIDE_BUTTON,
                       MODE_SELECTOR_PIN1, MODE_SELECTOR_PIN2};
const int NUM_LEDS    = sizeof(LEDS)    / sizeof(LEDS[0]);
const int NUM_BUTTONS = sizeof(BUTTONS) / sizeof(BUTTONS[0]);

void handleSerialInput();
void printStatus();
void updateLEDs();
void checkRotarySwitch();

// ============================================================
//  setup()
// ============================================================
void setup() {
  Serial.begin(115200);
  Serial.println("\n========================================");
  Serial.println("  Automatic Window Opener — Indoor Module");
  Serial.println("  NZSE Auckland | L6 Capstone 2026");
  Serial.println("========================================");

  // ── I2C ─────────────────────────────────────────────────────
  Wire.begin(I2C_SDA, I2C_SCL);

  // ── GPIO: LEDs ──────────────────────────────────────────────
  for (int i = 0; i < NUM_LEDS; i++) {
    pinMode(LEDS[i], OUTPUT);
    digitalWrite(LEDS[i], LOW);
  }
  digitalWrite(POWER_LED, HIGH);

  // ── GPIO: Buttons ───────────────────────────────────────────
  for (int i = 0; i < NUM_BUTTONS; i++) {
    pinMode(BUTTONS[i], INPUT_PULLUP);
  }

  // ── Buzzer PWM ──────────────────────────────────────────────
  ledcSetup(2, 1000, 8);
  ledcAttachPin(BUZZER_PIN, 2);

  // ── LCD ─────────────────────────────────────────────────────
  displayInit();
  Serial.println("[INIT] LCD OK");

  // ── Sensors ─────────────────────────────────────────────────
  sensorsInit();

  // ── Motor ───────────────────────────────────────────────────
  motorInit();

  // ── Mode defaults ───────────────────────────────────────────
  modeLED = AUTO_LED;
  updateLEDs();
  updateLCD();

  // ── WiFi — must be called before ESP-NOW and dashboard ──────
  // wifiBegin() calls WiFi.mode(WIFI_AP_STA) internally.
  // ESP-NOW requires this mode — do not change WiFi mode after this.
  wifiBegin();

  // ── ESP-NOW — init AFTER WiFi.mode(WIFI_AP_STA) ─────────────
  espnowInit();

  // ── Google Sheets logger — init AFTER wifiBegin() ───────────
  // Also configures NTP for real timestamps.
  gsheetsInit();

  // ── Web dashboard — init AFTER wifiBegin() ──────────────────
  webDashboardInit();

  Serial.println("[INIT] Setup complete — entering main loop.");
  Serial.println("Commands: a=AUTO  m=MANUAL  l=LOCK  p=Print  s=Status");

  // Print dashboard URL if WiFi connected
  if (wifiConnected) {
    Serial.printf("[INIT] Dashboard: http://%s/\n",
                  WiFi.localIP().toString().c_str());
  }
}

// ============================================================
//  loop()
//  Order matters:
//    1. WiFi + ESP-NOW  — keep connectivity current
//    2. Sensors         — always fresh before fault checks
//    3. Motor FSM       — stall state must be known before modes
//    4. Storm lockout   — must run before mode handlers
//    5. Faults          — LED/LCD after all flags are updated
//    6. Buzzer          — after faults queues beeps
//    7. Override        — before mode switch
//    8. Display         — clear timed messages
//    9. Serial          — debug commands
//   10. Mode logic      — last, blocked during stall
//   11. Google Sheets   — after sensors, non-blocking
//   12. Web dashboard   — handle incoming HTTP requests
// ============================================================
void loop() {

  // 1. Connectivity
  wifiUpdate();
  espnowUpdate();

  // 2. Sensors
  sensorsUpdate();

  // 3. Motor stall FSM
  motorUpdate();

  // 4. Storm lockout (reads outdoor data from state.h)
  checkStormLockout();

  // 5. Faults — row 0 = mode, row 1 = rotating faults
  faultsUpdate();

  // 6. Buzzer
  buzzerUpdate();

  // 7. Override button
  checkOverrideButton();

  // 7a. Rotary mode selector
  checkRotarySwitch();

  // 8. LCD timed-message clear
  displayUpdate();

  // 10. Mode logic (blocked during stall recovery)
  if (!isBlockDetected) {
    switch (currentMode) {
      case Mode::AUTO:   handleAutoMode();   break;
      case Mode::MANUAL: handleManualMode(); break;
      case Mode::LOCK:   handleLockMode();   break;
    }
  }

  // 11. Google Sheets logger
  gsheetsUpdate();

  // 12. Web dashboard HTTP handler
  webDashboardUpdate();
}

// ============================================================
//  updateLEDs()
// ============================================================
void updateLEDs() {
  for (int i = 0; i < NUM_LEDS; i++) {
    if (LEDS[i] == POWER_LED) {
      digitalWrite(LEDS[i], HIGH);
    } else if (LEDS[i] == FAULT_LED) {
      // faults.cpp owns FAULT_LED
    } else {
      digitalWrite(LEDS[i], (LEDS[i] == modeLED) ? HIGH : LOW);
    }
  }
}

// ============================================================
//  checkRotarySwitch()
//  Reads the 3-position rotary mode selector every loop().
//  Only acts on change — no blocking, no delay.
//
//  Pin states (INPUT_PULLUP, common → GND):
//    AUTO   : NO1 LOW,  NO2 HIGH
//    MANUAL : NO1 LOW,  NO2 LOW
//    LOCK   : NO1 HIGH, NO2 LOW
//    INVALID: NO1 HIGH, NO2 HIGH (both open — hold last mode)
// ============================================================
void checkRotarySwitch() {
  bool no1 = (digitalRead(MODE_SELECTOR_PIN1) == LOW);
  bool no2 = (digitalRead(MODE_SELECTOR_PIN2) == LOW);

  Mode newMode;
  int  newLED;

  if      (no1 && !no2) { newMode = Mode::AUTO;   newLED = AUTO_LED;   }
  else if (no1 && no2)  { newMode = Mode::MANUAL; newLED = MANUAL_LED; }
  else if (!no1 && no2) { newMode = Mode::LOCK;   newLED = LOCK_LED;   }
  else {
    // Both open — invalid position, hold current mode
    Serial.println("[ROTARY] INVALID — both contacts open, holding last mode.");
    return;
  }

  if (newMode != currentMode) {
    currentMode = newMode;
    modeLED     = newLED;
    updateLEDs();
    updateLCD();
    buzzerPlay(1, 1000, 100);
    Serial.printf("[ROTARY] Mode → %s\n",
                  newMode == Mode::AUTO   ? "AUTO" :
                  newMode == Mode::MANUAL ? "MANUAL" : "LOCK");
  }
}


// ============================================================
//  printStatus()
// ============================================================
void printStatus() {
  Serial.println("\n══════ SYSTEM STATUS ════════════════");
  Serial.printf("  Mode:         %s%s\n",
                currentMode == Mode::AUTO   ? "AUTO" :
                currentMode == Mode::MANUAL ? "MANUAL" : "LOCK",
                isOverrideActive ? " (OVERRIDE)" : "");
  Serial.printf("  Motor:        %s\n",  motorStatus.c_str());
  Serial.printf("  Stall:        %s\n",  isBlockDetected ? "YES" : "no");
  Serial.println("── Indoor Sensors ───────────────────");
  Serial.printf("  Temp:         %.2f °C  (DHT valid: %s)\n",
                currentTemp, dhtValid ? "yes" : "NO");
  Serial.printf("  Humidity:     %.2f %%\n",   currentHumidity);
  Serial.printf("  Light:        %d %%\n",     lightPercent);
  Serial.printf("  Current:      %.2f mA  (INA valid: %s)\n",
                current_mA, inaValid ? "yes" : "NO");
  Serial.printf("  Pot (raw):    %d\n",        analogRead(POT_PIN));
  Serial.println("── Outdoor (ESP-NOW) ────────────────");
  Serial.printf("  Wind:         %.1f km/h\n", outdoorWindKmh);
  Serial.printf("  Rain:         %s\n",        outdoorRain ? "YES" : "no");
  Serial.printf("  Storm lock:   %s\n",        stormLockoutActive ? "ACTIVE" : "clear");
  Serial.println("── Connectivity ─────────────────────");
  Serial.printf("  WiFi:         %s\n",  wifiConnected   ? "connected" : "NOT connected");
  Serial.printf("  ESP-NOW:      %s\n",  espNowConnected ? "connected" : "waiting...");
  if (wifiConnected) {
    Serial.printf("  Dashboard:    http://%s/\n", WiFi.localIP().toString().c_str());
  }
  Serial.println("── Setpoints (runtime) ──────────────");
  Serial.printf("  Temp open:    %.1f °C\n",  sp_tempOpen);
  Serial.printf("  Temp close:   %.1f °C\n",  sp_tempClose);
  Serial.printf("  Humidity:     %.0f %%\n",  sp_humidity);
  Serial.printf("  Wind close:   %.0f km/h\n", sp_windClose);
  Serial.println("── Google Sheets ────────────────────");
  Serial.printf("  Last upload:  %s\n",  gsheetsNeverLogged ? "not yet" : gsheetsLastUploadTime.c_str());
  Serial.printf("  Last result:  %s\n",  gsheetsNeverLogged ? "--" : (gsheetsLastUploadOk ? "OK" : "FAILED"));
  Serial.println("── Faults ───────────────────────────");
  Serial.printf("  E-Stop:       %s\n",  faultEStop     ? "FAULT" : "ok");
  Serial.printf("  INA219:       %s\n",  faultSensorINA ? "FAULT" : "ok");
  Serial.printf("  DHT22:        %s\n",  faultSensorDHT ? "FAULT" : "ok");
  Serial.printf("  LDR:          %s\n",  faultLDR       ? "FAULT" : "ok");
  Serial.printf("  ESP-NOW:      %s\n",  faultEspNow    ? "FAULT" : "ok");
  Serial.printf("  WiFi:         %s\n",  faultNoWifi    ? "FAULT" : "ok");
  Serial.printf("  Any active:   %s\n",  anyFaultActive() ? "YES" : "no");
  Serial.println("═════════════════════════════════════\n");
}

