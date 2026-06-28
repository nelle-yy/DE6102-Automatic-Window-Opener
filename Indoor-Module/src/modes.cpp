// ============================================================
//  modes.cpp — AUTO / MANUAL / LOCK Mode Handlers
//
//  AUTO:   Closed-loop position control.
//          Opens to AUTO_OPEN_TARGET_PCT when temp OR humidity
//          exceeds threshold AND light is sufficient.
//          Closes on rain, high wind, storm lockout, cold, or dark.
//          Weather close is latched — drives fully to 0% even if
//          conditions clear mid-travel. Teacher override → MANUAL.
//  MANUAL: Open/Close buttons drive the actuator directly.
//          FAILSAFE: rain, wind, or storm lockout overrides buttons
//          and force-closes to 0% (same latch as AUTO).
//  LOCK:   Motor runs closed until position reaches 0%, then holds.
//          Row 1 always shows T/H — no state messages.
//
//  Thresholds: reads sp_tempOpen, sp_tempClose, sp_humidity,
//  sp_windClose from state.h — set at boot from config.h defaults,
//  overridable at runtime via the web dashboard without recompiling.
// ============================================================
#include "modes.h"
#include "config.h"
#include "state.h"
#include "motor.h"
#include "buzzer.h"
#include "display.h"
#include "espnow_manager.h"
#include <Arduino.h>

// ── Wind open hysteresis ──────────────────────────────────────
// sp_windClose is the close threshold (from state.h / dashboard).
// Wind must drop 5 km/h below that before we allow opening again.
static const float WIND_OPEN_HYSTERESIS_KMH = 5.0f;

// ── Storm lockout duration ────────────────────────────────────
static const unsigned long STORM_LOCKOUT_MS = 30000UL;   // DEMO: 30 s
// static const unsigned long STORM_LOCKOUT_MS = 1800000UL; // REAL: 30 min

// ── Debounce ─────────────────────────────────────────────────
static unsigned long lastDebounceTime = 0;

// ── Serial print throttle ────────────────────────────────────
static unsigned long lastManualPrint   = 0;
static unsigned long lastAutoprint     = 0;
const  unsigned long MANUAL_PRINT_INTERVAL = 500;
const  unsigned long AUTO_PRINT_INTERVAL   = 2000;

// ── Weather close latch ───────────────────────────────────────
// Set when rain, wind, or storm lockout triggers a force-close.
// Stays true until position reaches 0% — prevents stopping mid-close
// if conditions flicker off during travel. Shared by AUTO and MANUAL.
static bool weatherCloseLatch = false;

// ── Mode change tracking ──────────────────────────────────────
static Mode lastMode = Mode::LOCK;  // forces reset block to run on first AUTO entry

// ── LOCK: run-once flag ───────────────────────────────────────
// Set true once window reaches 0% in LOCK mode. Motor stays idle
// until mode is changed and re-entered.
static bool lockDone = false;

// ── AUTO: open/close arm flags ────────────────────────────────
// Prevent re-triggering after target reached. Re-arms only when
// the condition goes away and comes back again.
static bool openArmed  = true;
static bool closeArmed = true;



// ============================================================
//  windowPositionPct()
//  Converts raw pot ADC to 0-100 % using calibrated limits.
//  0 % = fully closed, 100 % = fully open.
// ============================================================
static int windowPositionPct() {
  int raw = analogRead(POT_PIN);
  int pct = map(raw, POT_CLOSE_LIMIT, POT_OPEN_LIMIT, 0, 100);
  pct = constrain(pct, 0, 100);
  if (pct <= 5)  pct = 0;    // snap to fully closed — suppress ADC noise
  if (pct >= 97) pct = 100;  // snap to fully open
  return pct;
}

// ============================================================
//  driveToPosition()
//  Drives motor toward targetPct and stops within deadband.
//  Called every loop() from handleAutoMode() — non-blocking.
//  Returns true when position is within POSITION_DEADBAND_PCT.
// ============================================================
static bool driveToPosition(int targetPct) {
  int pos = windowPositionPct();
  int err = targetPct - pos;
  Serial.printf("[AUTO] TARGET: %d%% | POS: %d%% | Error: %d%%\n",
                targetPct, pos, err);

  if (abs(err) <= POSITION_DEADBAND_PCT) {
    Serial.println("[AUTO] Position reached.");
    stopMotor();
    return true;
  }
  if (err > 0) motorOpen();
  else         motorClose();
  return false;
}

