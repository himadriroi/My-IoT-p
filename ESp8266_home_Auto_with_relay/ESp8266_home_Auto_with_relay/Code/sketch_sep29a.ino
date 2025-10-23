#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <WiFiManager.h>
#include <ArduinoOTA.h>
#include <DNSServer.h>
#include <ArduinoJson.h>
#include <WebSocketsServer.h>

// --- HC-SR04 Sensor Configuration --- //
const int TRIG_PIN = D5;  // GPIO14 on NodeMCU
const int ECHO_PIN = D6;  // GPIO12 on NodeMCU

// --- WebSocket Server --- //
WebSocketsServer webSocket = WebSocketsServer(81);

// --- Function Prototypes for HC-SR04 --- //
float measureDistanceCm();
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

// --- Configuration --- //
const char* ssid = "ASSASSIN";
const char* password = "Sr5051380@";
const char* otaHostname = "Auto Home ESP8266";
const char* mdnsHostname = "himadri";  // mDNS hostname

// --- Web Server --- //
ESP8266WebServer server(80);

// --- Device Management --- //
struct Device {
  String id;
  String name;
  String type;
  int pin;
  bool state;
  int intensity;
  int speed;
};

#define MAX_DEVICES 10
Device devices[MAX_DEVICES];
int deviceCount = 0;

// --- Function Prototypes --- //
void setupWiFi();
void setupOTA();
void setupmDNS();
void handleRoot();
void handleNotFound();
void handleGetDevices();
void handleAddDevice();
void handleUpdateDevice();
void handleDeleteDevice();
void handleControlDevice();
void saveDevicesConfig();
void loadDevicesConfig();
void setupDevicePins();

void setup() {
  Serial.begin(115200);
  Serial.println("\nBooting...");

  WiFiManager wifiManager;
  if (!wifiManager.autoConnect("AutoHomeAP", "Sr5051380@")) {
    Serial.println("Failed to connect and timed out");
    ESP.restart();
  }
  Serial.println("WiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  setupmDNS();  // Initialize mDNS
  setupOTA();
  loadDevicesConfig();
  setupDevicePins();

  // --- HC-SR04 Setup --- //
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // --- WebSocket Setup --- //
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);
  Serial.println("WebSocket server started on port 81");

  // --- Web Server Routes --- //
  server.on("/", handleRoot);
  server.on("/devices", HTTP_GET, handleGetDevices);
  server.on("/addDevice", HTTP_POST, handleAddDevice);
  server.on("/updateDevice", HTTP_POST, handleUpdateDevice);
  server.on("/deleteDevice", HTTP_POST, handleDeleteDevice);
  server.on("/controlDevice", HTTP_POST, handleControlDevice);
  server.onNotFound(handleNotFound);

  server.begin();
  Serial.println("HTTP server started");
  Serial.print("Access via: http://");
  Serial.print(mdnsHostname);
  Serial.println(".local");
  Serial.print("Or via IP: http://");
  Serial.println(WiFi.localIP());
}

void loop() {
  server.handleClient();
  ArduinoOTA.handle();
  webSocket.loop();
  MDNS.update();  // Update mDNS

  static unsigned long lastSensorRead = 0;
  if (millis() - lastSensorRead > 500) {
    float distanceCm = measureDistanceCm();
    if (distanceCm > 0) {
      DynamicJsonDocument doc(256);
      doc["type"] = "sensorData";
      doc["distanceCm"] = distanceCm;
      doc["distanceMm"] = distanceCm * 10;
      doc["distanceInch"] = distanceCm / 2.54;
      doc["distanceMeter"] = distanceCm / 100;

      String jsonString;
      serializeJson(doc, jsonString);
      webSocket.broadcastTXT(jsonString);
    }
    lastSensorRead = millis();
  }
}

void setupWiFi() {
  // WiFi is handled by WiFiManager
}

void setupmDNS() {
  if (MDNS.begin(mdnsHostname)) {
    Serial.println("mDNS responder started");
    Serial.print("Hostname: ");
    Serial.print(mdnsHostname);
    Serial.println(".local");
    
    // Add service to mDNS
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("ws", "tcp", 81);
  } else {
    Serial.println("Error setting up mDNS responder!");
  }
}

