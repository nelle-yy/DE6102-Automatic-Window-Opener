// ============================================================
//  buzzer.h — Non-blocking Buzzer API
// ============================================================
#pragma once

// Queue a beep sequence (non-blocking, returns immediately)
// beeps    : number of beep pulses
// freq     : tone frequency in Hz
// duration : on/off half-period in ms
void buzzerPlay(int beeps, int freq, int duration);

// Must be called every loop() iteration to drive the state machine
void buzzerUpdate();
