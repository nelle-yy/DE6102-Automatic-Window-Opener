// ============================================================
//  wifi_manager.h — Non-blocking WiFi Connection Manager
// ============================================================
#pragma once

// Begin WiFi attempt and display "Connecting..." on LCD
// Call once in setup() AFTER displayInit()
void wifiBegin();

// Must be called every loop() during the connection window.
// Returns immediately once connected or timeout reached.
// Sets wifiConnected and faultNoWifi accordingly.
void wifiUpdate();

// ── TO ADD: ThingSpeak / dashboard upload ───────────────────
// void wifiUploadData();  // Call on a timed interval