void setupOTA() {
  ArduinoOTA.setHostname(otaHostname);
  ArduinoOTA.onStart([]() {
    String type;
    if (ArduinoOTA.getCommand() == U_FLASH) {
      type = "sketch";
    } else {
      type = "filesystem";
    }
    Serial.println("Start updating " + type);
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\nEnd");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("Progress: %u%%\r", (progress / (total / 100)));
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("Error[%u]: ", error);
    if (error == OTA_AUTH_ERROR) {
      Serial.println("Auth Failed");
    } else if (error == OTA_BEGIN_ERROR) {
      Serial.println("Begin Failed");
    } else if (error == OTA_CONNECT_ERROR) {
      Serial.println("Connect Failed");
    } else if (error == OTA_RECEIVE_ERROR) {
      Serial.println("Receive Failed");
    } else if (error == OTA_END_ERROR) {
      Serial.println("End Failed");
    }
  });
  ArduinoOTA.begin();
  Serial.println("OTA Initialized");
  Serial.print("OTA IP: ");
  Serial.println(WiFi.localIP());
}

void handleRoot() {
  String html = "<!DOCTYPE html>\n";
  html += "<html>\n";
  html += "<head>\n";
  html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
  html += "<title>ESP8266 Home Automation - himadri.local</title>\n";
  html += "<style>\n";
  html += "  * { margin: 0; padding: 0; box-sizing: border-box; }\n";
  html += "  body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); color: white; min-height: 100vh; padding: 20px; }\n";
  html += "  .container { max-width: 400px; margin: auto; }\n";
  html += "  .header { text-align: center; margin-bottom: 30px; }\n";
  html += "  .header h1 { font-size: 2.5em; font-weight: 300; margin-bottom: 10px; }\n";
  html += "  .header .subtitle { opacity: 0.8; font-size: 1.1em; }\n";
  html += "  .device-grid { display: grid; gap: 20px; margin-bottom: 30px; }\n";
  html += "  .device-card { background: rgba(255,255,255,0.1); backdrop-filter: blur(10px); border-radius: 20px; padding: 20px; border: 1px solid rgba(255,255,255,0.2); transition: all 0.3s ease; }\n";
  html += "  .device-card:hover { transform: translateY(-5px); box-shadow: 0 20px 40px rgba(0,0,0,0.3); }\n";
  html += "  .device-header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 15px; }\n";
  html += "  .device-name { font-size: 1.3em; font-weight: 600; }\n";
  html += "  .device-type { font-size: 0.9em; opacity: 0.7; text-transform: uppercase; letter-spacing: 1px; }\n";
  html += "  .controls { display: flex; flex-wrap: wrap; gap: 10px; align-items: center; }\n";
  html += "  .btn { background: rgba(255,255,255,0.2); color: white; border: none; padding: 12px 20px; border-radius: 25px; cursor: pointer; font-weight: 600; transition: all 0.3s ease; backdrop-filter: blur(10px); }\n";
  html += "  .btn:hover { background: rgba(255,255,255,0.3); transform: scale(1.05); }\n";
  html += "  .btn:active { transform: scale(0.95); }\n";
  html += "  .btn.on { background: linear-gradient(45deg, #4CAF50, #45a049); box-shadow: 0 4px 15px rgba(76,175,80,0.4); }\n";
  html += "  .btn.off { background: linear-gradient(45deg, #f44336, #da190b); box-shadow: 0 4px 15px rgba(244,67,54,0.4); }\n";
  html += "  .btn.delete { background: linear-gradient(45deg, #ff6b6b, #ee5a52); }\n";
  html += "  .slider-container { display: flex; align-items: center; gap: 15px; flex: 1; }\n";
  html += "  .slider { flex: 1; height: 6px; border-radius: 3px; background: rgba(255,255,255,0.3); outline: none; -webkit-appearance: none; }\n";
  html += "  .slider::-webkit-slider-thumb { appearance: none; width: 20px; height: 20px; border-radius: 50%; background: white; cursor: pointer; box-shadow: 0 2px 10px rgba(0,0,0,0.3); }\n";
  html += "  .slider::-moz-range-thumb { width: 20px; height: 20px; border-radius: 50%; background: white; cursor: pointer; border: none; box-shadow: 0 2px 10px rgba(0,0,0,0.3); }\n";
  html += "  .percentage { font-weight: 600; min-width: 40px; text-align: center; }\n";
  html += "  .speed-controls { display: flex; gap: 8px; }\n";
  html += "  .speed-btn { padding: 8px 12px; font-size: 0.9em; min-width: 50px; }\n";
  html += "  .add-device-section { background: rgba(255,255,255,0.1); backdrop-filter: blur(10px); border-radius: 20px; padding: 25px; border: 1px solid rgba(255,255,255,0.2); }\n";
  html += "  .add-device-section h2 { margin-bottom: 20px; font-weight: 600; }\n";
  html += "  .form-group { margin-bottom: 15px; }\n";
  html += "  .form-input, .form-select { width: 100%; padding: 15px; border: none; border-radius: 15px; background: rgba(255,255,255,0.2); color: white; font-size: 1em; backdrop-filter: blur(10px); }\n";
  html += "  .form-input::placeholder { color: rgba(255,255,255,0.7); }\n";
  html += "  .form-select option { background: #333; color: white; }\n";
  html += "  .add-btn { width: 100%; padding: 15px; background: linear-gradient(45deg, #667eea, #764ba2); color: white; border: none; border-radius: 15px; font-size: 1.1em; font-weight: 600; cursor: pointer; transition: all 0.3s ease; }\n";
  html += "  .add-btn:hover { transform: translateY(-2px); box-shadow: 0 10px 25px rgba(102,126,234,0.4); }\n";
  html += "  .status-indicator { width: 12px; height: 12px; border-radius: 50%; margin-left: 10px; }\n";
  html += "  .status-on { background: #4CAF50; box-shadow: 0 0 10px #4CAF50; }\n";
  html += "  .status-off { background: #666; }\n";
  html += "  .sensor-section { background: rgba(255,255,255,0.1); backdrop-filter: blur(10px); border-radius: 20px; padding: 25px; border: 1px solid rgba(255,255,255,0.2); margin-bottom: 20px; }\n";
  html += "  .sensor-section h2 { margin-bottom: 15px; font-weight: 600; }\n";
  html += "  .sensor-data-card { background: rgba(255,255,255,0.05); padding: 15px; border-radius: 10px; }\n";
  html += "  .sensor-data-card p { margin-bottom: 8px; font-size: 1.1em; display: flex; justify-content: space-between; }\n";
  html += "  .sensor-data-card p:last-child { margin-bottom: 0; }\n";
  html += "  .sensor-data-card span { font-weight: bold; color: #61dafb; }\n";
  html += "  .connection-info { background: rgba(255,255,255,0.1); padding: 15px; border-radius: 10px; margin-bottom: 20px; text-align: center; }\n";
  html += "  .connection-info p { margin: 5px 0; font-size: 0.9em; opacity: 0.8; }\n";
  html += "  @media (max-width: 480px) { .container { padding: 10px; } .device-card { padding: 15px; } }\n";
  html += "</style>\n";
  html += "</head>\n";
  html += "<body>\n";
  html += "<div class=\"container\">\n";
  
  html += "<div class=\"connection-info\">\n";
  html += "  <p><strong>Access via:</strong> himadri.local</p>\n";
  html += "  <p><strong>IP Address:</strong> " + WiFi.localIP().toString() + "</p>\n";
  html += "</div>\n";
  
  html += "<div class=\"header\">\n";
  html += "  <h1>Smart Home</h1>\n";
  html += "  <div class=\"subtitle\">Control your devices via himadri.local</div>\n";
  html += "</div>\n";
  html += "<div class=\"device-grid\" id=\"devices-list\"></div>\n";

  html += "<div class=\"sensor-section\">\n";
  html += "  <h2>Ultrasonic Sensor (HC-SR04)</h2>\n";
  html += "  <div class=\"sensor-data-card\">\n";
  html += "    <p>Distance: <span id=\"distanceCm\">--</span> cm</p>\n";
  html += "    <p>Distance: <span id=\"distanceMm\">--</span> mm</p>\n";
  html += "    <p>Distance: <span id=\"distanceInch\">--</span> inch</p>\n";
  html += "    <p>Distance: <span id=\"distanceMeter\">--</span> meter</p>\n";
  html += "  </div>\n";
  html += "</div>\n";

  html += "<div class=\"add-device-section\">\n";
  html += "  <h2>Add New Device</h2>\n";
  html += "  <div class=\"form-group\">\n";
  html += "    <input type=\"text\" id=\"deviceName\" class=\"form-input\" placeholder=\"Device Name\">\n";
  html += "  </div>\n";
  html += "  <div class=\"form-group\">\n";
  html += "    <select id=\"deviceType\" class=\"form-select\">\n";
  html += "      <option value=\"relay\">Relay (On/Off)</option>\n";
  html += "      <option value=\"dimmer\">Dimmer (Intensity)</option>\n";
  html += "      <option value=\"fan\">Fan (Speed)</option>\n";
  html += "    </select>\n";
  html += "  </div>\n";
  html += "  <div class=\"form-group\">\n";
  html += "    <input type=\"number\" id=\"devicePin\" class=\"form-input\" placeholder=\"GPIO Pin (e.g., 2)\" min=\"0\" max=\"16\">\n";
  html += "  </div>\n";
  html += "  <button onclick=\"addDevice()\" class=\"add-btn\">Add Device</button>\n";
  html += "</div>\n";

  html += "<script>\n";
  html += "function fetchDevices() {\n";
  html += "  fetch('/devices')\n";
  html += "    .then(response => response.json())\n";
  html += "    .then(data => {\n";
  html += "      const devicesList = document.getElementById('devices-list');\n";
  html += "      devicesList.innerHTML = '';\n";
  html += "      data.forEach(device => {\n";
  html += "        let controlsHtml = '';\n";
  html += "        let statusClass = device.state ? 'status-on' : 'status-off';\n";
  html += "        if (device.type === 'relay') {\n";
  html += "          controlsHtml = `<button onclick=\"toggleDevice('${device.id}', ${!device.state})\" class=\"btn ${device.state ? 'on' : 'off'}\">${device.state ? 'ON' : 'OFF'}</button>`;\n";
  html += "        } else if (device.type === 'dimmer') {\n";
  html += "          controlsHtml = `\n";
  html += "            <div class=\"slider-container\">\n";
  html += "              <input type=\"range\" class=\"slider\" min=\"0\" max=\"100\" value=\"${device.intensity}\" onchange=\"controlDevice('${device.id}', 'intensity', this.value)\">\n";
  html += "              <span class=\"percentage\">${device.intensity}%</span>\n";
  html += "            </div>\n";
  html += "          `;\n";
  html += "        } else if (device.type === 'fan') {\n";
  html += "          controlsHtml = `\n";
  html += "            <div class=\"speed-controls\">\n";
  html += "              <button onclick=\"controlDevice('${device.id}', 'speed', 0)\" class=\"btn speed-btn ${device.speed === 0 ? 'on' : ''}\">Off</button>\n";
  html += "              <button onclick=\"controlDevice('${device.id}', 'speed', 1)\" class=\"btn speed-btn ${device.speed === 1 ? 'on' : ''}\">Low</button>\n";
  html += "              <button onclick=\"controlDevice('${device.id}', 'speed', 2)\" class=\"btn speed-btn ${device.speed === 2 ? 'on' : ''}\">Med</button>\n";
  html += "              <button onclick=\"controlDevice('${device.id}', 'speed', 3)\" class=\"btn speed-btn ${device.speed === 3 ? 'on' : ''}\">High</button>\n";
  html += "            </div>\n";
  html += "          `;\n";
  html += "        }\n";
  html += "        devicesList.innerHTML += `\n";
  html += "          <div class=\"device-card\">\n";
  html += "            <div class=\"device-header\">\n";
  html += "              <div>\n";
  html += "                <div class=\"device-name\">${device.name}</div>\n";
  html += "                <div class=\"device-type\">${device.type}</div>\n";
  html += "              </div>\n";
  html += "              <div style=\"display: flex; align-items: center;\">\n";
  html += "                <div class=\"status-indicator ${statusClass}\"></div>\n";
  html += "                <button onclick=\"deleteDevice('${device.id}')\" class=\"btn delete\" style=\"margin-left: 10px; padding: 8px 12px;\">×</button>\n";
  html += "              </div>\n";
  html += "            </div>\n";
  html += "            <div class=\"controls\">\n";
  html += "              ${controlsHtml}\n";
  html += "            </div>\n";
  html += "          </div>\n";
  html += "        `;\n";
  html += "      });\n";
  html += "    })\n";
  html += "    .catch(error => console.error('Error fetching devices:', error));\n";
  html += "}\n";

  html += "function addDevice() {\n";
  html += "  const name = document.getElementById('deviceName').value;\n";
  html += "  const type = document.getElementById('deviceType').value;\n";
  html += "  const pin = document.getElementById('devicePin').value;\n";
  html += "  fetch('/addDevice', {\n";
  html += "    method: 'POST',\n";
  html += "    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },\n";
  html += "    body: `name=${name}&type=${type}&pin=${pin}`\n";
  html += "  })\n";
  html += "    .then(response => response.text())\n";
  html += "    .then(() => {\n";
  html += "      document.getElementById('deviceName').value = '';\n";
  html += "      document.getElementById('devicePin').value = '';\n";
  html += "      fetchDevices();\n";
  html += "    })\n";
  html += "    .catch(error => console.error('Error adding device:', error));\n";
  html += "}\n";

  html += "function toggleDevice(id, state) {\n";
  html += "  fetch('/controlDevice', {\n";
  html += "    method: 'POST',\n";
  html += "    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },\n";
  html += "    body: `id=${id}&state=${state ? '1' : '0'}`\n";
  html += "  })\n";
  html += "    .then(response => response.text())\n";
  html += "    .then(() => fetchDevices())\n";
  html += "    .catch(error => console.error('Error toggling device:', error));\n";
  html += "}\n";

  html += "function controlDevice(id, controlType, value) {\n";
  html += "  let body = `id=${id}&${controlType}=${value}`;\n";
  html += "  fetch('/controlDevice', {\n";
  html += "    method: 'POST',\n";
  html += "    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },\n";
  html += "    body: body\n";
  html += "  })\n";
  html += "    .then(response => response.text())\n";
  html += "    .then(() => fetchDevices())\n";
  html += "    .catch(error => console.error('Error controlling device:', error));\n";
  html += "}\n";

  html += "function deleteDevice(id) {\n";
  html += "  if (confirm('Are you sure you want to delete this device?')) {\n";
  html += "    fetch('/deleteDevice', {\n";
  html += "      method: 'POST',\n";
  html += "      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },\n";
  html += "      body: `id=${id}`\n";
  html += "    })\n";
  html += "      .then(response => response.text())\n";
  html += "      .then(() => fetchDevices())\n";
  html += "      .catch(error => console.error('Error deleting device:', error));\n";
  html += "  }\n";
  html += "}\n";

  html += "// Use the current hostname for WebSocket connection\n";
  html += "const ws = new WebSocket(`ws://${window.location.hostname}:81/`);\n";
  html += "ws.onopen = () => { console.log('WebSocket Connected to ' + window.location.hostname); };\n";
  html += "ws.onmessage = (event) => {\n";
  html += "  const data = JSON.parse(event.data);\n";
  html += "  if (data.type === 'sensorData') {\n";
  html += "    document.getElementById('distanceCm').innerText = data.distanceCm.toFixed(2);\n";
  html += "    document.getElementById('distanceMm').innerText = data.distanceMm.toFixed(2);\n";
  html += "    document.getElementById('distanceInch').innerText = data.distanceInch.toFixed(2);\n";
  html += "    document.getElementById('distanceMeter').innerText = data.distanceMeter.toFixed(2);\n";
  html += "  }\n";
  html += "};\n";
  html += "ws.onclose = () => { console.log('WebSocket Disconnected'); };\n";
  html += "ws.onerror = (error) => { console.error('WebSocket Error:', error); };\n";

  html += "fetchDevices();\n";
  html += "setInterval(fetchDevices, 5000);\n";
  html += "</script>\n";
  html += "</div>\n";
  html += "</body>\n";
  html += "</html>\n";
  server.send(200, "text/html", html);
}

