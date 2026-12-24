// 32 SLR2016 dot-matrix displays (16 x 8 characters) behind a UCN5833A,
// driven by an ESP32-S3. Serial console at 115200 baud, type "help".
#include <Arduino.h>

#include "config.h"
#include "SLO2016Bank.h"

static SLO2016Bank disp;

struct Marquee {
  bool     active = false;
  String   text;
  int32_t  offset = 0;
  uint32_t last = 0;
};
static Marquee  marquee[SLO2016Bank::ROWS];
static uint16_t scrollMs = 120;
static bool     identMode = false;

// ---------------------------------------------------------------------
static void printHelp() {
  Serial.println(F(
    "\nCommands:\n"
    "  print <text>        text from position 0 (wraps over rows)\n"
    "  row <n> <text>      row n (0..), left aligned\n"
    "  center <n> <text>   row n, centred\n"
    "  at <pos> <text>     text from character position pos\n"
    "  scroll <n> <text>   ticker in row n\n"
    "  speed <ms>          ticker speed\n"
    "  stop                stop the tickers\n"
    "  clear               clear everything\n"
    "  fill <c>            every digit shows c\n"
    "  chars               character set 0..127\n"
    "  bright <0..100>     brightness\n"
    "  bench               time a full rewrite\n"
    "\nSet-up:\n"
    "  chain               test the shift register through OUT32\n"
    "  ident               every UCN5833A output shows 'Qnn '\n"
    "  flip                reverse the digit order (text mirrored)\n"
    "  order n1 .. n32     Q numbers in physical order (left->right, top->bottom)\n"
    "  map                 show the mapping\n"
    "  map <disp> <Q>      give display (1..32) output Q (1..32)\n"
    "  save                store mapping and flip\n"
    "  reset               mapping back to 1:1\n"
    "  raw <Q> <adr> <code> write one raw character\n"));
}

static void printMap() {
  Serial.printf("Digit order: A1A0=00 is %s\n", disp.digitReversed() ? "right" : "left");
  for (uint8_t r = 0; r < SLO2016Bank::ROWS; r++) {
    Serial.printf("Row %u:", r);
    for (uint8_t c = 0; c < DISPLAYS_PER_ROW; c++)
      Serial.printf(" %u", disp.getMap(r * DISPLAYS_PER_ROW + c) + 1);
    Serial.println();
  }
}

static void leaveIdent() {
  if (!identMode) return;
  identMode = false;
  disp.forceRefresh();
}

// Returns the rest after the first space and sets num to the number before it
static String splitNum(const String& s, long& num) {
  int sp = s.indexOf(' ');
  num = (sp < 0 ? s : s.substring(0, sp)).toInt();
  return sp < 0 ? String() : s.substring(sp + 1);
}

static void stopScroll() { for (auto& m : marquee) m.active = false; }

