#include "network_manager.h"
#include "config.h"
#include "app_state.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>

static WebServer server(80);
static WiFiClient coreIotWifiClient;
static PubSubClient mqttClient(coreIotWifiClient);

static bool staConnected = false;
static bool apActive = true;
static unsigned long apShutdownAtMs = 0;
static unsigned long bootPressStartMs = 0;
static bool bootTriggered = false;

static char serialRxBuf[512];
static size_t serialRxIdx = 0;
static unsigned long lastTelemetryMs = 0;
static unsigned long lastMqttReconnectMs = 0;
static unsigned long lastCoreIotTelemetryMs = 0;

// ============================================================
// HTML Pages (PROGMEM)
// ============================================================
static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SmartHome 3 Zones - YoloUNO</title>
<style>
body{font-family:system-ui,-apple-system,sans-serif;background:#0f172a;color:#e2e8f0;margin:0;padding:16px}
h1{font-size:1.3rem;margin:0 0 12px;color:#38bdf8}
.nav{display:flex;gap:8px;margin-bottom:14px;flex-wrap:wrap}
.nav a{color:#cbd5e1;text-decoration:none;background:#1e293b;padding:6px 12px;border-radius:8px;font-size:.85rem;border:1px solid #334155}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:12px}
.card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:14px}
.card h2{font-size:1rem;margin:0 0 10px;color:#7dd3fc}
.row{display:flex;justify-content:space-between;margin:6px 0;font-size:.9rem}
.btns{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px}
button{border:none;border-radius:8px;padding:8px 12px;font-weight:600;cursor:pointer;background:#0284c7;color:#fff;font-size:.85rem}
button.sec{background:#dc2626}
button.gray{background:#475569}
button.ok{background:#16a34a}
.badge{padding:2px 8px;border-radius:999px;font-size:.8rem;font-weight:700;background:#334155}
.alarm{background:#991b1b;color:#fecaca;padding:8px 12px;border-radius:8px;margin-bottom:12px;display:none;font-weight:600}
</style>
</head>
<body>
<h1>SmartHome 3 Zones <span id="ver" class="badge">v1.0.0</span></h1>
<div class="nav">
  <a href="/">Dashboard</a>
  <a href="/settings">Wi-Fi Settings</a>
  <a href="/update">OTA Update</a>
</div>
<div id="alarmBox" class="alarm"></div>
<div class="card" style="margin-bottom:12px">
  <div class="row"><span>Mode: <strong id="mode">-</strong></span><span>IP: <strong id="ip">-</strong></span></div>
  <div class="btns">
    <button onclick="cmd('SET_MODE','NORMAL')" class="ok">NORMAL MODE</button>
    <button onclick="cmd('SET_MODE','SECURITY')" class="sec">SECURITY MODE</button>
    <button onclick="cmd('AUTO_RESET',1)" class="gray">AUTO RESET</button>
  </div>
</div>
<div class="grid">
  <div class="card">
    <h2>Khu 1: Cong &amp; An ninh</h2>
    <div class="row"><span>Trang thai cong:</span><strong id="gate">-</strong></div>
    <div class="row"><span>Khoang cach:</span><strong id="dist">-</strong></div>
    <div class="btns">
      <button onclick="cmd('GATE','OPEN')">Mo cong</button>
      <button onclick="cmd('GATE','CLOSE')" class="gray">Dong cong</button>
    </div>
  </div>
  <div class="card">
    <h2>Khu 2: Phong khach</h2>
    <div class="row"><span>Chuyen dong PIR:</span><strong id="pir">-</strong></div>
    <div class="row"><span>Anh sang ADC:</span><strong id="light">-</strong></div>
    <div class="row"><span>Den ban USB:</span><strong id="usb">-</strong></div>
    <div class="btns">
      <button onclick="cmd('USB',1)">Bat USB</button>
      <button onclick="cmd('USB',0)" class="gray">Tat USB</button>
      <button onclick="cmd('LED_COLOR',1)">Doi mau LED</button>
    </div>
  </div>
  <div class="card">
    <h2>Khu 3: Vi khi hau</h2>
    <div class="row"><span>Nhiet do:</span><strong id="temp">-</strong></div>
    <div class="row"><span>Do am:</span><strong id="hum">-</strong></div>
    <div class="row"><span>Quat (PWM):</span><strong id="fan">-</strong></div>
    <div class="row"><span>Relay:</span><strong id="relay">-</strong></div>
    <div class="btns">
      <button onclick="cmd('FAN',0)" class="gray">Quat OFF</button>
      <button onclick="cmd('FAN',150)">Quat MED</button>
      <button onclick="cmd('FAN',255)">Quat HIGH</button>
      <button onclick="cmd('RELAY',1)">Bat Relay</button>
      <button onclick="cmd('RELAY',0)" class="gray">Tat Relay</button>
    </div>
  </div>
</div>
<script>
async function refresh(){
  try{
    const r = await fetch('/api/status');
    const d = await r.json();
    document.getElementById('ver').textContent = 'v' + d.version;
    document.getElementById('mode').textContent = d.mode;
    document.getElementById('ip').textContent = d.ip;
    document.getElementById('gate').textContent = d.gate;
    document.getElementById('dist').textContent = d.dist.toFixed(1) + ' cm';
    document.getElementById('pir').textContent = d.pir ? 'CO NGUOI' : 'KHONG';
    document.getElementById('light').textContent = d.light;
    document.getElementById('usb').textContent = d.usb ? 'BAT' : 'TAT';
    document.getElementById('temp').textContent = d.temp.toFixed(1) + ' C';
    document.getElementById('hum').textContent = d.hum.toFixed(1) + ' %';
    const fanText = d.fan === 0 ? 'OFF (0)' : (d.fan < 200 ? 'MED (' + d.fan + ') - LED Cam' : 'HIGH (' + d.fan + ') - LED Xanh');
    document.getElementById('fan').textContent = fanText;
    document.getElementById('relay').textContent = d.relay ? 'BAT' : 'TAT';
    const ab = document.getElementById('alarmBox');
    if(d.alarm > 0){
      ab.style.display = 'block';
      ab.textContent = 'CANH BAO CAP ' + d.alarm + '!';
    }else{
      ab.style.display = 'none';
    }
  }catch(e){}
}
async function cmd(c,v){
  await fetch('/api/control',{
    method:'POST',
    headers:{'Content-Type':'application/json'},
    body:JSON.stringify({cmd:c,val:v})
  });
  refresh();
}
setInterval(refresh, 1000);
refresh();
</script>
</body>
</html>
)rawliteral";

static const char SETTINGS_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wi-Fi Settings</title>
<style>
body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;padding:20px;max-width:420px;margin:auto}
input,button{width:100%;padding:10px;margin:8px 0;border-radius:8px;border:1px solid #334155;box-sizing:border-box}
input{background:#1e293b;color:#fff}
button{background:#0284c7;color:#fff;font-weight:700;border:none;cursor:pointer}
a{color:#38bdf8}
#msg{margin-top:12px;padding:10px;border-radius:8px;background:#1e293b}
</style>
</head>
<body>
<h2>Cau hinh Wi-Fi (AP -&gt; STA)</h2>
<p><a href="/">&larr; Ve Dashboard</a></p>
<form id="f">
  <label>SSID (Wi-Fi 2.4GHz):</label>
  <input id="ssid" required placeholder="Nhap ten Wi-Fi">
  <label>Mat khau:</label>
  <input id="pass" type="password" placeholder="Nhap mat khau">
  <button type="submit">Ket noi Wi-Fi</button>
</form>
<div id="msg">San sang cau hinh.</div>
<script>
document.getElementById('f').onsubmit = async (e) => {
  e.preventDefault();
  const msg = document.getElementById('msg');
  msg.textContent = 'Dang ket noi...';
  const body = new URLSearchParams({
    ssid: document.getElementById('ssid').value,
    pass: document.getElementById('pass').value
  });
  try{
    const r = await fetch('/connect',{method:'POST',body});
    const d = await r.json();
    if(d.ok){
      msg.textContent = 'Ket noi thanh cong! IP STA: ' + d.ip + ' (AP se tat sau 5 giay)';
    }else{
      msg.textContent = 'That bai: ' + (d.error || 'Khong ket noi duoc');
    }
  }catch(err){
    msg.textContent = 'Loi gui yeu cau';
  }
};
</script>
</body>
</html>
)rawliteral";

static const char UPDATE_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>OTA Firmware Update</title>
<style>
body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;padding:20px;max-width:420px;margin:auto}
input,button{width:100%;padding:10px;margin:10px 0;border-radius:8px;box-sizing:border-box}
button{background:#16a34a;color:#fff;font-weight:700;border:none;cursor:pointer}
a{color:#38bdf8}
</style>
</head>
<body>
<h2>Cap nhat Firmware OTA</h2>
<p><a href="/">&larr; Ve Dashboard</a></p>
<form method="POST" action="/update" enctype="multipart/form-data">
  <input type="file" name="update" accept=".bin" required>
  <button type="submit">Nap Firmware (.bin)</button>
</form>
</body>
</html>
)rawliteral";

// ============================================================
// Command Execution (Shared by Serial JSON & Web /api/control)
// ============================================================
static void applyControlJson(const JsonDocument &doc) {
    const char *cmd = doc["cmd"] | "";
    if (strlen(cmd) == 0) return;

    if (strcmp(cmd, "OTA") == 0) {
        const char *url = doc["url"] | "";
        if (strlen(url) > 0 && WiFi.status() == WL_CONNECTED) {
            HTTPClient http;
            http.begin(url);
            int code = http.GET();
            if (code == HTTP_CODE_OK) {
                int len = http.getSize();
                WiFiClient *stream = http.getStreamPtr();
                if (Update.begin(len > 0 ? (size_t)len : UPDATE_SIZE_UNKNOWN)) {
                    size_t written = Update.writeStream(*stream);
                    if (written > 0 && Update.end(true) && Update.isFinished()) {
                        http.end();
                        delay(200);
                        ESP.restart();
                    }
                }
            }
            http.end();
        }
        return;
    }

    if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (strcmp(cmd, "SET_MODE") == 0) {
            const char *val = doc["val"] | "NORMAL";
            if (strcmp(val, "SECURITY") == 0) {
                g_sysState.sysMode = MODE_SECURITY;
                g_sysState.gateManualOverride = false;
                g_sysState.roomManualOverride = false;
                g_sysState.climateManualOverride = false;
                g_sysState.usbLightOn = false;
                g_sysState.fanSpeed = 0;
                g_sysState.relayOn = false;
                g_sysState.alarmLevel = 0;
            } else {
                g_sysState.sysMode = MODE_NORMAL;
                g_sysState.alarmLevel = 0;
            }
        } else if (strcmp(cmd, "GATE") == 0) {
            const char *val = doc["val"] | "";
            if (g_sysState.sysMode == MODE_NORMAL) {
                if (strcmp(val, "OPEN") == 0) {
                    g_sysState.gateManualOverride = true;
                    g_sysState.gateState = GATE_OPENING;
                } else if (strcmp(val, "CLOSE") == 0) {
                    g_sysState.gateManualOverride = false;
                    g_sysState.gateState = GATE_CLOSING;
                }
            }
        } else if (strcmp(cmd, "USB") == 0) {
            if (g_sysState.sysMode == MODE_NORMAL) {
                g_sysState.roomManualOverride = true;
                g_sysState.usbLightOn = (doc["val"].as<int>() != 0);
            }
        } else if (strcmp(cmd, "LED_COLOR") == 0) {
            g_sysState.roomLedColorIdx = (g_sysState.roomLedColorIdx + 1) % 4;
        } else if (strcmp(cmd, "FAN") == 0) {
            if (g_sysState.sysMode == MODE_NORMAL) {
                g_sysState.climateManualOverride = true;
                int spd = doc["val"].as<int>();
                if (spd < 0) spd = 0;
                if (spd > 255) spd = 255;
                g_sysState.fanSpeed = (uint8_t)spd;
            }
        } else if (strcmp(cmd, "RELAY") == 0) {
            if (g_sysState.sysMode == MODE_NORMAL) {
                g_sysState.climateManualOverride = true;
                g_sysState.relayOn = (doc["val"].as<int>() != 0);
            }
        } else if (strcmp(cmd, "AUTO_RESET") == 0) {
            g_sysState.gateManualOverride = false;
            g_sysState.roomManualOverride = false;
            g_sysState.climateManualOverride = false;
            g_sysState.alarmLevel = 0;
        } else if (strcmp(cmd, "THRESH") == 0) {
            if (!doc["temp_high"].isNull()) {
                g_sysState.tempHighThresh = doc["temp_high"].as<float>();
            }
            if (!doc["temp_low"].isNull()) {
                g_sysState.tempLowThresh = doc["temp_low"].as<float>();
            }
            if (!doc["temp_danger"].isNull()) {
                g_sysState.tempDangerThresh = doc["temp_danger"].as<float>();
            }
            if (!doc["light_dark"].isNull()) {
                g_sysState.lightDarkThresh = doc["light_dark"].as<int>();
            }
        }
        xSemaphoreGive(g_stateMutex);
    }
}

// ============================================================
// WebServer Handlers
// ============================================================
static void handleRoot() {
    server.send_P(200, "text/html", INDEX_HTML);
}

static void handleSettings() {
    server.send_P(200, "text/html", SETTINGS_HTML);
}

static void handleUpdatePage() {
    server.send_P(200, "text/html", UPDATE_HTML);
}

static void handleApiStatus() {
    SystemState s;
    if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s = g_sysState;
        xSemaphoreGive(g_stateMutex);
    } else {
        server.send(503, "application/json", "{\"error\":\"busy\"}");
        return;
    }

    char ipBuf[24];
    getLocalIPString(ipBuf, sizeof(ipBuf));

    JsonDocument doc;
    doc["mode"] = modeToStr(s.sysMode);
    doc["gate"] = gateStateToStr(s.gateState);
    doc["dist"] = roundf(s.distanceCm * 10.0f) / 10.0f;
    doc["pir"] = s.pirDetected ? 1 : 0;
    doc["light"] = s.lightAdc;
    doc["usb"] = s.usbLightOn ? 1 : 0;
    doc["led_color"] = s.roomLedColorIdx;
    doc["temp"] = roundf(s.temperature * 10.0f) / 10.0f;
    doc["hum"] = roundf(s.humidity * 10.0f) / 10.0f;
    doc["fan"] = s.fanSpeed;
    doc["relay"] = s.relayOn ? 1 : 0;
    doc["alarm"] = s.alarmLevel;
    doc["version"] = FIRMWARE_VERSION;
    doc["ip"] = ipBuf;
    doc["sta_connected"] = staConnected;

    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

static void handleApiControl() {
    if (server.hasArg("plain")) {
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, server.arg("plain"));
        if (!err) {
            applyControlJson(doc);
            server.send(200, "application/json", "{\"ok\":true}");
            return;
        }
    }
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_json\"}");
}

static void handleConnect() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    if (ssid.length() == 0) {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing_ssid\"}");
        return;
    }

    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start < STA_CONNECT_TIMEOUT_MS)) {
        delay(200);
    }

    if (WiFi.status() == WL_CONNECTED) {
        staConnected = true;
        apShutdownAtMs = millis() + AP_GRACE_PERIOD_MS;
        xSemaphoreGive(xBinarySemaphoreInternet);

        String ip = WiFi.localIP().toString();
        String resp = "{\"ok\":true,\"ip\":\"" + ip + "\"}";
        server.send(200, "application/json", resp);
    } else {
        staConnected = false;
        WiFi.disconnect(false);
        WiFi.mode(WIFI_AP);
        server.send(200, "application/json", "{\"ok\":false,\"error\":\"timeout\"}");
    }
}

static void handleWifiStatus() {
    JsonDocument doc;
    doc["sta_connected"] = staConnected;
    doc["ap_active"] = apActive;
    doc["ssid"] = staConnected ? WiFi.SSID() : String(AP_SSID);
    char ipBuf[24];
    getLocalIPString(ipBuf, sizeof(ipBuf));
    doc["ip"] = ipBuf;
    doc["rssi"] = staConnected ? WiFi.RSSI() : 0;

    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

static void handleOtaUploadDone() {
    bool ok = !Update.hasError();
    server.sendHeader("Connection", "close");
    server.send(200, "text/html",
                ok ? "<h3>OTA thanh cong! Dang khoi dong lai...</h3><meta http-equiv='refresh' content='5;url=/'>"
                   : "<h3>OTA that bai!</h3><a href='/update'>Thu lai</a>");
    if (ok) {
        delay(500);
        ESP.restart();
    }
}

static void handleOtaUploadChunk() {
    HTTPUpload &upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
        Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (!Update.hasError()) {
            Update.write(upload.buf, upload.currentSize);
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        Update.end(true);
    }
}

// ============================================================
// Public Functions
// ============================================================
void getLocalIPString(char *buf, size_t len) {
    if (staConnected && WiFi.status() == WL_CONNECTED) {
        snprintf(buf, len, "%s", WiFi.localIP().toString().c_str());
    } else {
        snprintf(buf, len, "%s", WiFi.softAPIP().toString().c_str());
    }
}

bool isStaConnected() {
    return staConnected && (WiFi.status() == WL_CONNECTED);
}

static void startApMode() {
    if (mqttClient.connected()) {
        mqttClient.disconnect();
    }
    if (WiFi.getMode() != WIFI_OFF) {
        WiFi.disconnect(false);
    }
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    staConnected = false;
    apActive = true;
    apShutdownAtMs = 0;
    Serial.printf("[WIFI] AP started: %s | IP: %s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
}

static void coreIotRpcCallback(char *topic, byte *payload, unsigned int length) {
    (void)topic;
    if (length == 0 || length >= 512) return;

    char buf[512];
    memcpy(buf, payload, length);
    buf[length] = '\0';

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, buf);
    if (err) return;

    if (!doc["cmd"].isNull()) {
        applyControlJson(doc);
        return;
    }

    if (!doc["params"].isNull() && doc["params"].is<JsonObjectConst>() && !doc["params"]["cmd"].isNull()) {
        JsonDocument paramDoc;
        paramDoc.set(doc["params"]);
        applyControlJson(paramDoc);
        return;
    }

    const char *method = doc["method"] | "";
    if (strlen(method) > 0) {
        JsonDocument mapped;
        if (strcmp(method, "setSecurityMode") == 0) {
            mapped["cmd"] = "SET_MODE";
            mapped["val"] = doc["params"].as<bool>() ? "SECURITY" : "NORMAL";
        } else if (strcmp(method, "setGate") == 0) {
            mapped["cmd"] = "GATE";
            mapped["val"] = doc["params"].as<bool>() ? "OPEN" : "CLOSE";
        } else if (strcmp(method, "setUsb") == 0) {
            mapped["cmd"] = "USB";
            mapped["val"] = doc["params"].as<bool>() ? 1 : 0;
        } else if (strcmp(method, "setFan") == 0) {
            mapped["cmd"] = "FAN";
            mapped["val"] = doc["params"].as<int>();
        } else if (strcmp(method, "setRelay") == 0) {
            mapped["cmd"] = "RELAY";
            mapped["val"] = doc["params"].as<bool>() ? 1 : 0;
        } else if (strcmp(method, "autoReset") == 0) {
            mapped["cmd"] = "AUTO_RESET";
        }
        if (!mapped["cmd"].isNull()) {
            applyControlJson(mapped);
        }
    }
}

static void publishCoreIotTelemetry() {
    if (!mqttClient.connected()) return;

    SystemState s;
    if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s = g_sysState;
        xSemaphoreGive(g_stateMutex);
    } else {
        return;
    }

    const char *tempLevel = "ok";
    if (s.temperature > s.tempDangerThresh) {
        tempLevel = "danger";
    } else if (s.temperature > s.tempHighThresh) {
        tempLevel = "warm";
    }

    const char *humLevel = "ok";
    if (s.humidity > 85.0f) {
        humLevel = "danger";
    } else if (s.humidity > 70.0f) {
        humLevel = "humid";
    } else if (s.humidity < 35.0f) {
        humLevel = "dry";
    }

    bool alertActive = (s.alarmLevel > 0) ||
                       (strcmp(tempLevel, "danger") == 0) ||
                       (strcmp(humLevel, "danger") == 0);

    JsonDocument doc;
    doc["mode"] = modeToStr(s.sysMode);
    doc["gate"] = gateStateToStr(s.gateState);
    doc["dist"] = roundf(s.distanceCm * 10.0f) / 10.0f;
    doc["pir"] = s.pirDetected ? 1 : 0;
    doc["light"] = s.lightAdc;
    doc["usb"] = s.usbLightOn ? 1 : 0;
    doc["temp"] = roundf(s.temperature * 10.0f) / 10.0f;
    doc["hum"] = roundf(s.humidity * 10.0f) / 10.0f;
    doc["fan"] = s.fanSpeed;
    doc["relay"] = s.relayOn ? 1 : 0;
    doc["alarm"] = s.alarmLevel;
    doc["temp_level"] = tempLevel;
    doc["hum_level"] = humLevel;
    doc["alert_active"] = alertActive;

    char payload[384];
    serializeJson(doc, payload, sizeof(payload));
    mqttClient.publish("v1/devices/me/telemetry", payload);
}

void initNetworkManager() {
    pinMode(PIN_BOOT_BTN, INPUT_PULLUP);

    mqttClient.setServer(COREIOT_HOST, COREIOT_PORT);
    mqttClient.setCallback(coreIotRpcCallback);
    mqttClient.setBufferSize(512);

    if (strlen(DEFAULT_STA_SSID) > 0) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(DEFAULT_STA_SSID, DEFAULT_STA_PASS);
        unsigned long start = millis();
        while (WiFi.status() != WL_CONNECTED && (millis() - start < STA_CONNECT_TIMEOUT_MS)) {
            delay(200);
        }
        if (WiFi.status() == WL_CONNECTED) {
            staConnected = true;
            apActive = false;
            xSemaphoreGive(xBinarySemaphoreInternet);
        } else {
            startApMode();
        }
    } else {
        startApMode();
    }

    server.on("/", HTTP_GET, handleRoot);
    server.on("/settings", HTTP_GET, handleSettings);
    server.on("/connect", HTTP_POST, handleConnect);
    server.on("/wifi_status", HTTP_GET, handleWifiStatus);
    server.on("/api/status", HTTP_GET, handleApiStatus);
    server.on("/api/control", HTTP_POST, handleApiControl);
    server.on("/update", HTTP_GET, handleUpdatePage);
    server.on("/update", HTTP_POST, handleOtaUploadDone, handleOtaUploadChunk);
    server.begin();
}

static void pollSerialCommands() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            if (serialRxIdx > 0) {
                serialRxBuf[serialRxIdx] = '\0';
                JsonDocument doc;
                DeserializationError err = deserializeJson(doc, serialRxBuf);
                if (!err) {
                    applyControlJson(doc);
                }
                serialRxIdx = 0;
            }
        } else {
            if (serialRxIdx < sizeof(serialRxBuf) - 1) {
                serialRxBuf[serialRxIdx++] = c;
            } else {
                serialRxIdx = 0; // Overflow protection
            }
        }
    }
}

