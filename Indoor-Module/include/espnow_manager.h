// ============================================================
//  espnow_manager.h — ESP-NOW Receiver for Indoor Module
//  NZ Diploma in Engineering L6 | NZSE Auckland
//  Capstone: Automatic Window Opener / Closer
//
//  Call in setup():
//    espnowInit();   — must be AFTER WiFi.mode(WIFI_STA)
//
//  Call in loop():
//    espnowUpdate(); — watchdog + throttled serial print
// ============================================================
#pragma once

#include <Arduino.h>
#include "shared_data.h"

// ── Init / update — defined in espnow_manager.cpp ────────────
void espnowInit();
void espnowUpdate();

// ── Getters — safe to call from any file ─────────────────────
bool  espnow_valid();     // true if receiving and not timed out
float espnow_windKmh();   // latest wind speed km/h
bool  espnow_rain();      // latest rain state
float espnow_tempC();     // outdoor temperature from DHT11
float espnow_humidity();  // outdoor humidity from DHT11
bool  espnow_dhtValid();  // false if DHT11 read failed on outdoor module
