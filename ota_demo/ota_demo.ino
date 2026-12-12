#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>

#define FW_VERSION    "1.0.2"
#define AP_SSID       "ESP32-Setup"
#define RESET_PIN     0                      // hold BOOT 3s at power-on to wipe WiFi
#define CHECK_EVERY   (60UL * 1000UL)        // 1 min for demo

#define VERSION_URL   "https://raw.githubusercontent.com/Aditya10122002/ESP-DEMO-OTA/main/version.txt"
#define FIRMWARE_URL  "https://raw.githubusercontent.com/Aditya10122002/ESP-DEMO-OTA/main/firmware.bin"

Preferences prefs;
WebServer server(80);
DNSServer dns;
unsigned long lastCheck = 0;
unsigned long lastPrint = 0;

const char PAGE[] PROGMEM = R"(
<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<style>body{font-family:sans-serif;max-width:360px;margin:30px auto;padding:0 12px}
input,button{width:100%;padding:10px;margin:6px 0;box-sizing:border-box}</style></head>
<body><h3>WiFi Setup</h3>
<form method="POST" action="/save">
<input name="ssid" placeholder="SSID" required>
<input name="pass" type="password" placeholder="Password">
<button type="submit">Save &amp; Connect</button>
</form></body></html>
)";

void startPortal() {
  Serial.println("Starting setup portal...");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/save", HTTP_POST, []() {
    prefs.begin("wifi", false);
    prefs.putString("ssid", server.arg("ssid"));
    prefs.putString("pass", server.arg("pass"));
    prefs.end();
    server.send(200, "text/html", "<h3>Saved. Rebooting...</h3>");
    delay(1500);
    ESP.restart();
  });
  server.onNotFound([]() {
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();
  Serial.println("Connect to 'ESP32-Setup', open 192.168.4.1");
  while (true) { dns.processNextRequest(); server.handleClient(); delay(2); }
}

bool connectWiFi() {
  prefs.begin("wifi", true);
  String ssid = prefs.getString("ssid", "");
  String pass = prefs.getString("pass", "");
  prefs.end();
  if (ssid == "") return false;

  Serial.printf("Connecting to %s\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());
  unsigned long t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 15000) delay(250);
  return WiFi.status() == WL_CONNECTED;
}

bool isNewer(const String &remote, const char *local) {
  int r[3] = {0}, l[3] = {0};
  sscanf(remote.c_str(), "%d.%d.%d", &r[0], &r[1], &r[2]);
  sscanf(local, "%d.%d.%d", &l[0], &l[1], &l[2]);
  for (int i = 0; i < 3; i++) {
    if (r[i] > l[i]) return true;
    if (r[i] < l[i]) return false;
  }
  return false;
}

void checkOTA() {
  Serial.println("Checking for update...");
  String remote;
  {
    WiFiClientSecure c;
    c.setInsecure();  // demo only
    HTTPClient http;
    http.begin(c, VERSION_URL);
    int code = http.GET();
    if (code != 200) { Serial.printf("Version check failed: %d\n", code); http.end(); return; }
    remote = http.getString();
    remote.trim();
    http.end();
  }
  Serial.printf("Current: %s  Remote: %s\n", FW_VERSION, remote.c_str());
  if (!isNewer(remote, FW_VERSION)) { Serial.println("Up to date."); return; }

  Serial.println("Updating...");
  WiFiClientSecure c;
  c.setInsecure();
  httpUpdate.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  t_httpUpdate_return ret = httpUpdate.update(c, FIRMWARE_URL);
  if (ret == HTTP_UPDATE_FAILED)
    Serial.printf("OTA failed: %s\n", httpUpdate.getLastErrorString().c_str());
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.printf("\nFW v%s\n", FW_VERSION);

  pinMode(RESET_PIN, INPUT_PULLUP);
  unsigned long t = millis();
  while (digitalRead(RESET_PIN) == LOW) {
    if (millis() - t > 3000) {
      prefs.begin("wifi", false); prefs.clear(); prefs.end();
      Serial.println("WiFi creds wiped");
      break;
    }
  }

  if (!connectWiFi()) startPortal();
  Serial.println(WiFi.localIP());
  checkOTA();
  lastCheck = millis();
}

void loop() {
  // ---- your app code ----
  if (millis() - lastPrint > 500) {
    lastPrint = millis();
    Serial.println("OTA UPDATE DONE #######");
  }
  // -----------------------

  if (WiFi.status() == WL_CONNECTED && millis() - lastCheck > CHECK_EVERY) {
    lastCheck = millis();
    checkOTA();
  }
}