// ============================================================
//  checkStormLockout() — call every loop()
//  Uses sp_windClose (runtime-adjustable) as the trigger threshold.
// ============================================================
void checkStormLockout() {
  if (!espnow_valid()) return;

  float wind = outdoorWindKmh;
  bool  rain = outdoorRain;

  // Trigger: wind >= sp_windClose AND rain together
  if (wind >= sp_windClose && rain) {
    if (!stormLockoutActive) {
      stormLockoutActive = true;
      stormLockoutStart  = millis();
      Serial.println("[STORM] Lockout ACTIVATED (wind+rain).");
      Serial.printf("[STORM] Wind: %.1f km/h (threshold: %.0f) | Rain: YES\n",
                    wind, sp_windClose);
      Serial.printf("[STORM] Duration: %lu s\n", STORM_LOCKOUT_MS / 1000);
      buzzerPlay(3, 600, 200);
      showTempMessage("STORM LOCKOUT!");
    } else {
      stormLockoutStart = millis();  // Extend while storm persists
    }
  }

  // Release: timer expired AND conditions cleared
  if (stormLockoutActive) {
    float windOpenKmh = sp_windClose - WIND_OPEN_HYSTERESIS_KMH;
    bool timerExpired = (millis() - stormLockoutStart >= STORM_LOCKOUT_MS);
    bool stormGone    = (wind < windOpenKmh && !rain);

    if (timerExpired && stormGone) {
      stormLockoutActive = false;
      Serial.println("[STORM] Lockout CLEARED — conditions safe.");
      buzzerPlay(1, 1500, 200);
      showTempMessage("STORM CLEARED");
    } else if (timerExpired && !stormGone) {
      stormLockoutStart = millis();
      Serial.println("[STORM] Timer expired but storm still active — extending.");
    }
  }
}

// ============================================================
//  checkOverrideButton() — call every loop()
// ============================================================
void checkOverrideButton() {
  if (currentMode != Mode::AUTO) return;

  bool buttonPressed = (digitalRead(OVERRIDE_BUTTON) == LOW);

  if (buttonPressed && !isOverrideActive
      && (millis() - lastDebounceTime > DEBOUNCE_DELAY_MS)) {
    isOverrideActive  = true;
    overrideStartTime = millis();
    lastDebounceTime  = millis();
    Serial.println("[MODE] Teacher override STARTED.");
    buzzerPlay(2, 1200, 100);
    updateLCD();
  }

  if (isOverrideActive) {
    if (millis() - overrideStartTime >= OVERRIDE_DURATION_MS) {
      isOverrideActive = false;
      Serial.println("[MODE] Override expired — returning to AUTO.");
      buzzerPlay(1, 800, 500);
      updateLCD();
      showTempMessage("OVERRIDE ENDED");
    }
  }
}

