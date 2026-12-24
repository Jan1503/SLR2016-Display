// Current weather, the next 16 hours and a 3-day forecast from open-meteo.com (no key needed),
// fetched in its own task every 15 minutes.
#pragma once
#include <Arduino.h>

namespace weather {

struct Day {
  int8_t tMin, tMax;
  uint8_t rainPct;    // precipitation probability
  uint8_t code;       // WMO weather code
};

struct Data {
  bool valid = false;
  uint32_t fetchedMs = 0;
  float temp = 0;
  uint8_t humidity = 0;
  uint16_t windKmh = 0;
  uint8_t code = 0;
  Day days[3] = {};
  static constexpr uint8_t HOURS = 16;
  uint8_t firstHour = 0;           // local hour of hourT[0]
  int8_t hourT[HOURS] = {};        // temperature, rounded
  uint8_t hourRain[HOURS] = {};    // precipitation probability
};

void begin();
void refresh();          // fetch soon, e.g. after the place changed
Data get();              // a copy, safe from any task

// Short description of a WMO code, at most 10 characters
const char* describe(uint8_t code, bool german);

}  // namespace weather
