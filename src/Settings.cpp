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
  on = p.getBool("on", on);
  bright = p.getUChar("bright", bright);
  flap = p.getBool("flap", flap);
  decrypt = p.getBool("decrypt", decrypt);
  getStr(p, "text", text, sizeof(text));
  getStr(p, "ticker", ticker, sizeof(ticker));
  tickerMs = p.getUShort("tickerMs", tickerMs);
  msgSec = p.getUShort("msgSec", msgSec);
  effects = p.getUChar("fx", effects);   // "effects" held the first set of effects
  quoteSrc = p.getUChar("quoteSrc", quoteSrc);
  getStr(p, "ownQuotes", ownQuotes, sizeof(ownQuotes));
  clockSec = p.getUShort("clockSec", clockSec);
  effectSec = p.getUShort("effectSec", effectSec);
  getStr(p, "mqttHost", mqttHost, sizeof(mqttHost));
  mqttPort = p.getUShort("mqttPort", mqttPort);
  getStr(p, "mqttUser", mqttUser, sizeof(mqttUser));
  getStr(p, "mqttPass", mqttPass, sizeof(mqttPass));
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
  p.putBool("on", on);
  p.putUChar("bright", bright);
  p.putBool("flap", flap);
  p.putBool("decrypt", decrypt);
  p.putString("text", text);
  p.putString("ticker", ticker);
  p.putUShort("tickerMs", tickerMs);
  p.putUShort("msgSec", msgSec);
  p.putUChar("fx", effects);
  p.putUChar("quoteSrc", quoteSrc);
  p.putString("ownQuotes", ownQuotes);
  p.putUShort("clockSec", clockSec);
  p.putUShort("effectSec", effectSec);
  p.putString("mqttHost", mqttHost);
  p.putUShort("mqttPort", mqttPort);
  p.putString("mqttUser", mqttUser);
  p.putString("mqttPass", mqttPass);
  p.end();
}