// ============================================================
//  handleAutoMode()
//
//  CLOSE priority (any one triggers):
//    1. Storm lockout active
//    2. Rain detected (ESP-NOW)        <- fail-safe close on rain
//    3. Wind >= sp_windClose
//    4. Temp < sp_tempClose
//    5. Light < LIGHT_THRESHOLD_PCT - LIGHT_HYSTERESIS
//
//  OPEN (all must be true):
//    1. No force-close condition
//    2. Temp > sp_tempOpen  OR  humidity > sp_humidity
//    3. Light > LIGHT_THRESHOLD_PCT
//    -> Closed-loop: drives to AUTO_OPEN_TARGET_PCT and holds
//
//  ESP-NOW unavailable -> hold current position (safe default)
// ============================================================
void handleAutoMode() {
  if (isOverrideActive) { handleManualMode(); return; }
  if (isBlockDetected)  return;

  // ── Statics declared first so reset block can reach them ─────────
  static bool          closingInProgress = false;
  static bool          openingInProgress = false;
  static bool          inCooldown        = false;
  static unsigned long cooldownStart     = 0;

  // ── Mode entry reset ──────────────────────────────────────────
  if (lastMode != Mode::AUTO) {
    lastMode          = Mode::AUTO;
    openArmed         = true;
    closeArmed        = true;
    closingInProgress = false;
    openingInProgress = false;
    inCooldown        = false;
  }

  bool outdoorReady  = espnow_valid();
  bool forceClose    = false;
  bool holdDueToWind = false;

  if (outdoorReady) {
    float wind        = outdoorWindKmh;
    bool  rain        = outdoorRain;
    float windOpenKmh = sp_windClose - WIND_OPEN_HYSTERESIS_KMH;

    if (rain || wind >= sp_windClose || stormLockoutActive) {
      weatherCloseLatch = true;   // set latch — held until fully closed
    } else if (wind >= windOpenKmh) {
      holdDueToWind = true;
    }
  }

  // If latch set, clear only once fully closed
  if (weatherCloseLatch && windowPositionPct() == 0) {
    weatherCloseLatch = false;
    Serial.println("[AUTO] Weather close latch cleared — fully closed.");
  }
  if (weatherCloseLatch) forceClose = true;

  // Throttled serial
  if (millis() - lastAutoprint >= AUTO_PRINT_INTERVAL) {
    lastAutoprint = millis();
    Serial.printf("[AUTO] Pos:%d%% T:%.1fC Hum:%.1f%% Light:%d%% | "
                  "Wind:%.1fkm/h Rain:%s Lockout:%s | "
                  "SP: To=%.0f Tc=%.0f H=%.0f W=%.0f\n",
                  windowPositionPct(), currentTemp, currentHumidity, lightPercent,
                  outdoorWindKmh, outdoorRain ? "YES" : "no",
                  stormLockoutActive ? "YES" : "no",
                  sp_tempOpen, sp_tempClose, sp_humidity, sp_windClose);
  }

  // Force close — latched until fully closed
  if (forceClose) {
    driveToPosition(0);
    setRow1(stormLockoutActive ? "STORM LOCKOUT   " :
                    outdoorRain        ? "CLOSING:RAIN    " :
                                         "CLOSING:WIND    ");
    return;
  }

  // Hold: wind in hysteresis band
  if (holdDueToWind) {
    stopMotor();
    setRow1("HOLD: WIND HIGH ");
    return;
  }

  // Indoor conditions
  bool tooHot   = currentTemp     >  sp_tempOpen;
  bool tooCold  = currentTemp     <  sp_tempClose;
  bool stuffy   = currentHumidity >  sp_humidity;
  bool lightOk  = lightPercent    >  LIGHT_THRESHOLD_PCT;
  bool tooDark  = lightPercent    <  (LIGHT_THRESHOLD_PCT - LIGHT_HYSTERESIS);

  bool shouldOpen  = (tooHot || stuffy) && lightOk;
  bool shouldClose = tooCold || tooDark;

  int pos = windowPositionPct();

  // ── Post-move cooldown ────────────────────────────────────────
  // After reaching target, wait 3s before evaluating conditions again.
  // forceClose bypasses this — weather/storm always acts immediately.
  if (inCooldown) {
    stopMotor();
    char cbuf[17];
    snprintf(cbuf, sizeof(cbuf), "T:%.0fC H:%.0f%% P:%d%%",
             currentTemp, currentHumidity, pos);
    setRow1(cbuf);
    if (millis() - cooldownStart >= 3000) {
      inCooldown = false;
      Serial.println("[AUTO] Cooldown done — resuming evaluation.");
    }
    return;
  }

  // Re-arm when condition clears
  if (!shouldOpen)  openArmed  = true;
  if (!shouldClose) closeArmed = true;

  // Trigger on armed condition edge
  if (shouldClose && closeArmed && !closingInProgress && !openingInProgress) {
    closingInProgress = true;
    closeArmed        = false;
    Serial.println("[AUTO] Close triggered — driving fully closed.");
  }
  if (shouldOpen && openArmed && !openingInProgress && !closingInProgress) {
    openingInProgress = true;
    openArmed         = false;
    Serial.println("[AUTO] Open triggered — driving to target.");
  }

  // Execute latch — stop motor and clear flag once target reached
  if (closingInProgress) {
    setRow1("CLOSING...      ");
    if (driveToPosition(0)) {
      closingInProgress = false;
      inCooldown        = true;
      cooldownStart     = millis();
      Serial.println("[AUTO] Fully closed — cooldown started.");
    }
    return;
  }

  if (openingInProgress) {
    setRow1("OPENING...      ");
    if (driveToPosition(AUTO_OPEN_TARGET_PCT)) {
      openingInProgress = false;
      inCooldown        = true;
      cooldownStart     = millis();
      Serial.println("[AUTO] Target reached — cooldown started.");
    }
    return;
  }

  // Idle — hold position and show status
  stopMotor();
  char buf[17];
  snprintf(buf, sizeof(buf), "T:%.0fC H:%.0f%% P:%d%%",
           currentTemp, currentHumidity, pos);
  setRow1(buf);
}
// ============================================================
//  handleManualMode()
//  Teacher has full control. Position shown as % on LCD.
//  Pot limits prevent over-travel at both ends.
//
//  FAILSAFE: rain, wind >= threshold, or storm lockout overrides
//  buttons and force-closes the window. Latch clears at 0%.
// ============================================================
void handleManualMode() {
  if (isBlockDetected) return;
  lastMode = Mode::MANUAL;  // ensure AUTO re-entry triggers its reset block

  int  pos = windowPositionPct();
  char buf[17];

  // ── Weather failsafe — same latch as AUTO ─────────────────
  if (espnow_valid()) {
    if (outdoorRain || outdoorWindKmh >= sp_windClose || stormLockoutActive) {
      weatherCloseLatch = true;
    }
  }
  if (weatherCloseLatch && pos == 0) {
    weatherCloseLatch = false;
    Serial.println("[MANUAL] Weather close latch cleared — fully closed.");
  }

  if (weatherCloseLatch) {
    driveToPosition(0);
    setRow1(stormLockoutActive ? "STORM LOCKOUT   " :
                    outdoorRain        ? "CLOSING:RAIN    " :
                                         "CLOSING:WIND    ");
    if (millis() - lastManualPrint >= MANUAL_PRINT_INTERVAL) {
      lastManualPrint = millis();
      Serial.printf("[MANUAL] Weather failsafe — closing. Pos: %d%%\n", pos);
    }
    return;
  }

  // ── Normal manual button control ──────────────────────────
  bool openBtn  = (digitalRead(OPEN_BUTTON)  == LOW);
  bool closeBtn = (digitalRead(CLOSE_BUTTON) == LOW);

  if (openBtn && !closeBtn) {
    motorOpen();
    snprintf(buf, sizeof(buf), "OPENING  Pos:%d%%", pos);
    if (millis() - lastManualPrint >= MANUAL_PRINT_INTERVAL) {
      lastManualPrint = millis();
      Serial.printf("[MANUAL] Opening — Pos: %d%%\n", pos);
    }
  } else if (closeBtn && !openBtn) {
    motorClose();
    snprintf(buf, sizeof(buf), "CLOSING  Pos:%d%%", pos);
    if (millis() - lastManualPrint >= MANUAL_PRINT_INTERVAL) {
      lastManualPrint = millis();
      Serial.printf("[MANUAL] Closing — Pos: %d%%\n", pos);
    }
  } else {
    stopMotor();
    snprintf(buf, sizeof(buf), "IDLE     Pos:%d%%", pos);
  }

  setRow1(buf);
}

