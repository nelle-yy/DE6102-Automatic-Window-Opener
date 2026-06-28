#pragma once
// ============================================================
//  state.h — Shared Runtime State (extern declarations)
//  All definitions live in state.cpp.
//  Every file that needs shared variables includes this header.
// ============================================================
#include <Arduino.h>

// ── OPERATING MODE ───────────────────────────────────────────
enum class Mode { AUTO, MANUAL, LOCK };
extern Mode currentMode;
extern int  modeLED;

// ── SENSOR VALUES ────────────────────────────────────────────
extern float currentTemp;
extern float currentHumidity;
extern int   lightPercent;
extern float current_mA;

// ── SENSOR VALIDITY FLAGS ────────────────────────────────────
extern bool dhtValid;
extern bool inaValid;

// ── MOTOR & ACTUATOR STATE ───────────────────────────────────
extern String motorStatus;

// ── STALL / BLOCK DETECTION ──────────────────────────────────
extern bool isBlockDetected;

// ── OVERRIDE STATE ───────────────────────────────────────────
extern bool          isOverrideActive;
extern unsigned long overrideStartTime;

// ── CONNECTIVITY FLAGS ───────────────────────────────────────
extern bool wifiConnected;
extern bool espNowConnected;

// ── OUTDOOR MODULE DATA (written by espnow_manager.h callback) ──
extern float outdoorWindKmh;    // km/h — latest from outdoor module
extern bool  outdoorRain;       // true = rain detected
extern float outdoorTempC;
extern float outdoorHumidity;
extern bool  outdoorDhtValid;

// ── STORM LOCKOUT (managed by checkStormLockout() in modes.cpp) ─
extern bool          stormLockoutActive;
extern unsigned long stormLockoutStart;

// ── FAULT FLAGS ──────────────────────────────────────────────
extern bool faultNoWifi;
extern bool faultSensorDHT;
extern bool faultSensorINA;
extern bool faultEStop;
extern bool faultEspNow;
extern bool faultLDR;           // photoresistor stuck/disconnected

extern bool anyFaultActive();   // returns true if any fault flag is set

// ── LCD / MESSAGE STATE ──────────────────────────────────────
extern bool          clearMsgPending;
extern unsigned long msgClearTime;
extern bool          isShowingStatus;
extern unsigned long statusMsgStartTime;

// ── RUNTIME-ADJUSTABLE SETPOINTS ─────────────────────────────
// Initialised from config.h defaults in state.cpp.
// Web dashboard overwrites these via sp_* vars in web_dashboard.cpp.
// modes.cpp reads sp_* directly — no recompile needed to change them.
// NOTE: these reset to config.h defaults on power cycle.
extern float sp_tempOpen;    // Open if temp exceeds this (°C)
extern float sp_tempClose;   // Close if temp drops below this (°C)
extern float sp_humidity;    // Open for ventilation if humidity exceeds this (%)
extern float sp_windClose;   // Force-close if wind exceeds this (km/h)
