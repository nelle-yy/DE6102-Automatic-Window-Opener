// ============================================================
//  OUTDOOR MODULE  –  src/main.cpp
//  NZ Diploma in Engineering L6 | NZSE Auckland
//  Capstone: Automatic Window Opener / Closer
//
//  Hardware summary
//  ────────────────────────────────────────────────────────────
//  MCU        : ESP32-WROOM-32 DevKit V1 (38-pin)
//  Power      : 9 V battery → MT3608 boost → 5 V → ESP32 VIN
//               !! Always measure boost output (set to 5.0 V)
//               !! BEFORE connecting the ESP32.
//  Sensors
//    Anemometer   GPIO32  Digital   reed-switch pulse count (INPUT_PULLUP + interrupt)
//    Rain sensor  GPIO5   Digital   DO pin (LOW = rain)
//    DHT22        GPIO4             COMMENTED OUT — not arrived yet
//  Comms      : ESP-NOW unicast → indoor module
//
//  Channel matching (ref: randomnerdtutorials.com/esp32-esp-now-wi-fi-web-server/)
//    The indoor module connects to WiFi — its channel is set by the router.
//    The outdoor module MUST match that channel or packets are silently dropped.
//    getWiFiChannel() scans for the router SSID and returns its channel,
//    then esp_wifi_set_channel() forces the outdoor module onto that channel
//    BEFORE esp_now_init() is called.
//
//  ⚠  GPIO 6–11 = internal flash. NEVER connect anything.
//  ⚠  ADC2 unusable while ESP-NOW/WiFi is active → ADC1 only.
// ============================================================

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>      // needed for esp_wifi_set_channel()
#include "shared_data.h"

// ── DHT22 ──
#include <DHT.h>
#define PIN_DHT11   4
#define DHT_TYPE    DHT11
DHT dht(PIN_DHT11, DHT_TYPE);

// ============================================================
//  PIN MAP
// ============================================================
#define PIN_ANEMOMETER  32   // Digital in — reed-switch pulse (INPUT_PULLUP, FALLING edge)
#define PIN_RAIN         5   // Digital in — rain sensor DO (LOW = rain)

// ============================================================
//  INDOOR MODULE MAC ADDRESS
// ============================================================
static uint8_t INDOOR_MAC[] = { 0x04, 0xB2, 0x47, 0x9C, 0xA4, 0x00 };

// ============================================================
//  WIFI SSID — used for channel matching ONLY
//  Outdoor module does NOT connect to WiFi.
//  It just scans to find which channel the router is on,
//  then locks to that channel so ESP-NOW packets reach indoor.
// ============================================================
// constexpr char WIFI_SSID[] = "Smart Modem 2-2PRV88ZJ5";  // must match indoor config.h
constexpr char WIFI_SSID[] = "NZSE_STUDENT";             // must match indoor config.h

// ============================================================
//  TIMING
// ============================================================
static const uint32_t TX_INTERVAL_MS           = 500;    // ms

// ── Anemometer pulse counting ─────────────────────────────────
static const float    ANEM_KMH_PER_RPS         = 2.4f;   // SparkFun anemometer calibration
static const uint32_t ANEM_COUNT_WINDOW_MS      = 500;    // ms — match TX_INTERVAL_MS

// ── Storm lockout ─────────────────────────────────────────────
// DEMO value  : 30 s
// Real-world  : 600 000 ms = 10 min
static const float    STORM_WIND_THRESHOLD_KMH = 40.0f;
static const uint32_t STORM_LOCKOUT_DURATION_MS = 30000;    // DEMO: 30 s
// static const uint32_t STORM_LOCKOUT_DURATION_MS = 600000; // REAL: 10 min

// ── Anemometer ISR state ──────────────────────────────────────
volatile uint32_t anemPulseCount  = 0;
static uint32_t   lastAnemWindowMs = 0;
static float      windKmhCurrent   = 0.0f;

// ============================================================
//  STATE
// ============================================================
static OutdoorData         txData;
static esp_now_peer_info_t peerInfo;

static uint32_t lastTxMs        = 0;
static uint32_t stormLockoutEnd = 0;
static uint32_t packetCount     = 0;

// ============================================================
//  ESP-NOW SEND CALLBACK
// ============================================================
void onDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    if (status != ESP_NOW_SEND_SUCCESS) {
        Serial.println("[ESP-NOW] !! Last packet NOT delivered");
    }
}

// ============================================================
//  CHANNEL MATCHING
//  Scans for WIFI_SSID and returns its WiFi channel.
//  Returns 0 if SSID not found.
//  Source: randomnerdtutorials.com/esp32-esp-now-wi-fi-web-server/
// ============================================================
int32_t getWiFiChannel(const char *ssid) {
    int32_t n = WiFi.scanNetworks();
    for (uint8_t i = 0; i < n; i++) {
        if (!strcmp(ssid, WiFi.SSID(i).c_str())) {
            return WiFi.channel(i);
        }
    }
    return 0;
}

// ============================================================
//  ANEMOMETER ISR + TICK
// ============================================================
void IRAM_ATTR anemISR() {
    anemPulseCount++;
}

void anemTick() {
    uint32_t now = millis();
    if (now - lastAnemWindowMs < ANEM_COUNT_WINDOW_MS) return;

    noInterrupts();
    uint32_t pulses = anemPulseCount;
    anemPulseCount  = 0;
    interrupts();

    lastAnemWindowMs = now;
    float windowSec  = ANEM_COUNT_WINDOW_MS / 1000.0f;
    float rps        = (pulses / 2.0f) / windowSec;   // divide by 2 — 2 pulses per revolution
    windKmhCurrent   = rps * ANEM_KMH_PER_RPS;
}

