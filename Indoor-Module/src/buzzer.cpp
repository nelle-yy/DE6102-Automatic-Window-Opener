// ============================================================
//  buzzer.cpp — Non-blocking Buzzer State Machine
//  Core 2.x: ledcWriteTone(channel, freq) — channel 2 matches
//  the ledcSetup(2,...) / ledcAttachPin(BUZZER_PIN, 2) in main.cpp
// ============================================================
#include "buzzer.h"
#include "config.h"
#include <Arduino.h>

#define BUZZER_CHANNEL 2  // Must match the channel set up in main.cpp

// Internal state
struct BuzzerState {
  bool          active     = false;
  int           count      = 0;       // Remaining on/off toggles
  unsigned long lastToggle = 0;
  int           freq       = 1000;
  int           duration   = 100;     // ms per on or off half
  bool          toneOn     = false;
};

static BuzzerState bz;

// ── Queue a new beep sequence ────────────────────────────────
// Resets lastToggle so timing starts fresh — prevents immediate
// fire if called while loop() was blocked (e.g. WiFi connect).
void buzzerPlay(int beeps, int freq, int duration) {
  bz.count      = beeps * 2;  // Each beep = 1 ON toggle + 1 OFF toggle
  bz.freq       = freq;
  bz.duration   = duration;
  bz.active     = true;
  bz.toneOn     = false;
  bz.lastToggle = millis();          // start timer fresh from now
  ledcWriteTone(BUZZER_CHANNEL, 0);  // ensure silent until first toggle fires
}

// ── Call every loop() ────────────────────────────────────────
void buzzerUpdate() {
  if (!bz.active) return;

  if (millis() - bz.lastToggle >= (unsigned long)bz.duration) {
    bz.lastToggle = millis();
    bz.toneOn = !bz.toneOn;

    // Core 2.x: ledcWriteTone(channel, freq) — 0 Hz = silent
    ledcWriteTone(BUZZER_CHANNEL, bz.toneOn ? bz.freq : 0);

    if (--bz.count <= 0) {
      bz.active = false;
      ledcWriteTone(BUZZER_CHANNEL, 0);  // Ensure silent when done
    }
  }
}
