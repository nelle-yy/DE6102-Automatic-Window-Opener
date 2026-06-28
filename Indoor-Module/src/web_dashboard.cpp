// ============================================================
//  web_dashboard.cpp — Local Web Dashboard (ESP32 WebServer)
//
//  Single-file HTML/CSS/JS served directly from flash.
//  JS polls /data every 5 seconds and updates page in-place.
//  Setpoint form is PIN-protected (PIN set in config.h).
//  "View History" button opens Google Sheet in a new tab.
// ============================================================
#include "web_dashboard.h"
#include "config.h"
#include "state.h"
#include "gsheets_logger.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

static WebServer server(80);

// ── Window position helper ────────────────────────────────────
static int positionPct() {
  int raw = analogRead(POT_PIN);
  int pct = map(raw, POT_CLOSE_LIMIT, POT_OPEN_LIMIT, 0, 100);
  return constrain(pct, 0, 100);
}

// ── Mode string ───────────────────────────────────────────────
static const char* modeStr() {
  if (isOverrideActive) return "OVERRIDE";
  switch (currentMode) {
    case Mode::AUTO:   return "AUTO";
    case Mode::MANUAL: return "MANUAL";
    case Mode::LOCK:   return "LOCK";
  }
  return "UNKNOWN";
}

// ============================================================
//  HTML page — served on GET /
//  Self-contained: CSS and JS embedded.
//  Polls /data every 5 s via fetch() and updates DOM in-place.
// ============================================================
static const char HTML_PAGE[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Window Opener</title>
<style>
  :root {
    --bg:       #0f172a;
    --surface:  #1e293b;
    --border:   #334155;
    --accent:   #38bdf8;
    --green:    #4ade80;
    --red:      #f87171;
    --yellow:   #fbbf24;
    --text:     #e2e8f0;
    --muted:    #94a3b8;
  }
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body {
    background: var(--bg);
    color: var(--text);
    font-family: 'Segoe UI', system-ui, sans-serif;
    min-height: 100vh;
    padding: 1rem;
  }
  header {
    display: flex;
    justify-content: space-between;
    align-items: center;
    padding: 1rem 0 1.5rem;
    border-bottom: 1px solid var(--border);
    margin-bottom: 1.5rem;
    flex-wrap: wrap;
    gap: 0.5rem;
  }
  header h1 { font-size: 1.3rem; color: var(--accent); }
  header span { font-size: 0.8rem; color: var(--muted); }
  .grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
    gap: 1rem;
    margin-bottom: 1rem;
  }
  .card {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 0.75rem;
    padding: 1.25rem;
  }
  .card h2 {
    font-size: 0.75rem;
    text-transform: uppercase;
    letter-spacing: 0.08em;
    color: var(--muted);
    margin-bottom: 1rem;
  }
  .stat { display: flex; justify-content: space-between; align-items: center; padding: 0.4rem 0; border-bottom: 1px solid var(--border); }
  .stat:last-child { border-bottom: none; }
  .stat-label { font-size: 0.85rem; color: var(--muted); }
  .stat-value { font-size: 0.95rem; font-weight: 600; }
  .badge {
    display: inline-block;
    padding: 0.2rem 0.6rem;
    border-radius: 9999px;
    font-size: 0.75rem;
    font-weight: 700;
  }
  .badge-green  { background: #14532d; color: var(--green); }
  .badge-red    { background: #450a0a; color: var(--red); }
  .badge-yellow { background: #451a03; color: var(--yellow); }
  .badge-blue   { background: #0c4a6e; color: var(--accent); }
  .badge-grey   { background: #1e293b; color: var(--muted); border: 1px solid var(--border); }
  .prog-bar-bg {
    background: var(--border);
    border-radius: 9999px;
    height: 8px;
    margin-top: 0.5rem;
    overflow: hidden;
  }
  .prog-bar-fill {
    height: 100%;
    border-radius: 9999px;
    background: var(--accent);
    transition: width 0.5s ease;
  }
  .sheets-ok   { color: var(--green); }
  .sheets-fail { color: var(--red); }
  .sheets-wait { color: var(--muted); }
  .btn {
    display: inline-block;
    padding: 0.6rem 1.2rem;
    border-radius: 0.5rem;
    font-size: 0.85rem;
    font-weight: 600;
    cursor: pointer;
    border: none;
    text-decoration: none;
    transition: opacity 0.15s;
  }
  .btn:hover { opacity: 0.85; }
  .btn-primary { background: var(--accent); color: #0f172a; }
  .btn-outline { background: transparent; color: var(--accent); border: 1px solid var(--accent); }
  .actions { display: flex; gap: 0.75rem; flex-wrap: wrap; margin-bottom: 1rem; }
  form .field { margin-bottom: 0.75rem; }
  form label { display: block; font-size: 0.8rem; color: var(--muted); margin-bottom: 0.3rem; }
  form input {
    width: 100%;
    background: var(--bg);
    border: 1px solid var(--border);
    color: var(--text);
    padding: 0.45rem 0.75rem;
    border-radius: 0.4rem;
    font-size: 0.9rem;
  }
  form input:focus { outline: none; border-color: var(--accent); }
  #sp-msg { font-size: 0.8rem; margin-top: 0.5rem; min-height: 1.2em; }
  .sp-ok  { color: var(--green); }
  .sp-err { color: var(--red); }
  #last-update { font-size: 0.75rem; color: var(--muted); text-align: right; margin-top: 0.5rem; }
</style>
</head>
<body>

<header>
  <h1>&#x1F4AC; Window Opener Dashboard</h1>
  <span>NZSE Auckland &mdash; L6 Capstone 2026</span>
</header>

<div class="actions">
  <a class="btn btn-primary" href="SHEETS_URL_PLACEHOLDER" target="_blank">&#x1F4CA; View History (Google Sheets)</a>
</div>

<div class="grid">

  <!-- Indoor Sensors -->
  <div class="card">
    <h2>&#x1F321; Indoor Sensors</h2>
    <div class="stat"><span class="stat-label">Temperature</span><span class="stat-value" id="temp">--</span></div>
    <div class="stat"><span class="stat-label">Humidity</span><span class="stat-value" id="humidity">--</span></div>
    <div class="stat"><span class="stat-label">Light</span><span class="stat-value" id="light">--</span></div>
    <div class="prog-bar-bg"><div class="prog-bar-fill" id="light-bar" style="width:0%"></div></div>
    <div class="stat" style="margin-top:0.75rem"><span class="stat-label">Motor Current</span><span class="stat-value" id="current">--</span></div>
  </div>

  <!-- Outdoor / ESP-NOW -->
  <div class="card">
    <h2>&#x1F32C; Outdoor (ESP-NOW)</h2>
    <div class="stat"><span class="stat-label">Wind Speed</span><span class="stat-value" id="wind">--</span></div>
    <div class="stat"><span class="stat-label">Rain</span><span class="stat-value" id="rain">--</span></div>
    <div class="stat"><span class="stat-label">Storm Lockout</span><span class="stat-value" id="storm">--</span></div>
    <div class="stat"><span class="stat-label">ESP-NOW Link</span><span class="stat-value" id="espnow-link">--</span></div>
  </div>

  <!-- System State -->
  <div class="card">
    <h2>&#x2699;&#xFE0F; System State</h2>
    <div class="stat"><span class="stat-label">Mode</span><span class="stat-value" id="mode">--</span></div>
    <div class="stat"><span class="stat-label">Motor</span><span class="stat-value" id="motor">--</span></div>
    <div class="stat"><span class="stat-label">Window Position</span><span class="stat-value" id="position">--</span></div>
    <div class="prog-bar-bg"><div class="prog-bar-fill" id="pos-bar" style="width:0%"></div></div>
    <div class="stat" style="margin-top:0.75rem"><span class="stat-label">WiFi</span><span class="stat-value" id="wifi">--</span></div>
  </div>

  <!-- Faults -->
  <div class="card">
    <h2>&#x26A0;&#xFE0F; Faults</h2>
    <div class="stat"><span class="stat-label">E-Stop</span><span class="stat-value" id="f-estop">--</span></div>
    <div class="stat"><span class="stat-label">INA219</span><span class="stat-value" id="f-ina">--</span></div>
    <div class="stat"><span class="stat-label">DHT22</span><span class="stat-value" id="f-dht">--</span></div>
    <div class="stat"><span class="stat-label">LDR</span><span class="stat-value" id="f-ldr">--</span></div>
    <div class="stat"><span class="stat-label">ESP-NOW</span><span class="stat-value" id="f-espnow">--</span></div>
    <div class="stat"><span class="stat-label">WiFi</span><span class="stat-value" id="f-wifi">--</span></div>
  </div>

  <!-- Google Sheets Status -->
  <div class="card">
    <h2>&#x1F4CB; Google Sheets Logging</h2>
    <div class="stat"><span class="stat-label">Status</span><span class="stat-value" id="gs-status">--</span></div>
    <div class="stat"><span class="stat-label">Last Logged</span><span class="stat-value" id="gs-time">--</span></div>
    <div class="stat"><span class="stat-label">Log Interval</span><span class="stat-value">2 minutes</span></div>
  </div>

  <!-- Setpoints -->
  <div class="card">
    <h2>&#x1F527; Adjust Setpoints</h2>
    <form id="sp-form">
      <div class="field"><label>PIN</label><input type="password" id="sp-pin" maxlength="10" placeholder="Enter PIN"></div>
      <div class="field"><label>Temp Open (&deg;C) &mdash; current: <span id="cur-to">--</span></label><input type="number" id="sp-tempOpen" step="0.5"></div>
      <div class="field"><label>Temp Close (&deg;C) &mdash; current: <span id="cur-tc">--</span></label><input type="number" id="sp-tempClose" step="0.5"></div>
      <div class="field"><label>Humidity Threshold (%) &mdash; current: <span id="cur-hum">--</span></label><input type="number" id="sp-humidity" step="1" min="0" max="100"></div>
      <div class="field"><label>Wind Close (km/h) &mdash; current: <span id="cur-wind">--</span></label><input type="number" id="sp-wind" step="1" min="0"></div>
      <button type="submit" class="btn btn-outline">Apply Setpoints</button>
      <div id="sp-msg"></div>
    </form>
  </div>

</div>

<div id="last-update">Last updated: --</div>

<script>
function badge(ok, trueLabel, falseLabel, trueClass, falseClass) {
  const label = ok ? trueLabel : falseLabel;
  const cls   = ok ? trueClass  : falseClass;
  return `<span class="badge ${cls}">${label}</span>`;
}

function faultBadge(active) {
  return active
    ? '<span class="badge badge-red">FAULT</span>'
    : '<span class="badge badge-green">OK</span>';
}

function set(id, html) {
  const el = document.getElementById(id);
  if (el) el.innerHTML = html;
}

function poll() {
  fetch('/data')
    .then(r => r.json())
    .then(d => {
      // Indoor
      set('temp',     d.temp.toFixed(1) + ' &deg;C');
      set('humidity', d.humidity.toFixed(1) + ' %');
      set('light',    d.light + ' %');
      set('current',  d.current.toFixed(1) + ' mA');
      document.getElementById('light-bar').style.width = d.light + '%';

      // Outdoor
      set('wind',  d.wind.toFixed(1) + ' km/h');
      set('rain',  badge(d.rain, 'RAIN', 'Clear', 'badge-yellow', 'badge-green'));
      set('storm', badge(d.storm, 'ACTIVE', 'Clear', 'badge-red', 'badge-green'));
      set('espnow-link', badge(d.espnow, 'Connected', 'No signal', 'badge-green', 'badge-red'));

      // System
      set('mode',     `<span class="badge badge-blue">${d.mode}</span>`);
      set('motor',    d.motor);
      set('position', d.position + ' %');
      document.getElementById('pos-bar').style.width = d.position + '%';
      set('wifi', badge(d.wifi, 'Connected', 'Disconnected', 'badge-green', 'badge-red'));

      // Faults
      set('f-estop',  faultBadge(d.faults.estop));
      set('f-ina',    faultBadge(d.faults.ina));
      set('f-dht',    faultBadge(d.faults.dht));
      set('f-ldr',    faultBadge(d.faults.ldr));
      set('f-espnow', faultBadge(d.faults.espnow));
      set('f-wifi',   faultBadge(d.faults.wifi));

      // Google Sheets
      if (d.gs.neverLogged) {
        set('gs-status', '<span class="sheets-wait">Waiting for first log...</span>');
        set('gs-time',   '--');
      } else if (d.gs.ok) {
        set('gs-status', '<span class="sheets-ok">&#x2713; Upload OK</span>');
        set('gs-time',   d.gs.time);
      } else {
        set('gs-status', '<span class="sheets-fail">&#x2717; Upload failed &mdash; no internet?</span>');
        set('gs-time',   d.gs.time.length > 4 ? 'Last success: ' + d.gs.time : 'Never');
      }

      // Setpoint current values
      set('cur-to',   d.sp.tempOpen.toFixed(1));
      set('cur-tc',   d.sp.tempClose.toFixed(1));
      set('cur-hum',  d.sp.humidity.toFixed(0));
      set('cur-wind', d.sp.windClose.toFixed(0));

      document.getElementById('last-update').textContent =
        'Last updated: ' + new Date().toLocaleTimeString();
    })
    .catch(() => {
      document.getElementById('last-update').textContent =
        'Last updated: connection error';
    });
}

// Setpoints form
document.getElementById('sp-form').addEventListener('submit', function(e) {
  e.preventDefault();
  const msg = document.getElementById('sp-msg');
  const body = new URLSearchParams({
    pin:       document.getElementById('sp-pin').value,
    tempOpen:  document.getElementById('sp-tempOpen').value,
    tempClose: document.getElementById('sp-tempClose').value,
    humidity:  document.getElementById('sp-humidity').value,
    windClose: document.getElementById('sp-wind').value
  });
  fetch('/setpoints', { method: 'POST', body: body })
    .then(r => r.json())
    .then(d => {
      if (d.ok) {
        msg.className = 'sp-ok';
        msg.textContent = 'Setpoints updated successfully.';
        poll();
      } else {
        msg.className = 'sp-err';
        msg.textContent = d.error || 'Update failed.';
      }
    })
    .catch(() => {
      msg.className = 'sp-err';
      msg.textContent = 'Network error.';
    });
});

poll();
setInterval(poll, 5000);
</script>
</body>
</html>
)rawhtml";

// ── /data JSON handler ────────────────────────────────────────
static void handleData() {
  // Build JSON manually — no extra library needed
  String j = "{";
  j += "\"temp\":"     + String(currentTemp, 2)     + ",";
  j += "\"humidity\":" + String(currentHumidity, 2) + ",";
  j += "\"light\":"    + String(lightPercent)        + ",";
  j += "\"current\":"  + String(current_mA, 2)       + ",";
  j += "\"wind\":"     + String(outdoorWindKmh, 1)   + ",";
  j += "\"rain\":"     + String(outdoorRain  ? "true" : "false") + ",";
  j += "\"storm\":"    + String(stormLockoutActive ? "true" : "false") + ",";
  j += "\"espnow\":"   + String(espNowConnected ? "true" : "false") + ",";
  j += "\"wifi\":"     + String(wifiConnected  ? "true" : "false") + ",";
  j += "\"motor\":\""  + motorStatus + "\",";
  j += "\"mode\":\""   + String(modeStr()) + "\",";
  j += "\"position\":" + String(positionPct()) + ",";

  // Faults object
  j += "\"faults\":{";
  j += "\"estop\":"  + String(faultEStop     ? "true" : "false") + ",";
  j += "\"ina\":"    + String(faultSensorINA ? "true" : "false") + ",";
  j += "\"dht\":"    + String(faultSensorDHT ? "true" : "false") + ",";
  j += "\"ldr\":"    + String(faultLDR       ? "true" : "false") + ",";
  j += "\"espnow\":" + String(faultEspNow    ? "true" : "false") + ",";
  j += "\"wifi\":"   + String(faultNoWifi    ? "true" : "false");
  j += "},";

  // Google Sheets status object
  j += "\"gs\":{";
  j += "\"ok\":"         + String(gsheetsLastUploadOk  ? "true" : "false") + ",";
  j += "\"neverLogged\":" + String(gsheetsNeverLogged  ? "true" : "false") + ",";
  j += "\"time\":\""     + gsheetsLastUploadTime + "\"";
  j += "},";

  // Current setpoints
  j += "\"sp\":{";
  j += "\"tempOpen\":"  + String(sp_tempOpen, 1)  + ",";
  j += "\"tempClose\":" + String(sp_tempClose, 1) + ",";
  j += "\"humidity\":"  + String(sp_humidity, 1)  + ",";
  j += "\"windClose\":" + String(sp_windClose, 1);
  j += "}";

  j += "}";

  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", j);
}

// ── /setpoints POST handler ───────────────────────────────────
static void handleSetpoints() {
  // Validate PIN first
  if (!server.hasArg("pin") || server.arg("pin") != DASHBOARD_PIN) {
    server.send(200, "application/json", "{\"ok\":false,\"error\":\"Incorrect PIN\"}");
    Serial.println("[DASHBOARD] Setpoint update rejected — wrong PIN.");
    return;
  }

  bool updated = false;

  if (server.hasArg("tempOpen")) {
    float v = server.arg("tempOpen").toFloat();
    if (v > 0.0f && v < 60.0f) { sp_tempOpen = v; updated = true; }
  }
  if (server.hasArg("tempClose")) {
    float v = server.arg("tempClose").toFloat();
    if (v > -10.0f && v < 50.0f) { sp_tempClose = v; updated = true; }
  }
  if (server.hasArg("humidity")) {
    float v = server.arg("humidity").toFloat();
    if (v >= 10.0f && v <= 100.0f) { sp_humidity = v; updated = true; }
  }
  if (server.hasArg("windClose")) {
    float v = server.arg("windClose").toFloat();
    if (v >= 5.0f && v <= 120.0f) { sp_windClose = v; updated = true; }
  }

  if (updated) {
    Serial.printf("[DASHBOARD] Setpoints updated: TempOpen=%.1f TempClose=%.1f Hum=%.0f Wind=%.0f\n",
                  sp_tempOpen, sp_tempClose, sp_humidity, sp_windClose);
    server.send(200, "application/json", "{\"ok\":true}");
  } else {
    server.send(200, "application/json", "{\"ok\":false,\"error\":\"No valid values supplied\"}");
  }
}

// ── / root handler ────────────────────────────────────────────
static void handleRoot() {
  // Inject the real Google Sheet URL into the page
  String page = String(HTML_PAGE);
  page.replace("SHEETS_URL_PLACEHOLDER",
               "https://docs.google.com/spreadsheets/d/" GSHEETS_SPREADSHEET_ID);
  server.send(200, "text/html", page);
}

// ── 404 handler ───────────────────────────────────────────────
static void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

// ============================================================
//  webDashboardInit() — call once in setup()
// ============================================================
void webDashboardInit() {
  server.on("/",          HTTP_GET,  handleRoot);
  server.on("/data",      HTTP_GET,  handleData);
  server.on("/setpoints", HTTP_POST, handleSetpoints);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("[DASHBOARD] Web server started on port 80.");
  if (wifiConnected) {
    Serial.printf("[DASHBOARD] Access at: http://%s/\n",
                  WiFi.localIP().toString().c_str());
  }
}

// ============================================================
//  webDashboardUpdate() — call every loop()
// ============================================================
void webDashboardUpdate() {
  server.handleClient();
}
