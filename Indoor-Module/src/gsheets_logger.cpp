// ============================================================
//  gsheets_logger.cpp — Google Sheets Data Logger
//
//  Uses mobizt/ESP-Google-Sheet-Client library.
//  Authenticates via Google Service Account (OAuth2).
//  NTP provides real timestamps — no RTC needed.
//
//  Non-blocking: GSheet.ready() and the append call are both
//  fast when the token is fresh. Token refresh happens in the
//  background when GSheet.ready() is called each loop().
// ============================================================
#include "gsheets_logger.h"
#include "config.h"
#include "state.h"
#include <Arduino.h>
#include <WiFi.h>
#include <ESP_Google_Sheet_Client.h>
#include "time.h"

// ── Upload status globals (declared extern in header) ────────
bool   gsheetsLastUploadOk   = false;
bool   gsheetsNeverLogged    = true;
String gsheetsLastUploadTime = "--:--";

// ── Internal timing ──────────────────────────────────────────
static unsigned long lastLogMs    = 0;
static bool          headerWritten = false;

// ── NTP helpers ──────────────────────────────────────────────
// Returns current epoch time via NTP (0 if not yet synced)
static unsigned long getEpochTime() {
  time_t now;
  struct tm ti;
  if (!getLocalTime(&ti)) return 0;
  time(&now);
  return (unsigned long)now;
}

// Returns "HH:MM DD/MM/YYYY" string for LCD / dashboard display
static String getTimeString() {
  struct tm ti;
  if (!getLocalTime(&ti)) return "--:--";
  char buf[20];
  snprintf(buf, sizeof(buf), "%02d:%02d %02d/%02d/%04d",
           ti.tm_hour, ti.tm_min,
           ti.tm_mday, ti.tm_mon + 1, ti.tm_year + 1900);
  return String(buf);
}

// Returns "HH:MM" only — used for dashboard last-logged field
static String getHHMM() {
  struct tm ti;
  if (!getLocalTime(&ti)) return "--:--";
  char buf[6];
  snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
  return String(buf);
}

// ── Window position helper ────────────────────────────────────
// Mirrors windowPositionPct() in modes.cpp — kept local to avoid
// coupling this file to modes.cpp internals.
static int positionPct() {
  int raw = analogRead(POT_PIN);
  int pct = map(raw, POT_CLOSE_LIMIT, POT_OPEN_LIMIT, 0, 100);
  return constrain(pct, 0, 100);
}

// ── Mode string helper ────────────────────────────────────────
static const char* modeStr() {
  if (isOverrideActive)    return "OVERRIDE";
  switch (currentMode) {
    case Mode::AUTO:   return "AUTO";
    case Mode::MANUAL: return "MANUAL";
    case Mode::LOCK:   return "LOCK";
  }
  return "UNKNOWN";
}

// ── Active faults summary string ─────────────────────────────
static String faultSummary() {
  if (!anyFaultActive()) return "none";
  String s = "";
  if (faultEStop)     s += "ESTOP ";
  if (faultSensorINA) s += "INA219 ";
  if (faultSensorDHT) s += "DHT22 ";
  if (faultLDR)       s += "LDR ";
  if (faultEspNow)    s += "ESPNOW ";
  if (faultNoWifi)    s += "WIFI ";
  s.trim();
  return s;
}

// ── Token status callback (required by library) ──────────────
static void tokenStatusCallback(TokenInfo info) {
  if (info.status == token_status_error) {
    Serial.printf("[GSHEETS] Token error: %s\n",
                  GSheet.getTokenError(info).c_str());
  } else {
    Serial.printf("[GSHEETS] Token status: %s\n",
                  GSheet.getTokenStatus(info).c_str());
  }
}

