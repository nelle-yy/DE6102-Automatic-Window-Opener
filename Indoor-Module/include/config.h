// ============================================================
//  config.h — Central Configuration
//  All pin definitions, thresholds, and timing constants live
//  here so you only ever change one file.
// ============================================================
#pragma once

// ── MOTOR DRIVER (BTS7960) ───────────────────────────────────
#define RPWM_PIN   26   // Forward / Open  — extends actuator (BTS7960)
#define LPWM_PIN   25   // Backward / Close — retracts actuator
#define R_EN_PIN   27   // Right Enable
#define L_EN_PIN   14   // Left Enable
#define POT_PIN    34   // Actuator feedback potentiometer (ADC1)

// ── BUTTONS ─────────────────────────────────────────────────
#define OPEN_BUTTON     19
#define CLOSE_BUTTON    23
#define OVERRIDE_BUTTON 18

// ── MODE SELECTOR (Rotary Switch) ────────────────────────────
// Common → GND, NO1 → GPIO32, NO2 → GPIO33
// NO1 LOW + NO2 HIGH → AUTO
// NO1 LOW + NO2 LOW  → MANUAL
// NO1 HIGH + NO2 LOW → LOCK
#define MODE_SELECTOR_PIN1  32   // NO1
#define MODE_SELECTOR_PIN2  33   // NO2

// ── LEDs ─────────────────────────────────────────────────────
#define POWER_LED  5
#define AUTO_LED   17
#define MANUAL_LED 16
#define LOCK_LED   4
#define FAULT_LED  2

// ── BUZZER ───────────────────────────────────────────────────
#define BUZZER_PIN 15

// ── DHT22 SENSOR ─────────────────────────────────────────────
#define DHTPIN  13
#define DHTTYPE DHT22

// ── LIGHT SENSOR (LDR — 4-pin LM393 module, AO pin) ─────────
#define LDR_PIN        36    // ADC1 — VP pin, connected to AO on module
// When module is unpowered, onboard 10kΩ pulls AO to GND → raw ~0
// Test fault by removing VCC wire from module
#define LDR_FAULT_LOW  30    // Raw ADC below this = module unpowered or LDR open
#define LDR_FAULT_COUNT 3    // Consecutive reads before fault declared (3 × 2s = 6s)

// ── E-STOP ───────────────────────────────────────────────────
// NC contacts on 12V rail → voltage divider (10kΩ+3.3kΩ) → GPIO35
// HIGH = rail present (E-stop not triggered)
// LOW  = E-stop activated or wiring fault
#define ESTOP_PIN 35  // ADC1 — must NOT use ADC2

// ── I2C ──────────────────────────────────────────────────────
#define I2C_SDA 21
#define I2C_SCL 22
// LCD: PCF8574 @ 0x27, 5V VCC via SparkFun level shifter
// INA219: @ 0x40, 3V3

// ── WIFI CREDENTIALS ─────────────────────────────────────────
// Comment out whichever network is not in use
// #define WIFI_SSID     "Smart Modem 2-2PRV88ZJ5"
// #define WIFI_PASSWORD "PoorGoatXX38!"
#define WIFI_SSID     "NZSE_STUDENT"
#define WIFI_PASSWORD "Live2Learn!"

// Time to attempt WiFi connection before giving up (ms)
#define WIFI_TIMEOUT_MS 8000

// How often to poll WiFi status (ms)
#define WIFI_POLL_INTERVAL_MS 500

// ── AUTO MODE THRESHOLDS (compile-time defaults) ─────────────
// These are the fallback values loaded into RAM at boot.
// The web dashboard can override them at runtime via sp_* vars.
#define TEMP_THRESHOLD_OPEN   22.0f   // Open if indoor temp > 28°C
#define TEMP_THRESHOLD_CLOSE  20.0f   // Close if indoor temp < 15°C
#define LIGHT_THRESHOLD_PCT   50      // Open if light level > 50 %
#define LIGHT_HYSTERESIS      20      // Hysteresis band to prevent hunting
#define HUMIDITY_THRESHOLD    70      // Open for ventilation if humidity > 70 %
#define HUMIDITY_HYSTERESIS   5       // Don't close until humidity drops below 65 %

