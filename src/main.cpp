// SLR2016-Display: 32 SLR2016 dot-matrix displays (16 x 8 characters) behind a
// UCN5833A, driven by an ESP32-S3.
//
// Everything that draws runs in loop(): the web server, the views and the
// display driver. Only the weather is fetched in a task of its own.
#include <Arduino.h>
#include <time.h>

#include "App.h"
#include "Effects.h"
#include "Mqtt.h"
#include "Net.h"
#include "SLO2016Bank.h"
#include "Screen.h"
#include "Settings.h"
#include "Weather.h"
#include "config.h"

namespace {

SLO2016Bank bank;
Screen screen;

bool identMode = false;          // serial set-up: the screen does not draw meanwhile
char message[241] = "";
char messageRaw[256] = "";   // as sent, for Home Assistant
uint32_t messageUntil = 0;
int32_t tickerOffset = 0;
uint32_t tickerStepMs = 0;
Mode lastMode = Mode::Clock;
uint32_t bootMs = 0;
// Clock mode: below date and time, the weather takes turns with the effects
bool inEffect = false;           // an effect is on the glass
uint8_t effectId = 0;
uint32_t phaseUntil = 0;         // end of the clock or effect turn
uint32_t previewUntil = 0;       // an effect started from the web UI, in any mode
uint32_t lastDrawMs = 0;

// PWM test: shows each BLANK frequency for a few seconds at low brightness
constexpr uint32_t PWM_TEST_HZ[] = {500, 1000, 2000, 5000, 10000, 20000, 40000, 80000};
constexpr uint32_t PWM_TEST_MS = 5000;
int pwmTestStep = -1;
uint32_t pwmTestNext = 0;
uint32_t charsUntil = 0;   // character set on the glass: cell n shows code n

void tickPwmTest() {
  if (pwmTestStep < 0 || (int32_t)(millis() - pwmTestNext) < 0) return;
  constexpr int steps = sizeof(PWM_TEST_HZ) / sizeof(PWM_TEST_HZ[0]);
  if (pwmTestStep >= steps) {
    pwmTestStep = -1;
    bank.setPwmFrequency(BL_PWM_FREQ);
    bank.setBrightness(settings.bright);
    Serial.println(F("PWM test done"));
    return;
  }
  const uint32_t hz = PWM_TEST_HZ[pwmTestStep++];
  bank.setPwmFrequency(hz);
  bank.setBrightness(25);
  char text[80];
  snprintf(text, sizeof(text), "PWM-Test %d/%d %lu Hz ################ ################", pwmTestStep,
           steps, (unsigned long)hz);
  app::notify(text, PWM_TEST_MS / 1000);
  Serial.printf("PWM %lu Hz\n", (unsigned long)hz);
  pwmTestNext = millis() + PWM_TEST_MS;
}

// ---------------------------------------------------------------------
//  Text for the glass: UTF-8 umlauts and a few more become the SLR2016's
//  own characters (codes below 32), the rest it cannot show becomes '?'.
// ---------------------------------------------------------------------
void toGlass(const char* in, char* out, size_t size) {
  size_t n = 0;
  auto add = [&](const char* s) { while (*s && n + 1 < size) out[n++] = *s++; };
  auto code = [&](char c) { if (n + 1 < size) out[n++] = c; };
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(in); *p && n + 1 < size;) {
    if (*p < 0x80) { out[n++] = *p++; continue; }
    if (p[0] == 0xC3 && p[1]) {
      switch (p[1]) {
        case 0x84: code(GLYPH_AE_BIG); break;    case 0xA4: code(GLYPH_AE); break;
        case 0x96: code(GLYPH_OE_BIG); break;    case 0xB6: code(GLYPH_OE); break;
        case 0x9C: code(GLYPH_UE_BIG); break;    case 0xBC: code(GLYPH_UE); break;
        case 0x9F: code(GLYPH_SZ); break;
        default: add("?");
      }
      p += 2;
      continue;
    }
    if (p[0] == 0xC2 && p[1] == 0xB0) {   // degree sign: the glass has it only together with C or F
      if (p[2] == 'C') { code(GLYPH_DEG_C); p += 3; }
      else if (p[2] == 'F') { code(GLYPH_DEG_F); p += 3; }
      else { add("'"); p += 2; }
      continue;
    }
    add("?");                                                           // skip the sequence
    p++;
    while ((*p & 0xC0) == 0x80) p++;
  }
  out[n] = 0;
}

