// ============================================================
//  sensors.h — DHT22, LDR, INA219, E-stop
// ============================================================
#pragma once

// Initialise all sensors — call once in setup()
void sensorsInit();

// Must be called every loop(); updates globals at their own
// intervals (DHT22 every INTERVAL_SENSOR_MS, INA219 every loop)
void sensorsUpdate();