// Default wind close threshold — overridable via dashboard
#define WIND_CLOSE_KMH_DEFAULT  35.0f

// ── CLOSED-LOOP POSITION TARGETS ─────────────────────────────
// Motor drives to target % and stops — not just a limit switch.
// 100 % = fully open (pot at POT_OPEN_LIMIT)
//   0 % = fully closed (pot at POT_CLOSE_LIMIT)
#define AUTO_OPEN_TARGET_PCT   80     // AUTO mode opens to 80 %
#define POSITION_DEADBAND_PCT   3     // Stop motor within ±3 % of target

// ── ACTUATOR POSITION LIMITS (pot raw ADC counts) ────────────
#define POT_OPEN_LIMIT  2950  // fully open = high raw
#define POT_CLOSE_LIMIT  920  // fully closed = low raw

// ── MOTOR SETTINGS ───────────────────────────────────────────
#define MOTOR_SPEED       110   // PWM 0–255; tune to actuator speed

// ── CURRENT / STALL DETECTION (INA219) ───────────────────────
// Raw INA219 reading compared directly each loop.
// PINCH_THRESHOLD_MA: single reading above this = block detected.
//   Based on measured data: free running peaks ~744 mA, hand-block ~808 mA.
//   Set well above free-running max. Adjust if false triggers occur.
// STALL_IGNORE_MS: ignore current spikes during motor startup inrush.
// STALL_CLEAR_MA: MANUAL mode — block clears when current drops here.
// STALL_PAUSE_MS: AUTO mode — pause this long after block, then resume.
#define PINCH_THRESHOLD_MA  1300.0f   // mA — single raw reading to declare block
#define STALL_IGNORE_MS     2000      // ms — ignore inrush after motor starts
#define STALL_CLEAR_MA      100.0f   // mA — MANUAL: block clears below this
#define STALL_PAUSE_MS      2000     // ms — AUTO: pause after block before resuming

// ── TIMING CONSTANTS (ms) ────────────────────────────────────
#define INTERVAL_SENSOR_MS    2000   // DHT22 + LDR read period
#define INTERVAL_FAULT_BLINK  400    // Fault LED blink half-period
#define OVERRIDE_DURATION_MS  10000  // Teacher override window (10 s)
#define DEBOUNCE_DELAY_MS     200    // Button debounce window
#define MSG_CLEAR_DELAY_MS    3000   // How long transient LCD msgs show

// ── ESP-NOW ──────────────────────────────────────────────────
// TO ADD: MAC address of the outdoor module peer
// uint8_t OUTDOOR_MAC[] = {0xXX, 0xXX, 0xXX, 0xXX, 0xXX, 0xXX};

// ── WEB DASHBOARD ────────────────────────────────────────────
// PIN to authorise setpoint changes via the web dashboard
#define DASHBOARD_PIN  "1234"

// ── GOOGLE SHEETS LOGGER ─────────────────────────────────────
#define GSHEETS_PROJECT_ID      "automatic-window-opener"
#define GSHEETS_CLIENT_EMAIL    "window-opener@automatic-window-opener.iam.gserviceaccount.com"
#define GSHEETS_SPREADSHEET_ID  "1b3ZMNvgh4aGLkVbZbhcr-qgRAx0UQ48-Hb1RTkIGRBc"
#define GSHEETS_SHEET_NAME      "Sheet1"   // Change if your tab is named differently
#define GSHEETS_NTP_SERVER      "pool.ntp.org"

// How often to append a row to Google Sheets (ms)
// 300000 = 5 minutes  |  60000 = 1 minute (testing)
#define GSHEETS_LOG_INTERVAL_MS  120000

