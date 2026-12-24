#include "Net.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "App.h"
#include "Effects.h"
#include "Mqtt.h"
#include "Quotes.h"
#include "Settings.h"
#include "WebPage.h"
#include "Weather.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

namespace net {
namespace {

constexpr char SETUP_SSID[] = "SLR2016-Setup";
constexpr uint32_t CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t RETRY_MS = 60000;

enum class State { Connecting, Online, Setup };

WebServer server(80);
DNSServer dns;
State state = State::Connecting;
uint32_t stateMs = 0;
bool apUp = false;
bool mdnsUp = false;
char key[9] = "";
uint32_t restartAtMs = 0;

void enter(State s) {
  state = s;
  stateMs = millis();
}

void connect() {
  // Scan every channel and take the strongest access point. The default takes the first one it
  // finds, starting at channel 1, which may be a far one.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.ssid, settings.pass);
  WiFi.setSleep(false);
  enter(State::Connecting);
  Serial.printf("WiFi: connecting to \"%s\"\n", settings.ssid);
}

void startAp() {
  if (apUp) return;
  WiFi.mode(settings.ssid[0] ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(SETUP_SSID, key);
  dns.start(53, "*", WiFi.softAPIP());
  apUp = true;
  enter(State::Setup);
  Serial.printf("WiFi: setup network \"%s\", key %s, http://%s\n", SETUP_SSID, key,
                WiFi.softAPIP().toString().c_str());
}

void stopAp() {
  if (!apUp) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apUp = false;
}

void onOnline() {
  enter(State::Online);
  stopAp();
  Serial.printf("WiFi: online, http://%s/ (%s.local)\n", WiFi.localIP().toString().c_str(),
                settings.host);
  configTzTime(settings.tz, "pool.ntp.org", "time.google.com");
  if (!mdnsUp && MDNS.begin(settings.host)) {
    MDNS.addService("http", "tcp", 80);
    mdnsUp = true;
  }
  weather::refresh();
  app::notify(WiFi.localIP().toString().c_str(), 5);
}

// ---- Roaming -------------------------------------------------------------
// The ESP32 stays on the access point it joined, even when it walks away or a near one comes back
// after a restart. So all channels are scanned 20 s after each connection and after 15 s below
// -65 dBm (at most every 5 minutes); an access point of the same network at least 8 dB stronger
// -> move to it. Nothing to win on a strong link (-45 dBm or better). Same as in Phosphor.

uint32_t connectedAt = 0;
uint32_t weakSince = 0;
uint32_t lastScan = 0;
bool firstLook = false;
bool roamScanning = false;
uint16_t apChanges = 0;
char roamNote[48] = "";

void roamNoteSet(const char* s) {
  strlcpy(roamNote, s, sizeof(roamNote));
  Serial.printf("WiFi: %s\n", s);
}

void roam() {
  const uint32_t now = millis();
  if (WiFi.status() != WL_CONNECTED) {
    connectedAt = 0;
    weakSince = 0;
    return;
  }
  if (!connectedAt) {
    connectedAt = now;
    firstLook = true;
  }
  if (roamScanning) {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    roamScanning = false;
    if (n < 0) return;
    const int cur = WiFi.RSSI();
    const String curB = WiFi.BSSIDstr();
    int best = -1;
    for (int i = 0; i < n; i++)
      if (WiFi.SSID(i) == settings.ssid && WiFi.BSSIDstr(i) != curB &&
          (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)))
        best = i;
    char t[48];
    if (best >= 0 && WiFi.RSSI(best) >= cur + 8) {
      uint8_t bssid[6];
      memcpy(bssid, WiFi.BSSID(best), 6);
      const int ch = WiFi.channel(best);
      snprintf(t, sizeof(t), "%d dBm -> %d dBm on ch %d", cur, (int)WiFi.RSSI(best), ch);
      roamNoteSet(t);
      WiFi.scanDelete();
      apChanges++;
      WiFi.begin(settings.ssid, settings.pass, ch, bssid);
    } else {
      snprintf(t, sizeof(t), "%d dBm, nothing better", cur);
      roamNoteSet(t);
      WiFi.scanDelete();
    }
    return;
  }
  const int rssi = WiFi.RSSI();
  if (rssi == 0 || rssi >= -45) {
    weakSince = 0;
    firstLook = false;
    return;
  }
  bool look = false;
  if (firstLook && now - connectedAt > 20000) {
    firstLook = false;
    look = true;
  }
  if (rssi < -65) {
    if (!weakSince) weakSince = now;
    if (now - weakSince > 15000 && (!lastScan || now - lastScan > 300000)) look = true;
  } else {
    weakSince = 0;
  }
  if (look) {
    lastScan = now;
    roamScanning = WiFi.scanNetworks(true, false, false, 120) == WIFI_SCAN_RUNNING;
  }
}

// ---- Web handlers ------------------------------------------------------

void copyArg(const char* name, char* dst, size_t size) {
  if (server.hasArg(name)) strlcpy(dst, server.arg(name).c_str(), size);
}

void sendJson(JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleStatus() {
  JsonDocument doc;
  doc["version"] = FW_VERSION;
  doc["mode"] = static_cast<uint8_t>(settings.mode);
  doc["on"] = settings.on;
  doc["bright"] = settings.bright;
  doc["flap"] = settings.flap;
  doc["german"] = settings.german;
  doc["text"] = settings.text;
  doc["ticker"] = settings.ticker;
  doc["tickerMs"] = settings.tickerMs;
  doc["place"] = settings.place;
  doc["lat"] = settings.lat;
  doc["lon"] = settings.lon;
  doc["tz"] = settings.tz;
  doc["host"] = settings.host;
  doc["ssid"] = settings.ssid;
  doc["online"] = online();
  doc["ip"] = address();
  doc["rssi"] = online() ? WiFi.RSSI() : 0;
  doc["channel"] = online() ? WiFi.channel() : 0;
  doc["bssid"] = online() ? WiFi.BSSIDstr() : "";
  doc["apChanges"] = apChanges;
  doc["roam"] = roamNote;
  doc["uptime"] = millis() / 1000;
  doc["effects"] = settings.effects;
  doc["clockSec"] = settings.clockSec;
  doc["effectSec"] = settings.effectSec;
  doc["effectNow"] = app::effectNow();
  doc["decrypt"] = settings.decrypt;
  doc["quoteSrc"] = settings.quoteSrc;
  doc["ownQuotes"] = settings.ownQuotes;
  doc["quotes"] = quotes::status();
  JsonArray names = doc["effectNames"].to<JsonArray>();
  for (uint8_t i = 0; i < effects::COUNT; i++) names.add(effects::name(i));
  doc["mqttHost"] = settings.mqttHost;
  doc["mqttPort"] = settings.mqttPort;
  doc["mqttUser"] = settings.mqttUser;
  doc["mqttPassSet"] = settings.mqttPass[0] != 0;
  doc["mqtt"] = mqtt::status();
  doc["screen"] = app::screenText();
  const weather::Data w = weather::get();
  if (w.valid) {
    doc["temp"] = w.temp;
    doc["weather"] = weather::describe(w.code, settings.german);
  }
  sendJson(doc);
}

void handleSettings() {
  const String oldPlace = settings.place;
  const String oldTz = settings.tz;
  if (server.hasArg("mode")) settings.mode = static_cast<Mode>(constrain(server.arg("mode").toInt(), 0, 2));
  if (server.hasArg("bright")) {
    settings.bright = constrain(server.arg("bright").toInt(), 0, 100);
    settings.on = true;
  }
  if (server.hasArg("on")) settings.on = server.arg("on") == "1";
  if (server.hasArg("flap")) settings.flap = server.arg("flap") == "1";
  if (server.hasArg("german")) settings.german = server.arg("german") == "1";
  if (server.hasArg("tickerMs")) settings.tickerMs = constrain(server.arg("tickerMs").toInt(), 30, 2000);
  if (server.hasArg("effects")) settings.effects = server.arg("effects").toInt() & ((1 << effects::COUNT) - 1);
  if (server.hasArg("decrypt")) settings.decrypt = server.arg("decrypt") == "1";
  if (server.hasArg("quoteSrc")) settings.quoteSrc = server.arg("quoteSrc").toInt() & ((1 << quotes::SOURCES) - 1);
  copyArg("ownQuotes", settings.ownQuotes, sizeof(settings.ownQuotes));
  if (server.hasArg("clockSec")) settings.clockSec = constrain(server.arg("clockSec").toInt(), 5, 3600);
  if (server.hasArg("effectSec")) settings.effectSec = constrain(server.arg("effectSec").toInt(), 5, 600);
  if (server.hasArg("lat")) settings.lat = server.arg("lat").toFloat();
  if (server.hasArg("lon")) settings.lon = server.arg("lon").toFloat();
  copyArg("text", settings.text, sizeof(settings.text));
  copyArg("ticker", settings.ticker, sizeof(settings.ticker));
  copyArg("place", settings.place, sizeof(settings.place));
  copyArg("tz", settings.tz, sizeof(settings.tz));
  settings.save();
  if (oldTz != settings.tz) configTzTime(settings.tz, "pool.ntp.org", "time.google.com");
  if (oldPlace != settings.place || server.hasArg("lat")) weather::refresh();
  app::applySettings();
  if (server.hasArg("showEffect")) app::showEffect(server.arg("showEffect").toInt());
  handleStatus();
}

void handleNotify() {
  if (!server.hasArg("text")) { server.send(400, "text/plain", "text missing"); return; }
  const int seconds = server.hasArg("s") ? constrain(server.arg("s").toInt(), 1, 3600) : 10;
  app::notify(server.arg("text").c_str(), seconds);
  server.send(200, "text/plain", "ok");
}

void handleScan() {
  if (roamScanning) {   // one scan at a time
    while (WiFi.scanComplete() == WIFI_SCAN_RUNNING) delay(10);
    roamScanning = false;
  }
  const int n = WiFi.scanNetworks();
  JsonDocument doc;
  JsonArray list = doc.to<JsonArray>();
  for (int i = 0; i < n && list.size() < 20; i++) {
    const String name = WiFi.SSID(i);
    if (name.isEmpty()) continue;
    bool dup = false;
    for (JsonVariant v : list) dup |= name == v["ssid"].as<const char*>();
    if (dup) continue;
    JsonObject o = list.add<JsonObject>();
    o["ssid"] = name;
    o["rssi"] = WiFi.RSSI(i);
    o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  sendJson(doc);
}

void handleWifi() {
  copyArg("ssid", settings.ssid, sizeof(settings.ssid));
  copyArg("pass", settings.pass, sizeof(settings.pass));
  copyArg("host", settings.host, sizeof(settings.host));
  settings.save();
  server.send(200, "text/plain", "Saved, restarting");
  restartAtMs = millis() + 1000;
}

// MQTT broker; an empty password field keeps the stored one unless "clearPass" is sent
void handleMqtt() {
  copyArg("mqttHost", settings.mqttHost, sizeof(settings.mqttHost));
  if (server.hasArg("mqttPort")) settings.mqttPort = constrain(server.arg("mqttPort").toInt(), 1, 65535);
  copyArg("mqttUser", settings.mqttUser, sizeof(settings.mqttUser));
  if (server.arg("mqttPass").length()) copyArg("mqttPass", settings.mqttPass, sizeof(settings.mqttPass));
  if (server.hasArg("clearPass")) settings.mqttPass[0] = 0;
  settings.save();
  mqtt::configure();
  handleStatus();
}

void handleUpdateDone() {
  const bool ok = !Update.hasError();
  server.send(ok ? 200 : 500, "text/plain", ok ? "Update OK, restarting" : Update.errorString());
  if (ok) restartAtMs = millis() + 1000;
}

void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    Serial.printf("update: %s\n", up.filename.c_str());
    app::notify("Update ...", 120);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (!Update.end(true)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
  }
}

void handleNotFound() {
  if (apUp) {   // captive portal: every page leads to the setup page
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "not found");
}

}  // namespace

void begin() {
  snprintf(key, sizeof(key), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  WiFi.persistent(false);
  WiFi.setHostname(settings.host);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);   // modem sleep delays every request by up to a beacon interval

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", WEB_PAGE); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.on("/api/notify", HTTP_ANY, handleNotify);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/mqtt", HTTP_POST, handleMqtt);
  server.on("/api/restart", HTTP_POST, [] {
    server.send(200, "text/plain", "restarting");
    restartAtMs = millis() + 500;
  });
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound(handleNotFound);
  server.begin();

  if (settings.ssid[0]) connect();
  else startAp();
}

void loop() {
  if (apUp) dns.processNextRequest();
  server.handleClient();

  const bool up = WiFi.status() == WL_CONNECTED;
  switch (state) {
    case State::Connecting:
      if (up) onOnline();
      else if (millis() - stateMs > CONNECT_TIMEOUT_MS) startAp();
      break;
    case State::Setup:
      if (up) onOnline();
      else if (settings.ssid[0] && millis() - stateMs > RETRY_MS) {
        stateMs = millis();
        WiFi.begin(settings.ssid, settings.pass);   // keep trying next to the setup network
      }
      break;
    case State::Online:
      // the core reconnects by itself after a drop
      roam();
      break;
  }

  if (restartAtMs && (int32_t)(millis() - restartAtMs) >= 0) ESP.restart();
}

bool online() { return WiFi.status() == WL_CONNECTED; }
bool inSetup() { return apUp; }
const char* setupSsid() { return SETUP_SSID; }
const char* setupKey() { return key; }
String address() { return online() ? WiFi.localIP().toString() : String(); }

}  // namespace net
