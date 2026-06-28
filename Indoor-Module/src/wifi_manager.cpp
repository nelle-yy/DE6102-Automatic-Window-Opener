// ============================================================
//  wifi_manager.cpp — Non-blocking WiFi with Timeout
//
//  IMPORTANT — WIFI_AP_STA mode:
//    To use ESP-NOW and WiFi simultaneously, the indoor module
//    must run in WIFI_AP_STA mode (not WIFI_STA).
//    Ref: randomnerdtutorials.com/esp32-esp-now-wi-fi-web-server/
//
//    The outdoor module scans for the router SSID, finds the
//    channel, and locks onto it before init-ing ESP-NOW.
//    This makes channel matching automatic — no hardcoding needed.
//
//  Sequence:
//    1. setup() calls wifiBegin()  → shows "Connecting WiFi.."
//    2. loop() calls wifiUpdate()  → polls status every 500 ms
//    3. Connected   → brief "WiFi Connected!" LCD message, clears fault
//    4. Timeout     → brief "WiFi Failed!"    LCD message, sets faultNoWifi
// ============================================================
#include "wifi_manager.h"
#include "config.h"
#include "state.h"
#include "display.h"
#include "buzzer.h"
#include <WiFi.h>
#include <Arduino.h>

static unsigned long wifiAttemptStart  = 0;
static unsigned long wifiLastPoll      = 0;
static unsigned long wifiResultShownAt = 0;   // when result message was shown
static bool          wifiAttempting    = false;
static bool          wifiResultShown   = false;

// ── Called once in setup() ───────────────────────────────────
void wifiBegin() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  wifiAttemptStart = millis();
  wifiAttempting   = true;
  wifiResultShown  = false;

  displaySetRow0("Connecting WiFi ");
  setRow1("Please wait...  ");
  Serial.printf("[WiFi] Attempting to connect to '%s'...\n", WIFI_SSID);
}

// ── Called every loop() ──────────────────────────────────────
void wifiUpdate() {

  // ── Phase 1a: Hold result message for 1.5s then restore LCD ─
  // Replaces the old delay(1500) — non-blocking.
  if (wifiResultShown && (millis() - wifiResultShownAt >= 1500)) {
    wifiResultShown = false;
    updateLCD();
    return;
  }
  if (wifiResultShown) return;  // still holding message — don't poll

  // ── Phase 1b: Initial connection window ─────────────────────
  if (wifiAttempting) {
    if (millis() - wifiLastPoll >= WIFI_POLL_INTERVAL_MS) {
      wifiLastPoll = millis();

      if (WiFi.status() == WL_CONNECTED) {
        wifiConnected      = true;
        faultNoWifi        = false;
        wifiAttempting     = false;
        wifiResultShown    = true;
        wifiResultShownAt  = millis();

        Serial.printf("[WiFi] Connected! IP: %s  Channel: %d\n",
                      WiFi.localIP().toString().c_str(),
                      WiFi.channel());
        Serial.println("[WiFi] NOTE: Outdoor module must be on same channel.");
        Serial.printf("[DASHBOARD] Access at: http://%s/\n", WiFi.localIP().toString().c_str());

        displaySetRow0("WiFi Connected! ");
        setRow1(WiFi.localIP().toString());
        buzzerPlay(1, 1500, 100);

      } else if (millis() - wifiAttemptStart >= WIFI_TIMEOUT_MS) {
        wifiConnected      = false;
        faultNoWifi        = true;
        wifiAttempting     = false;
        wifiResultShown    = true;
        wifiResultShownAt  = millis();

        Serial.println("[WiFi] Connection timed out — continuing without WiFi.");
        displaySetRow0("WiFi Failed!    ");
        setRow1("Check credentials");
        buzzerPlay(2, 400, 200);

      } else {
        Serial.print(".");
      }
    }
    return;
  }

  // ── Phase 2: Mid-session reconnect monitoring ────────────────
  if (millis() - wifiLastPoll >= WIFI_POLL_INTERVAL_MS) {
    wifiLastPoll = millis();

    if (WiFi.status() != WL_CONNECTED) {
      if (wifiConnected) {
        wifiConnected = false;
        faultNoWifi   = true;
        Serial.println("[WiFi] Disconnected! Attempting reconnect...");
        WiFi.reconnect();
      }
    } else {
      if (!wifiConnected) {
        wifiConnected = true;
        faultNoWifi   = false;
        Serial.printf("[WiFi] Reconnected. IP: %s  Channel: %d\n",
                      WiFi.localIP().toString().c_str(),
                      WiFi.channel());
      }
    }
  }
}
