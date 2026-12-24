// Settings that survive a restart, kept in NVS.
#pragma once
#include <Arduino.h>

enum class Mode : uint8_t { Clock = 0, Text = 1, Ticker = 2 };

struct Settings {
  // WiFi
  char ssid[33] = "";
  char pass[65] = "";
  char host[32] = "slr2016";
  // Clock and weather
  char tz[64] = "CET-1CEST,M3.5.0,M10.5.0/3";   // POSIX TZ, default: Germany
  char place[33] = "";                          // empty: no weather
  float lat = 0, lon = 0;
  bool german = true;                           // language on the glass
  // Display
  Mode mode = Mode::Clock;
  bool on = true;                               // off: dark, brightness kept
  uint8_t bright = 100;
  bool flap = true;
  bool decrypt = false;                         // with flap on: random characters instead of flaps
  char text[8 * 17] = "";                       // up to 8 lines, separated by '\n'
  char ticker[241] = "";
  uint16_t tickerMs = 150;
  uint16_t msgSec = 15;                         // messages from Home Assistant
  // Effects that take turns with the weather below the clock (bit n: effects::Id n; 0: weather only)
  uint8_t effects = 0xFF;
  uint16_t clockSec = 40;                       // the weather this long ...
  uint16_t effectSec = 20;                      // ... then one effect this long
  uint8_t quoteSrc = 0x07;                      // bit n: quotes::Source n
  char ownQuotes[480] = "";                     // the user's own sayings, one per line
  // MQTT (empty host: off)
  char mqttHost[65] = "";
  uint16_t mqttPort = 1883;
  char mqttUser[65] = "";
  char mqttPass[65] = "";

  void load();
  void save() const;
};

extern Settings settings;