float anemGetKmh() { return windKmhCurrent; }

// ============================================================
//  RAIN SENSOR
// ============================================================
bool readRain() {
    return (digitalRead(PIN_RAIN) == LOW);
}

// ============================================================
//  STORM LOCKOUT
// ============================================================
bool updateStormLockout(float windKmh, bool rain) {
    uint32_t now = millis();
    if (windKmh >= STORM_WIND_THRESHOLD_KMH && rain) {
        stormLockoutEnd = now + STORM_LOCKOUT_DURATION_MS;
    }
    return (now < stormLockoutEnd);
}

// ============================================================
//  ESP-NOW INIT  — with channel matching
// ============================================================
void initEspNow() {
    // Step 1: scan for the router and find its channel
    Serial.println("[WiFi] Scanning for router channel...");
    int32_t channel = getWiFiChannel(WIFI_SSID);

    if (channel == 0) {
        Serial.printf("[WiFi] SSID '%s' not found — defaulting to channel 1\n", WIFI_SSID);
        channel = 1;
    } else {
        Serial.printf("[WiFi] Router '%s' found on channel %d\n", WIFI_SSID, channel);
    }

    // Step 2: force outdoor module onto that channel via promiscuous mode
    // This MUST be done before esp_now_init()
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    Serial.printf("[WiFi] Outdoor module locked to channel %d\n", channel);

    // Step 3: init ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESP-NOW] Init FAILED — halting");
        while (true) {}
    }

    esp_now_register_send_cb(onDataSent);

    memcpy(peerInfo.peer_addr, INDOOR_MAC, 6);
    peerInfo.channel = 0;      // 0 = use current channel
    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("[ESP-NOW] Add peer FAILED — halting");
        while (true) {}
    }

    Serial.println("[ESP-NOW] Initialised OK");
    Serial.print("[ESP-NOW] Sending to indoor MAC: ");
    for (int i = 0; i < 6; i++) {
        if (i) Serial.print(':');
        Serial.printf("%02X", INDOOR_MAC[i]);
    }
    Serial.println();
}

// ============================================================
//  SETUP
// ============================================================
void setup() {
    Serial.begin(115200);
    Serial.println("\n=== OUTDOOR MODULE BOOT ===");

    // WiFi STA mode required for channel scan and ESP-NOW
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();         // don't connect — just scan

    Serial.print("[INFO] Outdoor MAC: ");
    Serial.println(WiFi.macAddress());

    // ── Pin modes ─────────────────────────────────────────────
    pinMode(PIN_ANEMOMETER, INPUT_PULLUP);
    pinMode(PIN_RAIN,        INPUT);

    // ── Anemometer interrupt ──────────────────────────────────
    attachInterrupt(digitalPinToInterrupt(PIN_ANEMOMETER), anemISR, FALLING);
    Serial.println("[ANEM] Interrupt attached on GPIO32 (FALLING edge)");

    // ── DHT11 intialise ─────────────────
    dht.begin();

    // ── ESP-NOW with channel matching ─────────────────────────
    initEspNow();

    // ── Zero TX struct ────────────────────────────────────────
    memset(&txData, 0, sizeof(txData));

    Serial.println("[INFO] Setup complete — entering loop");
}

// ============================================================
//  LOOP
// ============================================================
void loop() {
    uint32_t now = millis();

    // ── Anemometer: update pulse-count window (non-blocking) ──
    anemTick();

    // ── Read sensors ──────────────────────────────────────────
    float windKmh = anemGetKmh();
    bool  rain    = readRain();

    // DHT11
    static unsigned long lastDhtMs = 0;
    static float temp = 0, hum = 0;
    static bool dhtOk = false;

    if (millis() - lastDhtMs >= 2000) {
        lastDhtMs = millis();
        float t = dht.readTemperature();
        float h = dht.readHumidity();
        if (!isnan(t) && !isnan(h)) {
            temp  = t;
            hum   = h;
            dhtOk = true;
        } else {
            dhtOk = false;
        }
    }

    // ── Storm lockout ─────────────────────────────────────────
    bool lockout = updateStormLockout(windKmh, rain);

    // ── Build TX packet ───────────────────────────────────────
    txData.windSpeedKmh = windKmh;
    txData.rainDetected = rain;
    txData.tempC        = dhtOk ? temp : 0.0f;
    txData.humidity     = dhtOk ? hum  : 0.0f;
    txData.dhtValid     = dhtOk;
    txData.stormLockout = lockout;
    txData.packetCount  = packetCount;

    // ── Transmit at TX_INTERVAL_MS ────────────────────────────
      if (now - lastTxMs >= TX_INTERVAL_MS) {
        lastTxMs = now;
        txData.packetCount = ++packetCount;

        esp_err_t result = esp_now_send(INDOOR_MAC,
                                        (const uint8_t *)&txData,
                                        sizeof(txData));

        Serial.printf("[SENSORS] Wind: %.1f km/h | Rain: %s | Lockout: %s | Temp: %.1fC | Hum: %.1f%% | DHT: %s\n",
                      windKmh,
                      rain    ? "YES" : "no",
                      lockout ? "ACTIVE" : "clear",
                      temp, hum,
                      dhtOk   ? "OK" : "FAIL");

        if (result != ESP_OK) {
            Serial.printf("[ESP-NOW] Send error: %d\n", result);
        } else {
            Serial.printf("[ESP-NOW] Packet #%lu sent\n", packetCount);
        }
    }
}