// ============================================================
//  motor.cpp — BTS7960 H-bridge Control + Stall Recovery
//
//  Stall recovery sequence (non-blocking FSM):
//    IDLE → (current > threshold) →
//    STOP (brief) → RETRACT (STALL_RETRACT_MS) → STOP → IDLE
//    During recovery: sets isBlockDetected, fault LED via faults.h
// ============================================================
#include "motor.h"
#include "config.h"
#include "state.h"
#include "buzzer.h"
#include "display.h"
#include <Arduino.h>

// ── Stall detection state ─────────────────────────────────────
static unsigned long motorStartTime = 0;
static bool          motorRunning   = false;
static unsigned long stallPauseStart = 0;      // AUTO mode: when pause began
static bool          stallPausing    = false;  // AUTO mode: waiting out pause

// ── Init ─────────────────────────────────────────────────────
void motorInit() {
  // analogWrite() on ESP32 Core 2.x manages LEDC channels internally.
  // No ledcSetup/ledcAttachPin needed — analogWrite() does it on first call.

  pinMode(R_EN_PIN, OUTPUT);
  pinMode(L_EN_PIN, OUTPUT);
  digitalWrite(R_EN_PIN, HIGH);
  digitalWrite(L_EN_PIN, HIGH);

  analogWrite(RPWM_PIN, 0);
  analogWrite(LPWM_PIN, 0);

  Serial.println("[MOTOR] BTS7960 initialised.");
}

// ── Drive commands ────────────────────────────────────────────
void motorOpen() {
  Serial.println("[MOTOR] motorOpen() called.");
  analogWrite(RPWM_PIN, MOTOR_SPEED);
  analogWrite(LPWM_PIN, 0);
  if (!motorRunning) {
    motorStartTime = millis();  // Only reset timer on transition to running
  }
  motorStatus    = "OPENING";
  motorRunning   = true;
}

void motorClose() {
  Serial.println("[MOTOR] motorClose() called.");
  analogWrite(RPWM_PIN, 0);
  analogWrite(LPWM_PIN, MOTOR_SPEED);
  if (!motorRunning) {
    motorStartTime = millis();  // Only reset timer on transition to running
  }
  motorStatus    = "CLOSING";
  motorRunning   = true;
}

void stopMotor() {
  Serial.println("[MOTOR] stopMotor() called.");
  analogWrite(RPWM_PIN, 0);
  analogWrite(LPWM_PIN, 0);
  motorStatus  = "IDLE";
  motorRunning = false;
}

// ── motorUpdate() — call every loop() ────────────────────────
//
//  MANUAL mode behaviour:
//    Current exceeds threshold → stop immediately, set isBlockDetected.
//    isBlockDetected clears only when current drops back below
//    STALL_CLEAR_MA (i.e. button released and motor not running).
//    This prevents re-drive while hand is still pressing.
//
//  AUTO mode behaviour:
//    Current exceeds threshold → stop, pause for STALL_PAUSE_MS,
//    then clear isBlockDetected so auto logic can resume closing.
//    Handles end-of-travel where the window hits the frame.
//
//  Startup inrush (STALL_IGNORE_MS) is ignored in both modes.
// ─────────────────────────────────────────────────────────────
void motorUpdate() {
  bool startupPeriod = motorRunning &&
                       (millis() - motorStartTime < STALL_IGNORE_MS);

  // ── Detect block ─────────────────────────────────────────────
  if (!isBlockDetected && !startupPeriod && current_mA > PINCH_THRESHOLD_MA && motorStatus == "OPENING") {
    isBlockDetected = true;
    stopMotor();
    buzzerPlay(2, 600, 150);
    showTempMessage("BLOCK DETECTED");
    Serial.printf("[MOTOR] Block detected — %.1f mA\n", current_mA);
    stallPausing = false;   // reset so AUTO/MANUAL blocks below start fresh
  }

  // ── AUTO mode: timed pause then resume ───────────────────────
  if (isBlockDetected && currentMode == Mode::AUTO) {
    if (!stallPausing) {
      stallPausing     = true;
      stallPauseStart  = millis();
      Serial.printf("[MOTOR] AUTO: pausing %lu ms before resume\n",
                    (unsigned long)STALL_PAUSE_MS);
    }
    if (millis() - stallPauseStart >= STALL_PAUSE_MS) {
      isBlockDetected = false;
      stallPausing    = false;
      Serial.println("[MOTOR] AUTO: pause done — resuming.");
    }
    return;
  }

  // ── MANUAL mode: quick timeout then clear ─────────────────────
  if (isBlockDetected && currentMode != Mode::AUTO) {
    if (!stallPausing) {
      stallPausing     = true;
      stallPauseStart  = millis();
      Serial.printf("[MOTOR] MANUAL: pausing %lu ms before clear\n",
                    (unsigned long)STALL_PAUSE_MS);
    }
    unsigned long elapsed = millis() - stallPauseStart;
    // Serial.printf("[MOTOR] MANUAL clear: elapsed=%lu ms, threshold=%lu ms, stallPausing=%s\n",
    //               elapsed, (unsigned long)STALL_PAUSE_MS, stallPausing ? "YES" : "no");
    if (elapsed >= STALL_PAUSE_MS) {
      isBlockDetected = false;
      stallPausing    = false;
      Serial.println("[MOTOR] MANUAL: block cleared.");
    }
  }
}
