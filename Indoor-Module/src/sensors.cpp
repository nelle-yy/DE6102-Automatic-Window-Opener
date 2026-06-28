// ============================================================
//  sensors.cpp — DHT22 / LDR / INA219 / E-stop
//  Sensors are read regardless of operating mode so fault
//  detection and auto logic always have fresh data.
// ============================================================
#include "sensors.h"
#include "config.h"
#include "state.h"
#include "faults.h"
#include <DHT.h>
#include <Adafruit_INA219.h>
#include <Arduino.h>

static DHT             dht(DHTPIN, DHTTYPE);
static Adafruit_INA219 ina219;

static unsigned long lastSensorRead = 0;

// ── Init ─────────────────────────────────────────────────────
void sensorsInit() {
  dht.begin();
  analogSetAttenuation(ADC_11db);  // Full 3.3 V ADC range

  if (!ina219.begin()) {
    Serial.println("[SENSORS] INA219 not found at 0x40!");
    inaValid       = false;
    faultSensorINA = true; 
  } else {
    ina219.setCalibration_32V_1A();
    Serial.println("[SENSORS] INA219 OK");
  }

  // E-stop pin: voltage divider from 12 V rail → GPIO35 (ADC1, input only)
  // No pull-up needed — divider holds it HIGH when rail is live
  pinMode(ESTOP_PIN, INPUT);
}

// ── Called every loop() ──────────────────────────────────────
void sensorsUpdate() {
  unsigned long now = millis();

  // ── INA219 — read every 10ms, print every 200ms ──────────────
  static unsigned long lastInaRead  = 0;
  static unsigned long lastInaPrint = 0;

  if (inaValid && (now - lastInaRead >= 10)) {
    lastInaRead = now;
    float raw = ina219.getCurrent_mA();
    current_mA = (raw < 0.0f) ? 0.0f : raw;

    if (motorStatus != "IDLE" && (now - lastInaPrint >= 200)) {
      lastInaPrint = now;
      Serial.printf("[INA219] %.1f mA\n", current_mA);
    }
  }

  // ── E-stop — read every loop ────────────────────────────────
  // Voltage divider keeps pin HIGH while 12 V rail is present.
  // digitalRead is safe here because the divider output is ~2.9 V.
  static unsigned long lastEstopTime = 0;
  static bool lastEstopState = true;
  
  bool estopOk = (digitalRead(ESTOP_PIN) == HIGH);
  
  // Debounce E-STOP — only accept state change after 50ms stable
  if (estopOk != lastEstopState) {
    lastEstopTime = millis();
    lastEstopState = estopOk;
  } else if (millis() - lastEstopTime >= 50) {
    // State is stable for 50ms — process it
    if (!estopOk && !faultEStop) {
      faultEStop = true;
      Serial.println("[SENSORS] E-STOP triggered or 12 V rail lost!");
    } else if (estopOk && faultEStop) {
      faultEStop = false;
      Serial.println("[SENSORS] E-stop cleared.");
    }
  }

  // ── DHT22 + LDR — read every INTERVAL_SENSOR_MS ────────────
  // DHT22 minimum sample period is 2 s; reading faster returns NaN.
  if (now - lastSensorRead >= INTERVAL_SENSOR_MS) {
    lastSensorRead = now;

    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (isnan(t) || isnan(h)) {
      dhtValid       = false;
      faultSensorDHT = true;
      currentTemp    = 0.0f;  // Clear cached values on fault
      currentHumidity = 0.0f;
      Serial.println("[SENSORS] DHT22 read failed (NaN)!");
    } else {
      currentTemp     = t;
      currentHumidity = h;
      dhtValid        = true;
      faultSensorDHT  = false;
    }

    // ── LDR (4-pin LM393 module, AO pin) ─────────────────────
    // Unpower module to test: 10kΩ on module pulls AO to GND → raw ~0
    int rawLight = analogRead(LDR_PIN);
    lightPercent = map(rawLight, 0, 4095, 100, 0);

    // Fault: raw near zero = module unpowered or LDR open
    static uint8_t ldrFaultCount = 0;
    if (rawLight <= LDR_FAULT_LOW) {
      if (++ldrFaultCount >= LDR_FAULT_COUNT && !faultLDR) {
        faultLDR = true;
        Serial.printf("[SENSORS] LDR fault — raw %d (module unpowered?)\n", rawLight);
      }
    } else {
      ldrFaultCount = 0;
      if (faultLDR) {
        faultLDR = false;
        Serial.println("[SENSORS] LDR fault cleared.");
      }
    }

    // ── Serial debug print ──────────────────────────────────
    Serial.printf("[SENSORS] Temp: %.1f°C | Hum: %.1f%% | Light: %d%% (raw:%d) | Current: %.1f mA | EStop: %s\n",
                  currentTemp, currentHumidity, lightPercent, rawLight, current_mA,
                  estopOk ? "OK" : "FAULT");
  }
}
