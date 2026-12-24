#include "Weather.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "Settings.h"

namespace weather {
namespace {

constexpr uint32_t PERIOD_MS = 15 * 60 * 1000;
constexpr uint32_t RETRY_MS = 60 * 1000;

portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Data data;
volatile bool refreshNow = true;

bool fetch() {
  if (!settings.place[0] || WiFi.status() != WL_CONNECTED) return false;
  char url[448];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
           "&hourly=temperature_2m,precipitation_probability&forecast_hours=16"
           "&timezone=auto&forecast_days=3",
           settings.lat, settings.lon);
  HTTPClient http;
  http.setTimeout(8000);
  http.useHTTP10(true);   // no chunked transfer: getStream() then carries plain JSON
  if (!http.begin(url)) return false;
  const int status = http.GET();
  if (status != 200) {
    Serial.printf("weather: HTTP %d\n", status);
    http.end();
    return false;
  }
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    Serial.printf("weather: %s\n", err.c_str());
    return false;
  }
  Data d;
  JsonObject cur = doc["current"];
  d.temp = cur["temperature_2m"] | 0.0f;
  d.humidity = cur["relative_humidity_2m"] | 0;
  d.windKmh = lroundf(cur["wind_speed_10m"] | 0.0f);
  d.code = cur["weather_code"] | 0;
  JsonObject daily = doc["daily"];
  for (int i = 0; i < 3; i++) {
    d.days[i].tMin = lroundf(daily["temperature_2m_min"][i] | 0.0f);
    d.days[i].tMax = lroundf(daily["temperature_2m_max"][i] | 0.0f);
    d.days[i].rainPct = daily["precipitation_probability_max"][i] | 0;
    d.days[i].code = daily["weather_code"][i] | 0;
  }
  JsonObject hourly = doc["hourly"];
  const char* first = hourly["time"][0] | "";   // 2026-12-24T22:00
  d.firstHour = strlen(first) >= 13 ? atoi(first + 11) : 0;
  for (int i = 0; i < Data::HOURS; i++) {
    d.hourT[i] = lroundf(hourly["temperature_2m"][i] | 0.0f);
    d.hourRain[i] = hourly["precipitation_probability"][i] | 0;
  }
  d.valid = true;
  d.fetchedMs = millis();
  portENTER_CRITICAL(&lock);
  data = d;
  portEXIT_CRITICAL(&lock);
  Serial.printf("weather: %.1f C, code %u\n", d.temp, d.code);
  return true;
}

void task(void*) {
  uint32_t next = 0;
  for (;;) {
    if (refreshNow || (int32_t)(millis() - next) >= 0) {
      refreshNow = false;
      next = millis() + (fetch() ? PERIOD_MS : RETRY_MS);
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

}  // namespace

void begin() { xTaskCreatePinnedToCore(task, "weather", 8192, nullptr, 1, nullptr, 0); }

void refresh() {
  portENTER_CRITICAL(&lock);
  data.valid = false;
  portEXIT_CRITICAL(&lock);
  refreshNow = true;
}

Data get() {
  portENTER_CRITICAL(&lock);
  Data d = data;
  portEXIT_CRITICAL(&lock);
  return d;
}

const char* describe(uint8_t code, bool german) {
  struct Entry { uint8_t upTo; const char* de; const char* en; };
  static const Entry table[] = {
      {0, "klar", "clear"},         {1, "heiter", "fair"},       {2, "wolkig", "cloudy"},
      {3, "bedeckt", "overcast"},   {48, "Nebel", "fog"},        {57, "Niesel", "drizzle"},
      {67, "Regen", "rain"},        {77, "Schnee", "snow"},      {82, "Schauer", "showers"},
      {86, "Schnee", "snow"},       {99, "Gewitter", "storm"},
  };
  for (const Entry& e : table)
    if (code <= e.upTo) return german ? e.de : e.en;
  return "?";
}

}  // namespace weather