// ---------------------------------------------------------------------
//  Views
// ---------------------------------------------------------------------
const char* const DAYS_DE[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char* const DAYS_EN[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

bool localTime(tm& t) {
  time_t now = time(nullptr);
  localtime_r(&now, &t);
  return t.tm_year + 1900 >= 2025;
}

const char* dayName(int wday) { return settings.german ? DAYS_DE[wday % 7] : DAYS_EN[wday % 7]; }

void drawSetup() {
  char line[24];
  screen.setRow(0, settings.german ? "WLAN einrichten" : "WiFi set-up", 0);
  screen.setRow(1, "");
  screen.setRow(2, settings.german ? "Netzwerk:" : "Network:", 0);
  screen.setRow(3, net::setupSsid(), 0);
  screen.setRow(4, settings.german ? "Schl" GLYPH_STR_UE "ssel:" : "Key:", 0);
  screen.setRow(5, net::setupKey(), 0);
  screen.setRow(6, "");
  snprintf(line, sizeof(line), "192.168.4.1");
  screen.setRow(7, line, 0);
}

void drawWeather(uint8_t firstRow) {
  char line[40];
  const weather::Data w = weather::get();
  if (!settings.place[0]) {
    screen.setRow(firstRow, "");
    screen.setRow(firstRow + 1, settings.german ? "Ort f" GLYPH_STR_UE "r Wetter" : "Set a place for", 0);
    screen.setRow(firstRow + 2, settings.german ? "im Web w" GLYPH_STR_AE "hlen:" : "the weather at", 0);
    screen.setRow(firstRow + 3, net::online() ? net::address().c_str() : "", 0);
    screen.setRow(firstRow + 4, "");
    return;
  }
  toGlass(settings.place, line, 17);
  screen.setRow(firstRow, line, 0);
  if (!w.valid) {
    screen.setRow(firstRow + 1, settings.german ? "Wetter l" GLYPH_STR_AE "dt" : "Loading weather", 0);
    for (uint8_t r = firstRow + 2; r < firstRow + 5; r++) screen.setRow(r, "");
    return;
  }
  snprintf(line, sizeof(line), "%.1f" GLYPH_STR_DEG_C " %s", w.temp, weather::describe(w.code, settings.german));
  screen.setRow(firstRow + 1, line, 0);
  snprintf(line, sizeof(line), "Wind %ukm/h %u%%", w.windKmh, w.humidity);
  screen.setRow(firstRow + 2, line, 0);
  tm t;
  const bool timeOk = localTime(t);
  for (uint8_t i = 0; i < 2; i++) {
    const weather::Day& d = w.days[i];
    const char* label = timeOk ? dayName(t.tm_wday + i) : (i ? "+1" : "0");
    snprintf(line, sizeof(line), "%-3s%3d/%3d" GLYPH_STR_DEG_C "%4u%%", label, d.tMin, d.tMax, d.rainPct);
    screen.setRow(firstRow + 3 + i, line);
  }
}

void drawClockRows(uint8_t dateRow, uint8_t timeRow) {
  char line[40];
  tm t;
  if (localTime(t)) {
    snprintf(line, sizeof(line), "%s %02d.%02d.%04d", dayName(t.tm_wday), t.tm_mday, t.tm_mon + 1,
             t.tm_year + 1900);
    screen.setRow(dateRow, line, 0);
    snprintf(line, sizeof(line), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
    screen.setRow(timeRow, line, 0);
  } else {
    screen.setRow(dateRow, net::online() ? (settings.german ? "Zeit kommt ..." : "Getting time")
                                         : (settings.german ? "Kein WLAN" : "No WiFi"), 0);
    screen.setRow(timeRow, "--:--:--", 0);
  }
}

void drawClock() {
  drawClockRows(0, 1);
  screen.setRow(2, "");
  drawWeather(3);
}

void drawText() {
  char glass[sizeof(settings.text) * 2];
  toGlass(settings.text, glass, sizeof(glass));
  const char* p = glass;
  for (uint8_t r = 0; r < Screen::ROWS; r++) {
    char line[Screen::COLS + 1];
    size_t n = 0;
    while (*p && *p != '\n') {
      if (n < Screen::COLS) line[n++] = *p;
      p++;
    }
    if (*p == '\n') p++;
    line[n] = 0;
    screen.setRow(r, line);
  }
}

void drawTicker() {
  drawClockRows(0, 1);
  screen.setRow(2, "");
  char glass[sizeof(settings.ticker) * 2];
  toGlass(settings.ticker, glass, sizeof(glass));
  const int32_t len = strlen(glass), cols = Screen::COLS;
  if ((int32_t)(millis() - tickerStepMs) >= 0) {
    tickerStepMs = millis() + settings.tickerMs;
    if (++tickerOffset > len + cols) tickerOffset = 0;
  }
  char line[Screen::COLS + 1];
  for (int32_t c = 0; c < cols; c++) {
    const int32_t i = tickerOffset + c - cols;   // the text enters from the right
    line[c] = (i >= 0 && i < len) ? glass[i] : ' ';
  }
  line[cols] = 0;
  screen.setRow(4, line, -1, false);
  for (uint8_t r : {3, 5, 6, 7}) screen.setRow(r, "");
}

void startEffect(uint8_t id) {
  effectId = id;
  effects::start(id, esp_random());
}

void drawEffect(uint32_t dt) {   // date and time stay, the effect replaces the weather
  drawClockRows(0, 1);
  effects::draw(screen, dt);
}

// The next enabled effect after the last one, or -1 if none is enabled
int nextEffect() {
  for (uint8_t k = 1; k <= effects::COUNT; k++) {
    const uint8_t id = (effectId + k) % effects::COUNT;
    if (settings.effects & (1 << id)) return id;
  }
  return -1;
}

void drawClockTurns(uint32_t dt) {
  const bool turnOver = (int32_t)(millis() - phaseUntil) >= 0;
  if (inEffect && (turnOver || !(settings.effects & (1 << effectId)))) {
    inEffect = false;
    phaseUntil = millis() + settings.clockSec * 1000UL;
  } else if (!inEffect && turnOver) {
    const int id = nextEffect();
    if (id >= 0) {
      startEffect(id);
      inEffect = true;
      phaseUntil = millis() + settings.effectSec * 1000UL;
    } else {
      phaseUntil = millis() + settings.clockSec * 1000UL;
    }
  }
  if (inEffect) drawEffect(dt);
  else drawClock();
}

void draw() {
  const uint32_t dt = millis() - lastDrawMs;
  lastDrawMs = millis();
  if (charsUntil && (int32_t)(millis() - charsUntil) < 0) {
    for (uint16_t i = 0; i < Screen::CELLS; i++) screen.put(i, static_cast<char>(i & 0x7F), false);
    return;
  }
  charsUntil = 0;
  if (messageUntil && (int32_t)(millis() - messageUntil) < 0) {
    screen.setWrapped(message);
    return;
  }
  messageUntil = 0;
  if (previewUntil && (int32_t)(millis() - previewUntil) < 0) {
    drawEffect(dt);
    return;
  }
  previewUntil = 0;
  if (millis() - bootMs < 2500) {   // the boot screen stays a moment
    phaseUntil = millis() + settings.clockSec * 1000UL;
    return;
  }
  if (net::inSetup()) { drawSetup(); return; }
  if (settings.mode != lastMode) {
    lastMode = settings.mode;
    tickerOffset = 0;
    inEffect = false;
    phaseUntil = millis() + settings.clockSec * 1000UL;
  }
  switch (settings.mode) {
    case Mode::Clock:  drawClockTurns(dt); break;
    case Mode::Text:   drawText(); break;
    case Mode::Ticker: drawTicker(); break;
  }
}

// ---------------------------------------------------------------------
//  Serial console: set-up of the board
// ---------------------------------------------------------------------
String splitNum(const String& s, long& num) {
  int sp = s.indexOf(' ');
  num = (sp < 0 ? s : s.substring(0, sp)).toInt();
  return sp < 0 ? String() : s.substring(sp + 1);
}

void printMap() {
  Serial.printf("Digit order: A1A0=00 is %s\n", bank.digitReversed() ? "right" : "left");
  for (uint8_t r = 0; r < SLO2016Bank::ROWS; r++) {
    Serial.printf("Row %u:", r);
    for (uint8_t c = 0; c < DISPLAYS_PER_ROW; c++)
      Serial.printf(" %u", bank.getMap(r * DISPLAYS_PER_ROW + c) + 1);
    Serial.println();
  }
}

void leaveIdent() {
  if (!identMode) return;
  identMode = false;
  bank.forceRefresh();
}

void handleCommand(String line) {
  line.trim();
  if (!line.length()) return;
  int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String arg = sp < 0 ? String() : line.substring(sp + 1);
  cmd.toLowerCase();

  if (cmd == "help" || cmd == "?") {
    Serial.println(F(
        "\nCommands:\n"
        "  say <text>          message for 15 s\n"
        "  bright <0..100>     brightness\n"
        "  pwm [<hz>]          BLANK dimming frequency\n"
        "  pwmtest             show several frequencies at 25 %\n"
        "  chars [<s>]         character set: row r, column c shows code 16*r+c\n"
        "  status              network and version\n"
        "  bench               time a full rewrite\n"
        "  wifi <ssid> <pass>  join a network\n"
        "Set-up of the board:\n"
        "  ident               every UCN5833A output shows 'Qnn '\n"
        "  flip                reverse the digit order\n"
        "  order n1 .. n32     Q numbers from top left to bottom right\n"
        "  map [<disp> <Q>]    show or change the mapping\n"
        "  save                store mapping and flip\n"
        "  reset               mapping back to 1:1\n"
        "  raw <Q> <adr> <code> write one raw character\n"
        "  chain               test the shift register through OUT32\n"
        "  done                leave ident/raw"));
  } else if (cmd == "say") {
    leaveIdent();
    app::notify(arg.c_str(), 15);
  } else if (cmd == "bright") {
    settings.bright = constrain(arg.toInt(), 0, 100);
    settings.save();
    app::applySettings();
  } else if (cmd == "pwm") {
    if (arg.length()) bank.setPwmFrequency(constrain(arg.toInt(), 100, 200000));
    Serial.printf("BLANK PWM %lu Hz\n", (unsigned long)bank.pwmFrequency());
  } else if (cmd == "chars") {
    leaveIdent();
    const long s = arg.length() ? arg.toInt() : 120;
    charsUntil = millis() + constrain(s, 1, 3600) * 1000UL;
  } else if (cmd == "pwmtest") {
    leaveIdent();
    pwmTestStep = 0;
    pwmTestNext = millis();
  } else if (cmd == "status") {
    Serial.printf("Version %s, %s, IP %s, setup network %s (key %s)\n", FW_VERSION,
                  net::online() ? "online" : "offline", net::address().c_str(),
                  net::inSetup() ? "up" : "down", net::setupKey());
  } else if (cmd == "wifi") {
    int sp2 = arg.indexOf(' ');
    strlcpy(settings.ssid, (sp2 < 0 ? arg : arg.substring(0, sp2)).c_str(), sizeof(settings.ssid));
    strlcpy(settings.pass, sp2 < 0 ? "" : arg.substring(sp2 + 1).c_str(), sizeof(settings.pass));
    settings.save();
    Serial.println(F("Saved, restarting"));
    delay(300);
    ESP.restart();
  } else if (cmd == "bench") {
    leaveIdent();
    bank.forceRefresh();
    bank.update();
    Serial.printf("Full rewrite (128 characters): %lu us\n", (unsigned long)bank.lastUpdateMicros());
  } else if (cmd == "ident") {
    identMode = true;
    bank.identify();
    Serial.println(F("Every display shows 'Qnn '. Enter 'order', then 'save' and 'done'."));
  } else if (cmd == "flip") {
    bank.setDigitReversed(!bank.digitReversed());
    if (identMode) bank.identify();
    printMap();
  } else if (cmd == "map") {
    if (arg.length()) {
      long d;
      long q = splitNum(arg, d).toInt();
      if (d >= 1 && d <= 32 && q >= 1 && q <= 32) bank.assign(d - 1, q - 1);
    }
    printMap();
  } else if (cmd == "order") {
    uint8_t o[SLO2016Bank::NUM_DISPLAYS];
    const char* p = arg.c_str();
    for (uint8_t i = 0; i < SLO2016Bank::NUM_DISPLAYS; i++) {
      char* end;
      long v = strtol(p, &end, 10);
      if (end == p || v < 1 || v > 32) { Serial.printf("Value %u missing or invalid\n", i + 1); return; }
      o[i] = v - 1;
      p = end;
    }
    if (!bank.setOrder(o)) { Serial.println(F("Every number 1..32 must appear exactly once")); return; }
    if (identMode) bank.identify();
    printMap();
  } else if (cmd == "save") {
    bank.saveSettings();
    Serial.println(F("Saved."));
  } else if (cmd == "reset") {
    bank.resetMap();
    printMap();
  } else if (cmd == "raw") {
    long q, a;
    String rest = splitNum(arg, q);
    rest = splitNum(rest, a);
    if (q < 1 || q > 32 || a < 0 || a > 3) { Serial.println(F("raw <Q 1..32> <adr 0..3> <code>")); return; }
    identMode = true;
    bank.rawWrite(q - 1, a, rest.toInt());
  } else if (cmd == "chain") {
#if PIN_SR_OUT < 0
    Serial.println(F("PIN_SR_OUT is not configured."));
#else
    bool allOk = true;
    for (uint32_t p : {0x00000000UL, 0xFFFFFFFFUL, 0xAAAAAAAAUL, 0x55555555UL, 0x12345678UL}) {
      uint32_t r;
      const bool ok = bank.chainTest(p, r);
      allOk &= ok;
      Serial.printf("  sent %08lX  read %08lX  %s\n", (unsigned long)p, (unsigned long)r, ok ? "OK" : "ERROR");
    }
    Serial.println(allOk ? F("Shift register OK.") : F("Check SI, CLK and OUT32."));
#endif
  } else if (cmd == "done") {
    leaveIdent();
  } else {
    Serial.println(F("Unknown command, type 'help'."));
  }
}

void handleSerial() {
  static String buf;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') { handleCommand(buf); buf = ""; }
    else if (buf.length() < 400) buf += c;
  }
}

}  // namespace

// ---------------------------------------------------------------------
//  app:: for the web UI
// ---------------------------------------------------------------------
namespace app {

void applySettings() {
  bank.setBrightness(settings.on ? settings.bright : 0);
  screen.setFlap(settings.flap);
}

void notify(const char* text, uint16_t seconds) {
  toGlass(text, message, sizeof(message));
  strlcpy(messageRaw, text, sizeof(messageRaw));
  messageUntil = millis() + seconds * 1000UL;
  if (!messageUntil) messageUntil = 1;
}

void showEffect(uint8_t id) {
  if (id >= effects::COUNT) return;
  startEffect(id);
  previewUntil = millis() + settings.effectSec * 1000UL;
  if (!previewUntil) previewUntil = 1;
  messageUntil = 0;
}

const char* effectNow() {
  const bool preview = previewUntil && (int32_t)(millis() - previewUntil) < 0;
  return preview || (inEffect && settings.mode == Mode::Clock) ? effects::name(effectId) : "";
}

const char* messageText() {
  return messageUntil && (int32_t)(millis() - messageUntil) < 0 ? messageRaw : "";
}

// UTF-8 for the web preview: the SLR2016's own codes below 32 become what they show,
// raw control characters would make the JSON invalid.
String screenText() {
  String out;
  out.reserve(Screen::CELLS + 32);
  const char* t = screen.target();
  for (uint16_t i = 0; i < Screen::CELLS; i++) {
    const char c = t[i];
    switch (c) {
      case GLYPH_AE:     out += "\u00e4"; break;
      case GLYPH_AE_BIG: out += "\u00c4"; break;
      case GLYPH_OE:     out += "\u00f6"; break;
      case GLYPH_OE_BIG: out += "\u00d6"; break;
      case GLYPH_UE:     out += "\u00fc"; break;
      case GLYPH_UE_BIG: out += "\u00dc"; break;
      case GLYPH_SZ:     out += "\u00df"; break;
      case GLYPH_DEG_C:  out += "\u2103"; break;
      case GLYPH_DEG_F:  out += "\u2109"; break;
      default:           out += (c >= 32 && c < 127) ? c : '.';
    }
  }
  return out;
}

}  // namespace app

// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  settings.load();
  bank.begin();
  screen.begin(&bank);
  app::applySettings();

  bootMs = millis();
  screen.setRow(3, "SLR2016", 0);
  screen.setRow(4, "Display", 0);

  net::begin();
  weather::begin();
  mqtt::begin();
}

void loop() {
  handleSerial();
  net::loop();
  mqtt::loop();
  if (identMode) return;
  tickPwmTest();
  static uint32_t nextDraw = 0;
  if ((int32_t)(millis() - nextDraw) >= 0) {
    nextDraw = millis() + 20;
    draw();
    screen.tick();
  }
}
