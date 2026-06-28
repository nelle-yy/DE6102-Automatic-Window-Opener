// ============================================================
//  motor.h — BTS7960 Motor Driver + Stall Recovery
// ============================================================
#pragma once

// Init PWM channels and enable driver — call once in setup()
void motorInit();

// Drive the actuator open (RPWM) at MOTOR_SPEED
void motorOpen();

// Drive the actuator closed (LPWM) at MOTOR_SPEED
void motorClose();

// Immediately cut both PWM outputs
void stopMotor();

// Must be called every loop() — handles stall recovery FSM
void motorUpdate();