// ============================================================
//  handleLockMode()
//  On mode entry: drives closed until pos == 0, then sets lockDone.
//  Once lockDone: motor stays idle — no further position checks.
//  Row 1 always shows T/H.
// ============================================================
void handleLockMode() {
  if (isBlockDetected) return;

  // Reset on mode entry
  if (lastMode != Mode::LOCK) {
    lastMode = Mode::LOCK;
    lockDone = false;
    Serial.println("[LOCK] Mode entered — closing to 0%.");
  }

  if (!lockDone) {
    int pos = windowPositionPct();
    if (pos > 0) {
      motorClose();
      static unsigned long lastLockPrint = 0;
      if (millis() - lastLockPrint >= MANUAL_PRINT_INTERVAL) {
        lastLockPrint = millis();
        Serial.printf("[LOCK] Closing — Pos: %d%%\n", pos);
      }
    } else {
      stopMotor();
      lockDone = true;
      Serial.println("[LOCK] Fully closed — idling.");
    }
  } else {
    stopMotor();
  }

  char buf[17];
  snprintf(buf, sizeof(buf), "T:%.0fC H:%.0f%%", currentTemp, currentHumidity);
  setRow1(buf);
}

// ============================================================
//  displayModeStatus() — called by faults.cpp when no faults
// ============================================================
void displayModeStatus() {
  switch (currentMode) {
    case Mode::AUTO: {
      if (isOverrideActive) break;  // handleManualMode() owns row 1 during override
      char buf[17];
      snprintf(buf, sizeof(buf), "T:%.0fC H:%.0f%% P:%d%%",
              currentTemp, currentHumidity, windowPositionPct());
      setRow1(buf);
      break;
    }
    case Mode::MANUAL:
      // handleManualMode() owns row 1 entirely
      break;
    case Mode::LOCK:
      // handleLockMode() owns row 1 entirely
      break;
  }
}
