// ============================================================
//  espnow_manager.cpp — ESP-NOW Receiver for Indoor Module
//  NZ Diploma in Engineering L6 | NZSE Auckland
//  Capstone: Automatic Window Opener / Closer
// ============================================================
#include "espnow_manager.h"
#include "shared_data.h"
#include "state.h"
#include "display.h"
#include <WiFi.h>
#include <esp_now.h>

// ============================================================
//  OUTDOOR MODULE MAC
// ============================================================
static uint8_t OUTDOOR_MAC[] = { 0x20, 0x9B, 0xA9, 0x61, 0x0B, 0xC0 };

// ============================================================
//  TIMING
// ============================================================
static const uint32_t ESPNOW_WATCHDOG_MS   = 5000;   // 5 s — fault if no packet
static const uint32_t ESPNOW_PRINT_MS      = 1000;   // 1 s — serial print throttle

// ============================================================
//  INTERNAL STATE
// ============================================================
static OutdoorData rxOutdoor;
static bool        rxOutdoorValid    = false;
static uint32_t    lastRxMs          = 0;
static bool        espNowFaultLast   = false;
static uint32_t    lastEspNowPrintMs = 0;
static uint32_t    espnowInitMs      = 0;   // timestamp of espnowInit() — startup watchdog

// ============================================================
//  ESP-NOW RECEIVE CALLBACK
//  Core 2.x signature: (const uint8_t *mac, const uint8_t *data, int len)
//  Core 3.x signature: (const esp_now_recv_info *info, ...)
//  Using Core 2.x — matches your installed framework version.
//  If you upgrade to Core 3.x, change the first argument to:
//    const esp_now_recv_info *info
// ============================================================
static void onOutdoorDataReceived(const uint8_t *mac,
                                  const uint8_t *data, int len) {
    if (len != (int)sizeof(OutdoorData)) return;

    memcpy(&rxOutdoor, data, sizeof(OutdoorData));
    rxOutdoorValid  = true;
    lastRxMs        = millis();
    espNowConnected = true;

    // Mirror into shared state vars so modes.cpp can read them directly
    outdoorWindKmh = rxOutdoor.windSpeedKmh;
    outdoorRain    = rxOutdoor.rainDetected;
}

// ============================================================
//  INIT — call once in setup(), AFTER WiFi.mode(WIFI_STA)
// ============================================================
void espnowInit() {
    espnowInitMs = millis();   // start the startup watchdog clock

    Serial.print("[ESP-NOW] Indoor MAC: ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESP-NOW] Init FAILED — halting");
        while (true) {}
    }

    esp_now_register_recv_cb(onOutdoorDataReceived);

    esp_now_peer_info_t peer;
    memset(&peer, 0, sizeof(peer));
    memcpy(peer.peer_addr, OUTDOOR_MAC, 6);
    peer.channel = 0;
    peer.encrypt = false;

    if (esp_now_add_peer(&peer) != ESP_OK) {
        Serial.println("[ESP-NOW] Add peer FAILED");
    } else {
        Serial.println("[ESP-NOW] Receiver initialised — waiting for outdoor module...");
    }
}

// ============================================================
//  UPDATE — call every loop()
// ============================================================
void espnowUpdate() {
    uint32_t now = millis();

    // ── Watchdog ─────────────────────────────────────────────
    // Two cases that both set faultEspNow:
    //   A) First packet never arrived — check against init timestamp
    //   B) Previously receiving but now timed out — check against lastRxMs
    bool timedOut;
    if (!rxOutdoorValid) {
        // No packet ever received — fault after ESPNOW_WATCHDOG_MS from init
        timedOut = (now - espnowInitMs > ESPNOW_WATCHDOG_MS);
    } else {
        // Had packets before — fault if gap exceeds watchdog window
        timedOut = (now - lastRxMs > ESPNOW_WATCHDOG_MS);
    }

    faultEspNow = timedOut;

    // Serial: print only on state change
    if (timedOut != espNowFaultLast) {
        espNowFaultLast = timedOut;
        if (timedOut) {
            Serial.println("[ESP-NOW] FAULT — no packet from outdoor module");
            espNowConnected = false;
        } else {
            Serial.println("[ESP-NOW] Outdoor module connected");
            espNowConnected = true;
        }
    }

    // ── Throttled data print when receiving OK ────────────────
    if (rxOutdoorValid && !faultEspNow) {
        if (now - lastEspNowPrintMs >= ESPNOW_PRINT_MS) {
            lastEspNowPrintMs = now;
            Serial.printf("[ESP-NOW RX] #%lu  Wind: %.1f km/h  Rain: %s  Lockout(out): %s\n",
                          rxOutdoor.packetCount,
                          rxOutdoor.windSpeedKmh,
                          rxOutdoor.rainDetected ? "YES" : "no",
                          rxOutdoor.stormLockout ? "ACTIVE" : "clear");
        }
    }
}

// ============================================================
//  GETTERS
// ============================================================
bool  espnow_valid()    { return rxOutdoorValid && !faultEspNow; }
float espnow_windKmh()  { return rxOutdoor.windSpeedKmh; }
bool  espnow_rain()     { return rxOutdoor.rainDetected; }
float espnow_tempC()    { return rxOutdoor.tempC; }       
float espnow_humidity() { return rxOutdoor.humidity; }    
bool  espnow_dhtValid() { return rxOutdoor.dhtValid; }    
