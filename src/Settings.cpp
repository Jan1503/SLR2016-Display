#include "Settings.h"

#include <Preferences.h>

Settings settings;

namespace {
constexpr char NS[] = "app";

void getStr(Preferences& p, const char* key, char* dst, size_t size) {
  if (p.isKey(key)) p.getString(key, dst, size);
}
}  // namespace

void Settings::load() {
  Preferences p;
  if (!p.begin(NS, true)) return;   // nothing stored yet
  getStr(p, "ssid", ssid, sizeof(ssid));
  getStr(p, "pass", pass, sizeof(pass));
  getStr(p, "host", host, sizeof(host));
  getStr(p, "tz", tz, sizeof(tz));
  getStr(p, "place", place, sizeof(place));
  lat = p.getFloat("lat", lat);
  lon = p.getFloat("lon", lon);
  german = p.getBool("german", german);
  mode = static_cast<Mode>(p.getUChar("mode", static_cast<uint8_t>(mode)));
  if (mode > Mode::Ticker) mode = Mode::Clock;
  bright = p.getUChar("bright", bright);
  flap = p.getBool("flap", flap);
  getStr(p, "text", text, sizeof(text));
  getStr(p, "ticker", ticker, sizeof(ticker));
  tickerMs = p.getUShort("tickerMs", tickerMs);
  p.end();
}

void Settings::save() const {
  Preferences p;
  if (!p.begin(NS, false)) return;
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.putString("host", host);
  p.putString("tz", tz);
  p.putString("place", place);
  p.putFloat("lat", lat);
  p.putFloat("lon", lon);
  p.putBool("german", german);
  p.putUChar("mode", static_cast<uint8_t>(mode));
  p.putUChar("bright", bright);
  p.putBool("flap", flap);
  p.putString("text", text);
  p.putString("ticker", ticker);
  p.putUShort("tickerMs", tickerMs);
  p.end();
}
