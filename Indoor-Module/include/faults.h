// ============================================================
//  faults.h — Fault Detection, LED Blinking, LCD Notification
// ============================================================
#pragma once

// Call every loop() — drives fault LED blink and LCD messages
void faultsUpdate();

// Call when a fault condition is first detected to trigger the
// one-shot buzzer alert (subsequent calls while fault persists
// will NOT re-trigger the buzzer)
void faultNotify();

// Prints all active faults to Serial for debugging
void faultsPrintSerial();
