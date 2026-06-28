// ============================================================
//  web_dashboard.h — Local Web Dashboard
//
//  Serves a live sensor dashboard on port 80.
//  Access at http://<ESP32-IP>/ from any browser on the same
//  WiFi network. IP is printed to Serial and shown on LCD at boot.
//
//  Endpoints:
//    GET  /          → full HTML dashboard page
//    GET  /data      → JSON snapshot of all live state
//    POST /setpoints → update runtime thresholds (PIN protected)
// ============================================================
#pragma once

// Call once in setup() — AFTER wifiBegin()
void webDashboardInit();

// Call every loop() — handles incoming HTTP requests
void webDashboardUpdate();