static void sendSerialTelemetry() {
    SystemState s;
    if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s = g_sysState;
        xSemaphoreGive(g_stateMutex);
    } else {
        return;
    }

    // Format: {"mode":"NORMAL","gate":"CLOSED","dist":45.2,"pir":0,"light":1250,"usb":1,"temp":29.5,"hum":65.0,"fan":150,"relay":0,"alarm":0}\n
    Serial.printf(
        "{\"mode\":\"%s\",\"gate\":\"%s\",\"dist\":%.1f,\"pir\":%d,\"light\":%d,\"usb\":%d,\"temp\":%.1f,\"hum\":%.1f,\"fan\":%u,\"relay\":%d,\"alarm\":%u}\n",
        modeToStr(s.sysMode),
        gateStateToStr(s.gateState),
        s.distanceCm,
        s.pirDetected ? 1 : 0,
        s.lightAdc,
        s.usbLightOn ? 1 : 0,
        s.temperature,
        s.humidity,
        s.fanSpeed,
        s.relayOn ? 1 : 0,
        s.alarmLevel
    );
}

void Task_NetworkAndGateway(void *pvParameters) {
    (void)pvParameters;
    lastTelemetryMs = millis();

    for (;;) {
        unsigned long now = millis();

        // 1. Handle BOOT button (GPIO 0) > 100ms to reset to AP mode
        if (digitalRead(PIN_BOOT_BTN) == LOW) {
            if (bootPressStartMs == 0) {
                bootPressStartMs = now;
            } else if (!bootTriggered && (now - bootPressStartMs >= BOOT_BTN_HOLD_MS)) {
                bootTriggered = true;
                startApMode();
            }
        } else {
            bootPressStartMs = 0;
            bootTriggered = false;
        }

        // 2. Grace period AP shutdown after STA connected
        if (apActive && apShutdownAtMs > 0 && now >= apShutdownAtMs) {
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_STA);
            apActive = false;
            apShutdownAtMs = 0;
        }

        // 3. Handle WebServer requests
        server.handleClient();

        // 4. CoreIoT MQTT Client (only when STA is connected)
        if (isStaConnected()) {
            if (strcmp(COREIOT_TOKEN, "YOUR_DEVICE_ACCESS_TOKEN") == 0 || strlen(COREIOT_TOKEN) == 0) {
                if (now - lastMqttReconnectMs >= 10000UL) {
                    lastMqttReconnectMs = now;
                    Serial.println("[MQTT] COREIOT_TOKEN chua duoc dien trong include/config.h!");
                }
            } else if (!mqttClient.connected()) {
                if (now - lastMqttReconnectMs >= 5000UL) {
                    lastMqttReconnectMs = now;
                    Serial.printf("[MQTT] Connecting to %s:%d...\n", COREIOT_HOST, COREIOT_PORT);
                    if (mqttClient.connect("YoloUNO_SmartHome", COREIOT_TOKEN, nullptr)) {
                        mqttClient.subscribe("v1/devices/me/rpc/request/+");
                        Serial.println("[MQTT] Connected to CoreIoT!");
                    } else {
                        Serial.printf("[MQTT] Connect failed, rc=%d\n", mqttClient.state());
                    }
                }
            } else {
                mqttClient.loop();
                if (now - lastCoreIotTelemetryMs >= COREIOT_TELEMETRY_MS) {
                    lastCoreIotTelemetryMs = now;
                    publishCoreIotTelemetry();
                }
            }
        } else if (mqttClient.connected()) {
            mqttClient.disconnect();
        }

        // 5. Non-blocking Serial JSON command receiver
        pollSerialCommands();

        // 6. Periodic 500ms Serial JSON telemetry
        if (now - lastTelemetryMs >= SERIAL_TELEMETRY_MS) {
            lastTelemetryMs = now;
            sendSerialTelemetry();
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