void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

void handleGetDevices() {
  DynamicJsonDocument doc(1024);
  JsonArray arr = doc.to<JsonArray>();

  for (int i = 0; i < deviceCount; i++) {
    JsonObject obj = arr.add<JsonObject>();
    obj["id"] = devices[i].id;
    obj["name"] = devices[i].name;
    obj["type"] = devices[i].type;
    obj["pin"] = devices[i].pin;
    obj["state"] = devices[i].state;
    obj["intensity"] = devices[i].intensity;
    obj["speed"] = devices[i].speed;
  }

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleAddDevice() {
  if (server.hasArg("name") && server.hasArg("type") && server.hasArg("pin")) {
    if (deviceCount < MAX_DEVICES) {
      devices[deviceCount].id = String(millis());
      devices[deviceCount].name = server.arg("name");
      devices[deviceCount].type = server.arg("type");
      devices[deviceCount].pin = server.arg("pin").toInt();
      devices[deviceCount].state = false;
      devices[deviceCount].intensity = 0;
      devices[deviceCount].speed = 0;

      // Initialize pin - RELAY কে HIGH দিয়ে OFF রাখা (Active LOW)
      pinMode(devices[deviceCount].pin, OUTPUT);
      digitalWrite(devices[deviceCount].pin, HIGH);

      deviceCount++;
      saveDevicesConfig();
      server.send(200, "text/plain", "Device added");
    } else {
      server.send(500, "text/plain", "Max devices reached");
    }
  } else {
    server.send(400, "text/plain", "Missing arguments");
  }
}

void handleUpdateDevice() {
  server.send(200, "text/plain", "Update not fully implemented yet");
}

void handleDeleteDevice() {
  if (server.hasArg("id")) {
    String idToDelete = server.arg("id");
    int foundIndex = -1;
    for (int i = 0; i < deviceCount; i++) {
      if (devices[i].id == idToDelete) {
        foundIndex = i;
        break;
      }
    }

    if (foundIndex != -1) {
      for (int i = foundIndex; i < deviceCount - 1; i++) {
        devices[i] = devices[i + 1];
      }
      deviceCount--;
      saveDevicesConfig();
      server.send(200, "text/plain", "Device deleted");
    } else {
      server.send(404, "text/plain", "Device not found");
    }
  } else {
    server.send(400, "text/plain", "Missing device ID");
  }
}

void handleControlDevice() {
  if (server.hasArg("id")) {
    String idToControl = server.arg("id");
    for (int i = 0; i < deviceCount; i++) {
      if (devices[i].id == idToControl) {
        if (server.hasArg("state")) {
          devices[i].state = server.arg("state").toInt();
          // **RELAY LOGIC উল্টা করা হয়েছে - Active LOW**
          // state = true মানে ON, তাই LOW দিতে হবে
          // state = false মানে OFF, তাই HIGH দিতে হবে
          digitalWrite(devices[i].pin, devices[i].state ? LOW : HIGH);
          Serial.printf("Device %s (Pin %d) set to %s (Pin State: %s)\n",
                        devices[i].name.c_str(),
                        devices[i].pin,
                        devices[i].state ? "ON" : "OFF",
                        devices[i].state ? "LOW" : "HIGH");
        }
        if (server.hasArg("intensity") && devices[i].type == "dimmer") {
          devices[i].intensity = server.arg("intensity").toInt();
          analogWrite(devices[i].pin, map(devices[i].intensity, 0, 100, 0, 1023));
          Serial.printf("Device %s (Pin %d) set to %d%% intensity\n", devices[i].name.c_str(), devices[i].pin, devices[i].intensity);
        }
        if (server.hasArg("speed") && devices[i].type == "fan") {
          devices[i].speed = server.arg("speed").toInt();
          Serial.printf("Device %s (Pin %d) set to speed %d\n", devices[i].name.c_str(), devices[i].pin, devices[i].speed);
        }
        saveDevicesConfig();
        server.send(200, "text/plain", "Device controlled");
        return;
      }
    }
    server.send(404, "text/plain", "Device not found");
  } else {
    server.send(400, "text/plain", "Missing device ID");
  }
}

#include <LittleFS.h>

void saveDevicesConfig() {
  DynamicJsonDocument doc(1024);
  JsonArray arr = doc.to<JsonArray>();

  for (int i = 0; i < deviceCount; i++) {
    JsonObject obj = arr.add<JsonObject>();
    obj["id"] = devices[i].id;
    obj["name"] = devices[i].name;
    obj["type"] = devices[i].type;
    obj["pin"] = devices[i].pin;
    obj["state"] = devices[i].state;
    obj["intensity"] = devices[i].intensity;
    obj["speed"] = devices[i].speed;
  }

  File configFile = LittleFS.open("/devices.json", "w");
  if (!configFile) {
    Serial.println("Failed to open config file for writing");
    return;
  }
  serializeJson(doc, configFile);
  configFile.close();
  Serial.println("Devices config saved.");
}

void loadDevicesConfig() {
  if (!LittleFS.begin()) {
    Serial.println("Failed to mount LittleFS");
    return;
  }

  File configFile = LittleFS.open("/devices.json", "r");
  if (!configFile) {
    Serial.println("Failed to open config file for reading, creating new one...");
    saveDevicesConfig();
    return;
  }

  DynamicJsonDocument doc(1024);
  DeserializationError error = deserializeJson(doc, configFile);
  if (error) {
    Serial.println("Failed to read file, using default configuration");
    configFile.close();
    return;
  }

  JsonArray arr = doc.as<JsonArray>();
  deviceCount = 0;
  for (JsonObject obj : arr) {
    if (deviceCount < MAX_DEVICES) {
      devices[deviceCount].id = obj["id"].as<String>();
      devices[deviceCount].name = obj["name"].as<String>();
      devices[deviceCount].type = obj["type"].as<String>();
      devices[deviceCount].pin = obj["pin"].as<int>();
      devices[deviceCount].state = obj["state"].as<bool>();
      devices[deviceCount].intensity = obj["intensity"].as<int>();
      devices[deviceCount].speed = obj["speed"].as<int>();
      deviceCount++;
    }
  }
  configFile.close();
  Serial.println("Devices config loaded.");
}

void setupDevicePins() {
  for (int i = 0; i < deviceCount; i++) {
    pinMode(devices[i].pin, OUTPUT);
    if (devices[i].type == "relay") {
      // **RELAY LOGIC উল্টা - Active LOW**
      // যদি state = true (ON) হয়, তাহলে LOW দিতে হবে
      // যদি state = false (OFF) হয়, তাহলে HIGH দিতে হবে
      digitalWrite(devices[i].pin, devices[i].state ? LOW : HIGH);
      Serial.printf("Setup: Device %s (Pin %d) initialized to %s (Pin: %s)\n",
                    devices[i].name.c_str(),
                    devices[i].pin,
                    devices[i].state ? "ON" : "OFF",
                    devices[i].state ? "LOW" : "HIGH");
    } else if (devices[i].type == "dimmer") {
      analogWrite(devices[i].pin, map(devices[i].intensity, 0, 100, 0, 1023));
    } else if (devices[i].type == "fan") {
      digitalWrite(devices[i].pin, LOW);
    }
  }
}

float measureDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH);
  float distanceCm = duration * 0.0343 / 2;

  if (distanceCm == 0 || distanceCm > 400) {
    return -1;
  }
  return distanceCm;
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;
    case WStype_CONNECTED:
      {
        IPAddress ip = webSocket.remoteIP(num);
        Serial.printf("[%u] Connected from %d.%d.%d.%d url: %s\n", num, ip[0], ip[1], ip[2], ip[3], payload);
        float distanceCm = measureDistanceCm();
        if (distanceCm > 0) {
          DynamicJsonDocument doc(256);
          doc["type"] = "sensorData";
          doc["distanceCm"] = distanceCm;
          doc["distanceMm"] = distanceCm * 10;
          doc["distanceInch"] = distanceCm / 2.54;
          doc["distanceMeter"] = distanceCm / 100;

          String jsonString;
          serializeJson(doc, jsonString);
          webSocket.sendTXT(num, jsonString);
        }
      }
      break;
    case WStype_TEXT:
      Serial.printf("[%u] Get Text: %s\n", num, payload);
      break;
    case WStype_BIN:
    case WStype_ERROR:
    case WStype_FRAGMENT_TEXT_START:
    case WStype_FRAGMENT_BIN_START:
    case WStype_FRAGMENT:
    case WStype_FRAGMENT_FIN:
      break;
  }
}