// ── Write header row on first boot ───────────────────────────
// static void writeHeader() {
//   FirebaseJson valueRange;
//   valueRange.add("majorDimension", "ROWS");
//   valueRange.set("values/[0]/[0]", "Timestamp");
//   valueRange.set("values/[0]/[1]", "Temp (C)");
//   valueRange.set("values/[0]/[2]", "Humidity (%)");
//   valueRange.set("values/[0]/[3]", "Light (%)");
//   valueRange.set("values/[0]/[4]", "Wind (km/h)");
//   valueRange.set("values/[0]/[5]", "Rain");
//   valueRange.set("values/[0]/[6]", "Position (%)");
//   valueRange.set("values/[0]/[7]", "Motor");
//   valueRange.set("values/[0]/[8]", "Mode");
//   valueRange.set("values/[0]/[9]", "Faults");

//   FirebaseJson response;
//   GSheet.values.append(&response, GSHEETS_SPREADSHEET_ID,
//                        GSHEETS_SHEET_NAME "!A1", &valueRange);
//   // Ignore success/fail for header — data rows matter more
//   Serial.println("[GSHEETS] Header row written.");
// }

// ── Append one data row ───────────────────────────────────────
static void appendRow() {
  FirebaseJson valueRange;
  valueRange.add("majorDimension", "ROWS");

  valueRange.set("values/[0]/[0]", getTimeString());
  valueRange.set("values/[0]/[1]", (double)currentTemp);
  valueRange.set("values/[0]/[2]", (double)currentHumidity);
  valueRange.set("values/[0]/[3]", lightPercent);
  valueRange.set("values/[0]/[4]", (double)outdoorWindKmh);
  valueRange.set("values/[0]/[5]", outdoorRain ? "YES" : "no");
  valueRange.set("values/[0]/[6]", positionPct());
  valueRange.set("values/[0]/[7]", motorStatus);
  valueRange.set("values/[0]/[8]", modeStr());
  valueRange.set("values/[0]/[9]", faultSummary());

  FirebaseJson response;
  bool ok = GSheet.values.append(&response, GSHEETS_SPREADSHEET_ID,
                                  GSHEETS_SHEET_NAME "!A1", &valueRange);

  if (ok) {
    gsheetsLastUploadOk   = true;
    gsheetsNeverLogged    = false;
    gsheetsLastUploadTime = getHHMM();
    Serial.printf("[GSHEETS] Row appended OK at %s\n",
                  gsheetsLastUploadTime.c_str());
  } else {
    gsheetsLastUploadOk = false;
    Serial.printf("[GSHEETS] Append failed: %s\n",
                  GSheet.errorReason().c_str());
  }
}

// ============================================================
//  gsheetsInit() — call once in setup()
// ============================================================
void gsheetsInit() {
  // NTP time sync — required for OAuth2 token signing
  // NZ Standard Time = UTC+12, NZ Daylight Time = UTC+13
  configTime(12 * 3600, 3600, GSHEETS_NTP_SERVER);
  Serial.println("[GSHEETS] NTP configured (UTC+12, DST+1).");

  GSheet.setTokenCallback(tokenStatusCallback);
  GSheet.setPrerefreshSeconds(10 * 60);  // Refresh token 10 min before expiry
  GSheet.begin(GSHEETS_CLIENT_EMAIL, GSHEETS_PROJECT_ID, GSHEETS_PRIVATE_KEY);

  Serial.println("[GSHEETS] Google Sheets logger initialised.");
}

// ============================================================
//  gsheetsUpdate() — call every loop()
// ============================================================
void gsheetsUpdate() {
  // Must call ready() every loop — drives token refresh internally
  bool ready = GSheet.ready();

  if (!ready) return;                         // Auth not ready yet
  if (!wifiConnected) return;                 // No WiFi — skip silently

  unsigned long now = millis();

  // // Write header once on first successful auth
  // if (!headerWritten) {
  //   headerWritten = true;
  //   writeHeader();
  //   lastLogMs = now;  // Start interval from now, not from boot
  //   return;
  // }

  if (!headerWritten) {
    headerWritten = true;
    lastLogMs = now;
    return;
  }

  // Append a data row on interval
  if (now - lastLogMs >= GSHEETS_LOG_INTERVAL_MS) {
    lastLogMs = now;
    appendRow();
  }
}
