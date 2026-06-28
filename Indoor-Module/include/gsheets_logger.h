// ============================================================
//  gsheets_logger.h — Google Sheets Data Logger
//  Appends one row every GSHEETS_LOG_INTERVAL_MS when WiFi
//  and internet are available. Fully non-blocking.
//
//  Row format (columns A–J):
//    Timestamp | Temp | Humidity | Light% | Wind | Rain |
//    Position% | Motor | Mode | Faults
// ============================================================
#pragma once
#include <WiFi.h>

// Call once in setup() — AFTER wifiBegin() and espnowInit()
void gsheetsInit();

// Call every loop() — handles auth token refresh and timed appends
void gsheetsUpdate();

// ── Upload status (read by web_dashboard.cpp) ────────────────
extern bool   gsheetsLastUploadOk;    // true = last attempt succeeded
extern bool   gsheetsNeverLogged;     // true = no successful log yet this session
extern String gsheetsLastUploadTime;  // "HH:MM" of last successful upload
