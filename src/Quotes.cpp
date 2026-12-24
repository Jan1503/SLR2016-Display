#include "Quotes.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "Screen.h"
#include "Settings.h"

namespace quotes {
namespace {

constexpr uint32_t GAP_MS = 4000;          // between two requests
constexpr uint32_t RETRY_MS = 60 * 1000;   // after a failure
constexpr uint8_t CONFUCIUS_ID = 31;       // author id at zitat-service.de

portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Quote slot[Own];          // one ready saying per online source
bool full[Own] = {};
char note[64] = "nothing fetched yet";
int lastOwn = -1;

void setNote(const char* s) {
  portENTER_CRITICAL(&lock);
  strlcpy(note, s, sizeof(note));
  portEXIT_CRITICAL(&lock);
}

// Fits below the clock: the text, and the author in a row of its own
bool fits(const Quote& q) {
  char lines[ROWS + 1][Screen::COLS + 1];
  const uint8_t rows = q.author[0] ? ROWS - 1 : ROWS;
  return q.text[0] && wrapText(q.text, lines, rows) <= rows && strlen(q.author) + 2 <= Screen::COLS;
}

bool fetch(uint8_t source, Quote& q) {
  char url[96];
  if (source == Chuck) strlcpy(url, "https://api.chucknorris.io/jokes/random", sizeof(url));
  else if (source == Confucius)
    snprintf(url, sizeof(url), "https://api.zitat-service.de/v1/quote?language=de&authorId=%u", CONFUCIUS_ID);
  else strlcpy(url, "https://api.zitat-service.de/v1/quote?language=de", sizeof(url));
  WiFiClientSecure client;
  client.setInsecure();   // sayings only: no certificate check
  HTTPClient http;
  http.setTimeout(8000);
  http.useHTTP10(true);
  if (!http.begin(client, url)) return false;
  const int status = http.GET();
  if (status != 200) {
    char s[64];
    snprintf(s, sizeof(s), "%s: HTTP %d", source == Chuck ? "chucknorris.io" : "zitat-service.de", status);
    setNote(s);
    http.end();
    return false;
  }
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) { setNote(err.c_str()); return false; }
  if (source == Chuck) {
    for (JsonVariant c : doc["categories"].as<JsonArray>())
      if (strcmp(c | "", "explicit") == 0) { q.text[0] = 0; return true; }   // not on the living-room wall
    toGlass(doc["value"] | "", q.text, sizeof(q.text));
    q.author[0] = 0;
  } else {
    toGlass(doc["quote"] | "", q.text, sizeof(q.text));
    toGlass(doc["authorName"] | "", q.author, sizeof(q.author));
  }
  return true;
}

void task(void*) {
  uint32_t next = 0;
  uint8_t turn = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (WiFi.status() != WL_CONNECTED || (int32_t)(millis() - next) < 0) continue;
    // the next chosen online source with an empty slot
    int source = -1;
    for (uint8_t k = 0; k < Own && source < 0; k++) {
      const uint8_t s = (turn + k) % Own;
      portENTER_CRITICAL(&lock);
      const bool empty = !full[s];
      portEXIT_CRITICAL(&lock);
      if (empty && (settings.quoteSrc & (1 << s))) source = s;
    }
    if (source < 0) continue;
    turn = source + 1;
    Quote q;
    if (!fetch(source, q)) { next = millis() + RETRY_MS; continue; }
    next = millis() + GAP_MS;
    if (!fits(q)) continue;   // too long for six rows: the next one
    portENTER_CRITICAL(&lock);
    slot[source] = q;
    full[source] = true;
    portEXIT_CRITICAL(&lock);
    setNote("fetching works");
  }
}

// One of the user's lines that fits, at random, not the same twice in a row
bool takeOwn(Quote& q) {
  const char* lines[24];
  uint8_t n = 0;
  static char copy[sizeof(settings.ownQuotes)];
  strlcpy(copy, settings.ownQuotes, sizeof(copy));
  for (char* p = strtok(copy, "\n"); p && n < 24; p = strtok(nullptr, "\n"))
    if (*p) lines[n++] = p;
  if (!n) return false;
  for (uint8_t tries = 0; tries < 8; tries++) {
    int i = esp_random() % n;
    if (n > 1 && i == lastOwn) i = (i + 1) % n;
    toGlass(lines[i], q.text, sizeof(q.text));
    q.author[0] = 0;
    if (fits(q)) { lastOwn = i; return true; }
  }
  return false;
}

}  // namespace

void begin() { xTaskCreatePinnedToCore(task, "quotes", 12288, nullptr, 1, nullptr, 0); }

bool take(Quote& q) {
  uint8_t ready[SOURCES], n = 0;
  for (uint8_t s = 0; s < SOURCES; s++) {
    if (!(settings.quoteSrc & (1 << s))) continue;
    portENTER_CRITICAL(&lock);
    const bool ok = s == Own ? settings.ownQuotes[0] != 0 : full[s];
    portEXIT_CRITICAL(&lock);
    if (ok) ready[n++] = s;
  }
  while (n) {
    const uint8_t k = esp_random() % n, s = ready[k];
    if (s == Own) {
      if (takeOwn(q)) return true;
    } else {
      portENTER_CRITICAL(&lock);
      q = slot[s];
      full[s] = false;
      portEXIT_CRITICAL(&lock);
      return true;
    }
    ready[k] = ready[--n];
  }
  return false;
}

const char* status() {
  static char copy[sizeof(note)];
  portENTER_CRITICAL(&lock);
  strlcpy(copy, note, sizeof(copy));
  portEXIT_CRITICAL(&lock);
  return copy;
}

}  // namespace quotes
