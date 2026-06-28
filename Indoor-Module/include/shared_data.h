#pragma once
// ============================================================
//  shared_data.h  –  ESP-NOW payload shared by BOTH modules
//  Copy this file byte-for-byte into both projects' include/
//  folders. Struct layout MUST match on sender and receiver.
// ============================================================

#include <stdint.h>

// ── Outdoor → Indoor payload ─────────────────────────────────
struct OutdoorData {

    // ── Sensor readings ──────────────────────────────────────
    float    windSpeedKmh;      // km/h  — anemometer on GPIO32 (ADC1_CH4)
    bool     rainDetected;      // true = rain present — rain sensor DO on GPIO5
    float tempC;             // DHT11
    float humidity;          // DHT11 
    bool     dhtValid;     // false if DHT11 read failed

    // ── Storm lockout ─────────────────────────────────────────
    bool     stormLockout;      // true = lockout currently active

    // ── Outdoor fault flags ───────────────────────────────────
    // Outdoor sets these; indoor module decides how to notify
    // (buzzer, LCD, etc.).  All faults commented out per spec —
    // fault *mode* handling stays in indoor module.
    // bool  faultAnemometer;   // stuck / out-of-range ADC
    // bool  faultRainSensor;   // DO pin stuck HIGH or LOW
    // bool  faultDHT22;        // read timeout — uncomment with DHT22

    // ── Packet integrity ─────────────────────────────────────
    uint32_t packetCount;       // increments every TX; indoor watchdog uses this
};

// ── Indoor → Outdoor (future / ACK) ──────────────────────────
// Not used yet — placeholder for bidirectional comms.
struct IndoorAck {
    uint8_t reserved;
};
