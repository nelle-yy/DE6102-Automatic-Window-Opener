// ============================================================
//  state.cpp — Global State Definitions
//  This file holds the one authoritative definition of every
//  variable declared extern in state.h.
// ============================================================
#include "state.h"
#include "config.h"

// ── OPERATING MODE ───────────────────────────────────────────
Mode currentMode = Mode::AUTO;
int  modeLED     = AUTO_LED;

// ── SENSOR VALUES ────────────────────────────────────────────
float currentTemp     = 0.0f;
float currentHumidity = 0.0f;
int   lightPercent    = 0;
float current_mA      = 0.0f;

// ── SENSOR VALIDITY FLAGS ────────────────────────────────────
bool dhtValid = true;
bool inaValid = true;

// ── MOTOR & ACTUATOR STATE ───────────────────────────────────
String motorStatus = "IDLE";

// ── STALL / BLOCK DETECTION ──────────────────────────────────
bool isBlockDetected = false;

// ── OVERRIDE STATE ───────────────────────────────────────────
bool          isOverrideActive  = false;
unsigned long overrideStartTime = 0;

// ── CONNECTIVITY FLAGS ───────────────────────────────────────
bool wifiConnected   = false;
bool espNowConnected = false;

// ── OUTDOOR MODULE DATA (populated by espnow_manager.h) ─────
float outdoorWindKmh = 0.0f;   // km/h — latest reading from outdoor module
bool  outdoorRain    = false;  // true = rain detected by outdoor module
float outdoorTempC    = 0.0f;
float outdoorHumidity = 0.0f;
bool  outdoorDhtValid = false;

// ── STORM LOCKOUT ────────────────────────────────────────────
bool          stormLockoutActive = false;
unsigned long stormLockoutStart  = 0;

// ── FAULT FLAGS ──────────────────────────────────────────────
bool faultNoWifi    = false;
bool faultSensorDHT = false;
bool faultSensorINA = false;
bool faultEStop     = false;
bool faultEspNow    = false;
bool faultLDR       = false;   // Photoresistor stuck/disconnected

bool anyFaultActive() {
  return faultNoWifi
      || faultSensorDHT
      || faultSensorINA
      || faultEStop
      || faultEspNow
      || faultLDR;
}

// ── LCD / MESSAGE STATE ──────────────────────────────────────
bool          clearMsgPending    = false;
unsigned long msgClearTime       = 0;
bool          isShowingStatus    = false;
unsigned long statusMsgStartTime = 0;

// ── RUNTIME-ADJUSTABLE SETPOINTS ─────────────────────────────
// Initialised from config.h compile-time defaults.
// Web dashboard overwrites these at runtime (RAM only — resets on power cycle).
float sp_tempOpen  = TEMP_THRESHOLD_OPEN;
float sp_tempClose = TEMP_THRESHOLD_CLOSE;
float sp_humidity  = HUMIDITY_THRESHOLD;
float sp_windClose = WIND_CLOSE_KMH_DEFAULT;
