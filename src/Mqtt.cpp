#include "Mqtt.h"

#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "App.h"
#include "Settings.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

namespace mqtt {
namespace {

constexpr char DISCOVERY[] = "homeassistant";
constexpr uint32_t RETRY_MS = 15000;
constexpr uint32_t STATE_CHECK_MS = 300;
constexpr uint32_t RSSI_MS = 60000;
constexpr size_t STATE_SIZE = 1400;

struct Command {            // from the task to the main loop
  char name[24];            // <base>/<name>/set
  char payload[264];
};
struct State {              // from the main loop to the task
  char json[STATE_SIZE];
};

QueueHandle_t commands = nullptr;
QueueHandle_t states = nullptr;

// broker settings, copied for the task
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct Config {
  char host[65];
  uint16_t port;
  char user[65];
  char pass[65];
} cfg;
volatile uint32_t wantGen = 1;
volatile bool connectedNow = false;
volatile bool resendState = false;   // task -> main loop: send the state again
volatile bool announceNow = false;   // Home Assistant came back: send the entities again
char statusText[48] = "off";

char node[24];              // slr2016_xxxxxx: client id and HA device id
char base[24];              // slr2016/xxxxxx
char topicAvail[40];
char topicState[40];
char topicHa[32];

void setStatus(const char* s) {
  portENTER_CRITICAL(&mux);
  strlcpy(statusText, s, sizeof(statusText));
  portEXIT_CRITICAL(&mux);
}

String topic(const char* name, const char* suffix = "/set") {
  return String(base) + "/" + name + suffix;
}

// ---- Task side ---------------------------------------------------------

void onMessage(char* t, byte* payload, unsigned int len) {
  if (!strcmp(t, topicHa)) {   // Home Assistant restarted: tell it about us again
    if (len == 6 && !memcmp(payload, "online", 6)) announceNow = true;
    return;
  }
  const size_t bl = strlen(base);
  if (strncmp(t, base, bl) || t[bl] != '/') return;
  const char* name = t + bl + 1;
  const char* end = strstr(name, "/set");
  if (!end || end[4]) return;
  Command c{};
  memcpy(c.name, name, min<size_t>(end - name, sizeof(c.name) - 1));
  memcpy(c.payload, payload, min<size_t>(len, sizeof(c.payload) - 1));
  xQueueSend(commands, &c, 0);
}

void addCommon(JsonDocument& d, const char* key, const char* name) {
  d["unique_id"] = String(node) + "_" + key;
  d["name"] = name;
  d["availability_topic"] = topicAvail;
  d["state_topic"] = topicState;
  JsonObject dev = d["device"].to<JsonObject>();
  dev["identifiers"].add(node);
  dev["name"] = "SLR2016-Display";
  dev["manufacturer"] = "DIY";
  dev["model"] = "32 x SLR2016, ESP32-S3";
  dev["sw_version"] = FW_VERSION;
  dev["configuration_url"] = "http://" + WiFi.localIP().toString() + "/";
}

void announce(PubSubClient& client, const char* component, const char* key, JsonDocument& d) {
  char t[96];
  snprintf(t, sizeof(t), "%s/%s/%s/%s/config", DISCOVERY, component, node, key);
  String out;
  serializeJson(d, out);
  if (!client.publish(t, out.c_str(), true)) Serial.printf("MQTT: discovery %s too long\n", key);
}

void textEntity(PubSubClient& client, const char* key, const char* name, const char* icon, int max) {
  JsonDocument d;
  addCommon(d, key, name);
  d["command_topic"] = topic(key);
  d["value_template"] = String("{{ value_json.") + key + " }}";
  d["max"] = max;
  d["icon"] = icon;
  announce(client, "text", key, d);
}

void switchEntity(PubSubClient& client, const char* key, const char* name, const char* icon) {
  JsonDocument d;
  addCommon(d, key, name);
  d["command_topic"] = topic(key);
  d["value_template"] = String("{{ value_json.") + key + " }}";
  d["icon"] = icon;
  d["entity_category"] = "config";
  announce(client, "switch", key, d);
}

void numberEntity(PubSubClient& client, const char* key, const char* name, const char* unit,
                  int min, int max, int step) {
  JsonDocument d;
  addCommon(d, key, name);
  d["command_topic"] = topic(key);
  d["value_template"] = String("{{ value_json.") + key + " }}";
  d["min"] = min;
  d["max"] = max;
  d["step"] = step;
  d["unit_of_measurement"] = unit;
  d["mode"] = "box";
  d["entity_category"] = "config";
  announce(client, "number", key, d);
}

void announceAll(PubSubClient& client) {
  {
    JsonDocument d;
    addCommon(d, "display", "Display");
    d["schema"] = "json";
    d["command_topic"] = topic("light");
    d["brightness"] = true;
    d["brightness_scale"] = 100;
    d["supported_color_modes"].add("brightness");
    d["icon"] = "mdi:dots-grid";
    announce(client, "light", "display", d);
  }
  {
    JsonDocument d;
    addCommon(d, "mode", "Mode");
    d["command_topic"] = topic("mode");
    d["value_template"] = "{{ value_json.mode }}";
    JsonArray o = d["options"].to<JsonArray>();
    o.add("Clock");
    o.add("Text");
    o.add("Ticker");
    d["icon"] = "mdi:view-dashboard-outline";
    announce(client, "select", "mode", d);
  }
  textEntity(client, "text", "Text", "mdi:text-box-outline", 255);
  textEntity(client, "ticker", "Ticker", "mdi:text-recognition", 240);
  textEntity(client, "message", "Message", "mdi:message-text-outline", 255);
  switchEntity(client, "flap", "Split-flap", "mdi:animation-outline");
  switchEntity(client, "german", "German", "mdi:translate");
  numberEntity(client, "ticker_ms", "Ticker step", "ms", 30, 2000, 10);
  numberEntity(client, "message_s", "Message duration", "s", 1, 3600, 1);
  {
    JsonDocument d;
    addCommon(d, "restart", "Restart");
    d.remove("state_topic");
    d["command_topic"] = topic("restart");
    d["device_class"] = "restart";
    d["entity_category"] = "config";
    announce(client, "button", "restart", d);
  }
  {
    JsonDocument d;
    addCommon(d, "rssi", "WiFi signal");
    d["value_template"] = "{{ value_json.rssi }}";
    d["device_class"] = "signal_strength";
    d["unit_of_measurement"] = "dBm";
    d["state_class"] = "measurement";
    d["entity_category"] = "diagnostic";
    announce(client, "sensor", "rssi", d);
  }
  {
    JsonDocument d;
    addCommon(d, "ip", "IP address");
    d["value_template"] = "{{ value_json.ip }}";
    d["icon"] = "mdi:ip-network";
    d["entity_category"] = "diagnostic";
    announce(client, "sensor", "ip", d);
  }
}

const char* explain(int rc) {
  switch (rc) {
    case MQTT_CONNECTION_TIMEOUT: return "no answer from the broker";
    case MQTT_CONNECT_FAILED: return "broker not reachable";
    case MQTT_CONNECT_BAD_PROTOCOL: return "protocol not supported";
    case MQTT_CONNECT_BAD_CLIENT_ID: return "client id refused";
    case MQTT_CONNECT_UNAVAILABLE: return "broker unavailable";
    case MQTT_CONNECT_BAD_CREDENTIALS:
    case MQTT_CONNECT_UNAUTHORIZED: return "wrong user or password";
    default: return "failed";
  }
}

void task(void*) {
  WiFiClient net;
  PubSubClient client(net);
  client.setBufferSize(STATE_SIZE + 128);
  client.setCallback(onMessage);
  client.setKeepAlive(30);
  client.setSocketTimeout(5);
  uint32_t haveGen = 0;
  uint32_t lastTry = 0;
  bool tryNow = true;
  for (;;) {
    if (haveGen != wantGen) {
      if (client.connected()) {
        client.publish(topicAvail, "offline", true);
        client.disconnect();
      }
      connectedNow = false;
      portENTER_CRITICAL(&mux);
      haveGen = wantGen;
      portEXIT_CRITICAL(&mux);
      tryNow = true;
    }
    if (!cfg.host[0]) {
      setStatus("off");
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!WiFi.isConnected()) {
      connectedNow = false;
      setStatus("waiting for WiFi");
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!client.connected()) {
      if (connectedNow) {
        connectedNow = false;
        Serial.println("MQTT: connection lost");
      }
      if (!tryNow && millis() - lastTry < RETRY_MS) {
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      tryNow = false;
      lastTry = millis();
      setStatus("connecting");
      client.setServer(cfg.host, cfg.port);
      const bool ok = client.connect(node, cfg.user[0] ? cfg.user : nullptr,
                                     cfg.user[0] ? cfg.pass : nullptr, topicAvail, 0, true, "offline");
      if (!ok) {
        char s[48];
        snprintf(s, sizeof(s), "%s (%d), retrying", explain(client.state()), client.state());
        setStatus(s);
        Serial.printf("MQTT: %s:%u %s\n", cfg.host, cfg.port, s);
        continue;
      }
      client.subscribe((String(base) + "/+/set").c_str());
      client.subscribe(topicHa);
      client.publish(topicAvail, "online", true);
      announceAll(client);
      connectedNow = true;
      resendState = true;
      char s[sizeof(statusText)];
      snprintf(s, sizeof(s), "connected to %.30s", cfg.host);
      setStatus(s);
      Serial.printf("MQTT: %s, topics %s/...\n", s, base);
    }
    client.loop();
    if (announceNow) {   // after Home Assistant came back: entities from here, state from the main loop
      announceNow = false;
      announceAll(client);
      resendState = true;
    }
    State st;
    while (xQueueReceive(states, &st, 0) == pdTRUE) client.publish(topicState, st.json, true);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// ---- Main loop side ----------------------------------------------------

bool isOn(const char* p) { return !strcasecmp(p, "ON") || !strcmp(p, "1") || !strcasecmp(p, "true"); }

uint32_t restartAt = 0;

// Returns true when a setting changed.
bool apply(const Command& c) {
  const char* p = c.payload;
  const String name = c.name;
  if (name == "light") {
    JsonDocument d;
    if (deserializeJson(d, p)) return false;
    if (d["state"].is<const char*>()) settings.on = isOn(d["state"]);
    if (d["brightness"].is<int>()) {
      settings.bright = constrain(d["brightness"].as<int>(), 1, 100);
      settings.on = true;
    }
    return true;
  }
  if (name == "mode") {
    if (!strcasecmp(p, "Clock") || !strcmp(p, "0")) settings.mode = Mode::Clock;
    else if (!strcasecmp(p, "Text") || !strcmp(p, "1")) settings.mode = Mode::Text;
    else if (!strcasecmp(p, "Ticker") || !strcmp(p, "2")) settings.mode = Mode::Ticker;
    else return false;
    return true;
  }
  if (name == "flap") { settings.flap = isOn(p); return true; }
  if (name == "german") { settings.german = isOn(p); return true; }
  if (name == "text") {   // lines separated by '|', the HA text entity has only one
    strlcpy(settings.text, p, sizeof(settings.text));
    for (char* q = settings.text; *q; q++)
      if (*q == '|') *q = '\n';
    return true;
  }
  if (name == "ticker") { strlcpy(settings.ticker, p, sizeof(settings.ticker)); return true; }
  if (name == "ticker_ms") { settings.tickerMs = constrain((int)atof(p), 30, 2000); return true; }
  if (name == "message_s") { settings.msgSec = constrain((int)atof(p), 1, 3600); return true; }
  if (name == "message") {   // plain text, or {"text": "...", "seconds": 30}
    if (p[0] == '{') {
      JsonDocument d;
      if (deserializeJson(d, p)) return false;
      app::notify(d["text"] | "", constrain(d["seconds"] | (int)settings.msgSec, 0, 3600));
    } else {
      app::notify(p, p[0] ? settings.msgSec : 0);
    }
    return false;
  }
  if (name == "restart") {
    restartAt = millis() + 500;
    return false;
  }
  return false;
}

void buildState(char* out, size_t size, int rssi) {
  JsonDocument d;
  d["state"] = settings.on && settings.bright ? "ON" : "OFF";
  d["brightness"] = settings.bright;
  static const char* const MODES[] = {"Clock", "Text", "Ticker"};
  d["mode"] = MODES[static_cast<uint8_t>(settings.mode)];
  d["flap"] = settings.flap ? "ON" : "OFF";
  d["german"] = settings.german ? "ON" : "OFF";
  String text = settings.text;
  text.replace('\n', '|');
  d["text"] = text;
  d["ticker"] = settings.ticker;
  d["message"] = app::messageText();
  d["ticker_ms"] = settings.tickerMs;
  d["message_s"] = settings.msgSec;
  d["rssi"] = rssi;
  d["ip"] = WiFi.localIP().toString();
  if (measureJson(d) >= size) d["message"] = "";   // never send a cut JSON
  serializeJson(d, out, size);
}

}  // namespace

void begin() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(node, sizeof(node), "slr2016_%02x%02x%02x", mac[3], mac[4], mac[5]);
  snprintf(base, sizeof(base), "slr2016/%02x%02x%02x", mac[3], mac[4], mac[5]);
  snprintf(topicAvail, sizeof(topicAvail), "%s/status", base);
  snprintf(topicState, sizeof(topicState), "%s/state", base);
  snprintf(topicHa, sizeof(topicHa), "%s/status", DISCOVERY);
  commands = xQueueCreate(8, sizeof(Command));
  states = xQueueCreate(2, sizeof(State));
  configure();
  xTaskCreatePinnedToCore(task, "mqtt", 8192, nullptr, 1, nullptr, 0);
}

void configure() {
  portENTER_CRITICAL(&mux);
  strlcpy(cfg.host, settings.mqttHost, sizeof(cfg.host));
  cfg.port = settings.mqttPort;
  strlcpy(cfg.user, settings.mqttUser, sizeof(cfg.user));
  strlcpy(cfg.pass, settings.mqttPass, sizeof(cfg.pass));
  wantGen = wantGen + 1;
  portEXIT_CRITICAL(&mux);
}

const char* status() {
  static char copy[sizeof(statusText)];
  portENTER_CRITICAL(&mux);
  strlcpy(copy, statusText, sizeof(copy));
  portEXIT_CRITICAL(&mux);
  return copy;
}

void loop() {
  if (!commands) return;
  Command c;
  bool changed = false;
  while (xQueueReceive(commands, &c, 0) == pdTRUE) changed |= apply(c);
  if (changed) {
    settings.save();
    app::applySettings();
  }
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) ESP.restart();

  // send the state when it changed (the web UI changes it too), retained
  static uint32_t nextCheck = 0;
  static uint32_t nextRssi = 0;
  static int rssi = 0;
  static State last{};
  static State now;
  if (!connectedNow) {
    last.json[0] = 0;   // send everything again after a reconnect
    return;
  }
  if ((int32_t)(millis() - nextCheck) < 0) return;
  nextCheck = millis() + STATE_CHECK_MS;
  if ((int32_t)(millis() - nextRssi) >= 0) {
    nextRssi = millis() + RSSI_MS;
    rssi = WiFi.RSSI();
  }
  buildState(now.json, sizeof(now.json), rssi);
  if (resendState) {
    resendState = false;
    last.json[0] = 0;
  }
  if (!strcmp(now.json, last.json)) return;
  if (xQueueSend(states, &now, 0) == pdTRUE) memcpy(&last, &now, sizeof(last));
}

}  // namespace mqtt