static void handleCommand(String line) {
  line.trim();
  if (!line.length()) return;
  int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String arg = sp < 0 ? String() : line.substring(sp + 1);
  cmd.toLowerCase();

  if (cmd == "help" || cmd == "?") { printHelp(); return; }

  if (cmd == "chain") {
#if PIN_SR_OUT < 0
    Serial.println(F("PIN_SR_OUT is not configured."));
#else
    const uint32_t patterns[] = {0x00000000, 0xFFFFFFFF, 0xAAAAAAAA, 0x55555555, 0x12345678, 0x80000001};
    bool allOk = true;
    for (uint32_t p : patterns) {
      uint32_t r;
      bool ok = disp.chainTest(p, r);
      allOk &= ok;
      Serial.printf("  sent %08lX  read %08lX  %s\n", (unsigned long)p, (unsigned long)r, ok ? "OK" : "ERROR");
    }
    Serial.println(allOk ? F("Shift register OK (SI, CLK, OUT32, 32 stages).")
                         : F("Error: check levels and wiring of SI, CLK and OUT32."));
#endif
    return;
  }
  if (cmd == "ident") {
    stopScroll();
    identMode = true;
    disp.identify();
    Serial.println(F("Every display shows 'Qnn '. Mirrored (' nnQ') -> 'flip'."));
    Serial.println(F("Read the Q numbers from top left to bottom right, enter them"));
    Serial.println(F("with 'order n1 n2 ... n32', then 'save'."));
    return;
  }
  if (cmd == "flip") {
    disp.setDigitReversed(!disp.digitReversed());
    Serial.printf("A1A0=00 is now %s\n", disp.digitReversed() ? "right" : "left");
    if (identMode) disp.identify();
    return;
  }
  if (cmd == "map") {
    if (arg.length()) {
      long d; String rest = splitNum(arg, d);
      long q = rest.toInt();
      if (d < 1 || d > 32 || q < 1 || q > 32) { Serial.println(F("map <1..32> <1..32>")); return; }
      disp.assign(d - 1, q - 1);
    }
    printMap();
    return;
  }
  if (cmd == "order") {
    uint8_t o[SLO2016Bank::NUM_DISPLAYS];
    const char* p = arg.c_str();
    for (uint8_t i = 0; i < SLO2016Bank::NUM_DISPLAYS; i++) {
      char* end;
      long v = strtol(p, &end, 10);
      if (end == p || v < 1 || v > 32) { Serial.printf("Value %u missing or invalid\n", i + 1); return; }
      o[i] = v - 1;
      p = end;
    }
    if (!disp.setOrder(o)) { Serial.println(F("Every number 1..32 must appear exactly once")); return; }
    leaveIdent();
    printMap();
    Serial.println(F("Type 'save' to keep it."));
    return;
  }
  if (cmd == "save")  { disp.saveSettings(); Serial.println(F("Saved.")); return; }
  if (cmd == "reset") { disp.resetMap(); printMap(); return; }
  if (cmd == "raw") {
    long q, a; String rest = splitNum(arg, q); rest = splitNum(rest, a);
    long code = rest.toInt();
    if (q < 1 || q > 32 || a < 0 || a > 3) { Serial.println(F("raw <Q 1..32> <adr 0..3> <code>")); return; }
    identMode = true;   // the frame buffer is stale until the next text command
    disp.rawWrite(q - 1, a, code);
    return;
  }
  if (cmd == "bright") { disp.setBrightness(arg.toInt()); return; }
  if (cmd == "speed")  { scrollMs = max(10L, arg.toInt()); return; }
  if (cmd == "stop")   { stopScroll(); return; }
  if (cmd == "bench") {
    leaveIdent();
    disp.forceRefresh();
    disp.update();
    Serial.printf("Full rewrite (128 characters): %lu us\n", (unsigned long)disp.lastUpdateMicros());
    return;
  }

  // ---- Text commands ----
  leaveIdent();
  if (cmd == "clear") { stopScroll(); disp.clear(); }
  else if (cmd == "print") { stopScroll(); disp.clear(); disp.print(0, arg.c_str()); }
  else if (cmd == "at") { long pos; String t = splitNum(arg, pos); disp.print(pos, t.c_str()); }
  else if (cmd == "row" || cmd == "center") {
    long r; String t = splitNum(arg, r);
    if (r < 0 || r >= SLO2016Bank::ROWS) { Serial.println(F("Invalid row")); return; }
    marquee[r].active = false;
    disp.printRow(r, t.c_str(), cmd == "center" ? 0 : -1);
  }
  else if (cmd == "scroll") {
    long r; String t = splitNum(arg, r);
    if (r < 0 || r >= SLO2016Bank::ROWS) { Serial.println(F("Invalid row")); return; }
    marquee[r].text = t;
    marquee[r].offset = 0;
    marquee[r].active = true;
  }
  else if (cmd == "fill") {
    stopScroll();
    char c = arg.length() ? arg[0] : '#';
    for (uint16_t i = 0; i < SLO2016Bank::NUM_CHARS; i++) disp.setChar(i, c);
  }
  else if (cmd == "chars") {
    stopScroll();
    for (uint16_t i = 0; i < SLO2016Bank::NUM_CHARS; i++) disp.setRaw(i, i & 0x7F);
    Serial.println(F("Position n shows character code n."));
  }
  else { Serial.println(F("Unknown command, type 'help'.")); }
}

static void tickMarquee() {
  const uint32_t now = millis();
  for (uint8_t r = 0; r < SLO2016Bank::ROWS; r++) {
    Marquee& m = marquee[r];
    if (!m.active || identMode || now - m.last < scrollMs) continue;
    m.last = now;
    const int32_t cols = SLO2016Bank::COLS;
    const int32_t len = m.text.length();
    for (int32_t c = 0; c < cols; c++) {
      const int32_t idx = m.offset + c - cols;   // the text enters from the right
      disp.setChar(r * cols + c, (idx >= 0 && idx < len) ? m.text[idx] : ' ');
    }
    if (++m.offset > len + cols) m.offset = 0;
  }
}

static void handleSerial() {
  static String buf;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') { handleCommand(buf); buf = ""; }
    else if (buf.length() < 400) buf += c;
  }
}

// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  disp.begin();
  disp.printRow(3, "SLR2016 x 32", 0);
  disp.printRow(4, "ready", 0);
  disp.update();
}

void loop() {
  handleSerial();
  tickMarquee();
  if (!identMode) disp.update();   // writes only what changed
}
