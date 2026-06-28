#pragma once
// ============================================================
//  modes.h — Mode Handler Declarations
// ============================================================

void checkStormLockout();   // Storm lockout timer — call every loop()
void checkOverrideButton(); // Teacher override button — call every loop()
void handleAutoMode();
void handleManualMode();
void handleLockMode();
void displayModeStatus();   // Default status display (called by faults.cpp when no faults)
