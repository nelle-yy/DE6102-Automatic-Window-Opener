// ============================================================
//  display.h — LCD1602 I2C Display API
// ============================================================
#pragma once
#include <Arduino.h>

// Initialise LCD — call once in setup()
void displayInit();

// Redraws row 0 with the current mode label
void updateLCD();

// Show a temporary message on row 1 for MSG_CLEAR_DELAY_MS
// After the delay it will be cleared by displayUpdate()
void showTempMessage(const String& msg);

// Must be called every loop() to handle timed message clearing
void displayUpdate();

// Write to row 0 — used by faults.cpp to show fault labels
// without breaking the display encapsulation
void displaySetRow0(const String& msg);

// Write a fixed string to row 1 (caller responsible for padding)
void setRow1(const String& msg);

// Direct row 1 write for faults.cpp only — bypasses clearMsgPending
// and anyFaultActive() guards. Do not call from mode handlers.
void displaySetRow1(const String& msg);