// Google Service Account private key
// Keep the \n escape sequences exactly as-is — the library needs them.
#define GSHEETS_PRIVATE_KEY \
  "-----BEGIN PRIVATE KEY-----\n" \
  "MIIEvwIBADANBgkqhkiG9w0BAQEFAASCBKkwggSlAgEAAoIBAQDIqw0iXQcckVD4\n" \
  "0+9SkIHnFZmVsvVilDJzkhbsJLIKAkI/3pE0YYLJYBLFnqNzsZ9OmgZkLzFvQU+f\n" \
  "nBKUU906sb1thsqFmhyHvxkrc3pxNuK7F23MqDrtNp3/nnWaIscTY2bv43nl0mvr\n" \
  "GcIS+42zQ6Vcv1aWH/Qb13dQcDkYdw5ZxEdlOevV9VdrlDVomHALxjAB7Qk0UXsS\n" \
  "+6GX0ZGplET6f34iFNNiFp2cmgbeBiESFdsa6AXTBz8F+VRsB7lmL9kacWZdXh27\n" \
  "rC/wDSDPAqbWPtQtEzR0KOmhmEcMLXsT47gccAryDOE8Hv4zFbbD3wCeBNM2rR1I\n" \
  "KloWdshpAgMBAAECggEAQyEVz70XN/NVByi/EvvMuSV8r5uig0vYZNkmWfEcrkR7\n" \
  "LSqjoMZOHlfJb9rWC0oMZRsZsEIpY3KR1G89t+kmRRBYsl85OOCJUtAW93Y2K9GU\n" \
  "n8oCrUhKDjkLOgwkg1/HATFrqiyLBtsRxyBi0D7e9G1Y0GIh8S7XVskJ3RrtvsTd\n" \
  "PQlyQZmINc+ORu7gX0yEQqRLAYeRjmOERGxAk5gDhSC3gF00yMaqFEzvaaLjqTsL\n" \
  "sBwaN+is/BcBlcuDEAf7sP1cQdP5iooWHjqxXNNIFdQtX6Ow5GaRFm7Ce2e817ee\n" \
  "rEWhuoSroVk9idVJTJR5vTPFAWi/f5jRnKvxDZxAkQKBgQDzVD5L+z9H0KeVN5Wq\n" \
  "7NP8VakcWcieQ5wCIxJJFPGtV97uDcL1axzjU2r7bDGKGsIv8cu/Xp67uTphWCgJ\n" \
  "fyc5H4nRHGY0v7mRznSPPdJp19Y+I8z4FkGxTRBbtLtv77WwgKQddwSlx5IONMuT\n" \
  "iDGc2fV8ntWJ9ZjTa4b0EY+JmwKBgQDTHhtD6gFAfwY/3K+RXuRnk9MG+lzlnb68\n" \
  "bd+qb8+x6MFh71gB8UPZgo/AwIS61a7X0ibFU+jUWA9/OnxSrxhRprZRPPSAbXIY\n" \
  "drZxA6G9QgqaQU72qgtpT+tg0/Eno92VkHFG2jeGiah4ScGzmg5MDqcelSPJIifY\n" \
  "NPFU/+/oSwKBgQCRBDoEan5yPGZDxdbLAU3tatfYb6HiwIRvuZsiNvs5xc60rTrt\n" \
  "rKKQ0JxHr1lu5zen/0DgknGji2bBsRpbXo5vut4V5Aj9ku3zecl5vOxz7BBhBFEZ\n" \
  "4ZnRIw6GuRWkRoZP5LrqXI5GhsQC93AEQvzeb/+f/8Ff8SDdj43kU7rp1QKBgQCn\n" \
  "wUiREqSkB0uD+2xW6zw7Qa9x4AdpPYuOVxBfcjFrgTQJChK4mGn9sE1iMJhHjfw8\n" \
  "6nR8YEymTsMhqeuYGCIO35YHv5PZaR48ajhWXThsFsouAK8qObyPlj3G1yLNCNzO\n" \
  "N9SLJGLyuPfxfUo52LR7ozkQiBnDfSyEFK2fiS+tOQKBgQCVaM4aFR1qBktgzaxd\n" \
  "l7TrvuyP7ENxxMNWfLk1iK6MTerLafQkQXwIZ6c8IoKYECOE0uDl8pU58q8GncrJ\n" \
  "qivbHi0zs9WtuboPvdjrT8pp1oL5gturPXLEceHWGgJ1E2vCkWE7qdiKjxGHvcky\n" \
  "q8cEFCuADfuZNziQdIg057/ISg==\n" \
  "-----END PRIVATE KEY-----\n"
