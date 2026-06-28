// ============================================================
//  display.cpp — LCD1602 I2C (PCF8574 @ 0x27)
//  Wiring: 5V VCC, SparkFun level shifter on SDA/SCL
//  I2C pins: SDA=21, SCL=22 (standard ESP32 DevKit)
//
//  Single cache for each row — lcd.print() only called when
//  content actually changes. All callers can write freely.
// ============================================================
#include "display.h"
#include "config.h"
#include "state.h"
#include <LiquidCrystal_I2C.h>

extern bool anyFaultActive();

static LiquidCrystal_I2C lcd(0x27, 16, 2);

// ── Single source of truth for what's on each row ────────────
static char cachedRow0[17] = "";
static char cachedRow1[17] = "";

// ── Internal write helpers ────────────────────────────────────
static void writeRow0(const char* msg) {
  char padded[17];
  snprintf(padded, sizeof(padded), "%-16.16s", msg);
  if (strncmp(padded, cachedRow0, 16) != 0) {
    strncpy(cachedRow0, padded, 16);
    cachedRow0[16] = '\0';
    lcd.setCursor(0, 0);
    lcd.print(cachedRow0);
  }
}

static void writeRow1(const char* msg) {
  char padded[17];
  snprintf(padded, sizeof(padded), "%-16.16s", msg);
  static unsigned long lastRow1Write = 0;
  if (strncmp(padded, cachedRow1, 16) == 0) return;       // no change
  if (millis() - lastRow1Write < 500) return;              // too soon
  strncpy(cachedRow1, padded, 16);
  cachedRow1[16] = '\0';
  lcd.setCursor(0, 1);
  lcd.print(cachedRow1);
  lastRow1Write = millis();
}

// ── Init ─────────────────────────────────────────────────────
void displayInit() {
  lcd.init();
  lcd.backlight();
  writeRow0("SYSTEM START");
}

// ── Redraw row 0 with current mode ───────────────────────────
void updateLCD() {
  switch (currentMode) {
    case Mode::AUTO:
      writeRow0(isOverrideActive ? "MODE: OVERRIDE" : "MODE: AUTO");
      break;
    case Mode::MANUAL:
      writeRow0("MODE: MANUAL");
      break;
    case Mode::LOCK:
      writeRow0("MODE: LOCKED");
      break;
  }
}

// ── Show a timed message on row 1 ────────────────────────────
void showTempMessage(const String& msg) {
  writeRow1(msg.c_str());
  msgClearTime    = millis();
  clearMsgPending = true;
}

// ── Must be called every loop() ──────────────────────────────
void displayUpdate() {
  if (clearMsgPending && (millis() - msgClearTime >= MSG_CLEAR_DELAY_MS)) {
    writeRow1("");
    clearMsgPending = false;
  }
}

// ── Write to row 0 ───────────────────────────────────────────
void displaySetRow0(const String& msg) {
  writeRow0(msg.c_str());
}

// ── Write to row 1 (guarded) ─────────────────────────────────
void setRow1(const String& msg) {
  if (clearMsgPending) return;
  if (anyFaultActive()) return;
  writeRow1(msg.c_str());
}

// ── Direct row 1 write for faults.cpp only ───────────────────
void displaySetRow1(const String& msg) {
  writeRow1(msg.c_str());
}
