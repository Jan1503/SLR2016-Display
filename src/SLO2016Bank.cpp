#include "SLO2016Bank.h"
#include <Preferences.h>
#include <soc/soc.h>
#include <soc/gpio_reg.h>

#define FAST_PIN_OK(p) ((p) >= 0 && (p) < 32)
static_assert(DISPLAYS_PER_ROW * NUM_ROWS == 32, "DISPLAYS_PER_ROW * NUM_ROWS must be 32");
static_assert(FAST_PIN_OK(PIN_SR_CLK) && FAST_PIN_OK(PIN_SR_DATA) && FAST_PIN_OK(PIN_SR_STROBE),
              "shift register pins must be GPIO 0..31");
static_assert(PIN_SR_OE < 32, "PIN_SR_OE must be -1 or GPIO 0..31");
static_assert(FAST_PIN_OK(PIN_D0) && FAST_PIN_OK(PIN_D1) && FAST_PIN_OK(PIN_D2) &&
              FAST_PIN_OK(PIN_D3) && FAST_PIN_OK(PIN_D4) && FAST_PIN_OK(PIN_D5) &&
              FAST_PIN_OK(PIN_D6) && FAST_PIN_OK(PIN_A0) && FAST_PIN_OK(PIN_A1),
              "bus pins must be GPIO 0..31");

static inline void gpioSet(uint32_t m) { REG_WRITE(GPIO_OUT_W1TS_REG, m); }
static inline void gpioClr(uint32_t m) { REG_WRITE(GPIO_OUT_W1TC_REG, m); }

static void initOut(int pin, int level) {
  if (pin < 0) return;
  digitalWrite(pin, level);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, level);
}

// ---------------------------------------------------------------------
//  Low level
// ---------------------------------------------------------------------
inline void SLO2016Bank::waitNs(uint32_t ns) const {
  const uint32_t cycles = (ns * _cpuMHz + 999) / 1000;
  const uint32_t t0 = ESP.getCycleCount();
  while ((uint32_t)(ESP.getCycleCount() - t0) < cycles) { }
}

inline void SLO2016Bank::clockBit(bool active) {
  rawClock(active == (SR_BIT_ACTIVE != 0));
}

inline void SLO2016Bank::rawClock(bool level) {
  if (level) gpioSet(_mData); else gpioClr(_mData);
  waitNs(T_SR_CLK_NS);     // setup and CLOCK low time
  gpioSet(_mClk);          // the UCN5833A shifts on the rising edge
  waitNs(T_SR_CLK_NS);
  gpioClr(_mClk);
}

inline void SLO2016Bank::strobe() {
  waitNs(T_SR_CLK_NS);
  gpioSet(_mStrobe);       // latch transparent
  waitNs(T_SR_STROBE_NS);
  gpioClr(_mStrobe);       // latch holds
  waitNs(T_SR_CLK_NS);
}

inline void SLO2016Bank::oeActive(bool on) {
  if (!_mOE) return;
  if (on == (SR_OE_ACTIVE_LOW != 0)) gpioClr(_mOE); else gpioSet(_mOE);
}

inline void SLO2016Bank::setBus(uint8_t addr, uint8_t code) {
  uint32_t set = 0, clr = 0;
  for (uint8_t i = 0; i < 7; i++) ((code >> i) & 1 ? set : clr) |= _mD[i];
  for (uint8_t i = 0; i < 2; i++) ((addr >> i) & 1 ? set : clr) |= _mA[i];
  gpioClr(clr);
  gpioSet(set);
}

// At rest the shift register holds only inactive bits. One active bit
// followed by k inactive ones lands at stage k; another (32-k) clocks
// shift it out. One access takes 33 clocks instead of 64.
void SLO2016Bank::selectOutput(uint8_t k) {
  clockBit(true);
  for (uint8_t i = 0; i < k; i++) clockBit(false);
}

void SLO2016Bank::releaseOutput(uint8_t k) {
  for (uint8_t i = k; i < NUM_DISPLAYS; i++) clockBit(false);
}

// Writes the marked digits (bit a in addrMask = address a) of one display.
// WR must never be low while the bus changes: the SLR2016 would store the
// in-between states as well.
void SLO2016Bank::writeAddrs(uint8_t output, uint8_t addrMask, const uint8_t codes[DIGITS]) {
  if (_mOE) {
    // With OUTPUT ENABLE: select the display once, make the WR pulses with OE
    oeActive(false);
    selectOutput(output);
    strobe();                                   // latch = selection, outputs still off
    for (uint8_t a = 0; a < DIGITS; a++) {
      if (!(addrMask & (1 << a))) continue;
      setBus(a, codes[a]);
      waitNs(T_BUS_SETUP_NS);
      oeActive(true);                           // WR low
      waitNs(T_WR_PULSE_NS);
      oeActive(false);                          // WR high, the display takes the character
      waitNs(T_WR_HOLD_NS);
    }
    releaseOutput(output);
    strobe();                                   // latch empty again
  } else {
    // OE tied active: WR follows the latch
    for (uint8_t a = 0; a < DIGITS; a++) {
      if (!(addrMask & (1 << a))) continue;
      setBus(a, codes[a]);
      waitNs(T_BUS_SETUP_NS);
      selectOutput(output);                     // the latch keeps 0 meanwhile
      strobe();                                 // WR low
      waitNs(T_WR_PULSE_NS);
      releaseOutput(output);
      strobe();                                 // WR high, the display takes the character
      waitNs(T_WR_HOLD_NS);
    }
  }
}

// ---------------------------------------------------------------------
//  Setup
// ---------------------------------------------------------------------
bool SLO2016Bank::begin() {
  _cpuMHz = getCpuFrequencyMhz();

  _mClk    = 1UL << PIN_SR_CLK;
  _mData   = 1UL << PIN_SR_DATA;
  _mStrobe = 1UL << PIN_SR_STROBE;
  _mOE     = (PIN_SR_OE >= 0) ? (1UL << PIN_SR_OE) : 0;
  const int dPins[7] = {PIN_D0, PIN_D1, PIN_D2, PIN_D3, PIN_D4, PIN_D5, PIN_D6};
  for (int i = 0; i < 7; i++) _mD[i] = 1UL << dPins[i];
  _mA[0] = 1UL << PIN_A0;
  _mA[1] = 1UL << PIN_A1;

  // OE off first, so that setting up makes no WR pulses
  initOut(PIN_SR_OE, SR_OE_ACTIVE_LOW ? HIGH : LOW);
  initOut(PIN_SR_CLK, LOW);
  initOut(PIN_SR_STROBE, LOW);
  initOut(PIN_SR_DATA, SR_BIT_ACTIVE ? LOW : HIGH);
  for (int p : dPins) initOut(p, LOW);
  initOut(PIN_A0, LOW);
  initOut(PIN_A1, LOW);
  initOut(PIN_CLR, HIGH);
#if PIN_SR_OUT >= 0
  pinMode(PIN_SR_OUT, INPUT);
#endif

  // After power-up the UCN5833A holds random bits: shift in inactive ones
  for (uint8_t i = 0; i < NUM_DISPLAYS; i++) clockBit(false);
  strobe();

#if PIN_BL >= 0
  #if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PIN_BL, BL_PWM_FREQ, BL_PWM_BITS);
  #else
    ledcSetup(0, BL_PWM_FREQ, BL_PWM_BITS);
    ledcAttachPin(PIN_BL, 0);
  #endif
  setBrightness(100);
#endif

  resetMap();
  loadSettings();
  clear();
  hwClear();
  return true;
}

// ---------------------------------------------------------------------
//  Frame buffer
// ---------------------------------------------------------------------
uint8_t SLO2016Bank::encode(char c) {
  uint8_t u = (uint8_t)c;
  if (u > 127) u = (uint8_t)REPLACEMENT_CHAR;
#if FORCE_UPPERCASE
  if (u >= 'a' && u <= 'z') u -= 32;
#endif
  return u;
}

void SLO2016Bank::clear() { memset(_fb, ' ', sizeof(_fb)); }

void SLO2016Bank::setChar(uint16_t pos, char c) {
  if (pos < NUM_CHARS) _fb[pos] = encode(c);
}

void SLO2016Bank::setRaw(uint16_t pos, uint8_t code) {
  if (pos < NUM_CHARS) _fb[pos] = code & 0x7F;
}

uint16_t SLO2016Bank::print(uint16_t pos, const char* s) {
  while (*s && pos < NUM_CHARS) _fb[pos++] = encode(*s++);
  return pos;
}

void SLO2016Bank::printRow(uint8_t row, const char* s, int8_t align) {
  if (row >= ROWS) return;
  const uint16_t base = row * COLS;
  memset(_fb + base, ' ', COLS);
  size_t len = strlen(s);
  if (len > COLS) len = COLS;
  uint16_t start = 0;
  if (align == 0) start = (COLS - len) / 2;
  else if (align > 0) start = COLS - len;
  for (size_t i = 0; i < len; i++) _fb[base + start + i] = encode(s[i]);
}

uint16_t SLO2016Bank::posOf(uint8_t display, uint8_t digit) const {
  const uint8_t row = display / DISPLAYS_PER_ROW;
  const uint8_t col = display % DISPLAYS_PER_ROW;
  return row * COLS + col * DIGITS + digit;
}

void SLO2016Bank::forceRefresh() { memset(_shown, 0xFF, sizeof(_shown)); }

void SLO2016Bank::update() {
  const uint32_t t0 = micros();
  // Now and then one display is written again in full, in turn. A stray WR
  // pulse can put a character into a display that is not being written
  // (seen: a digit of the seconds in the neighbouring display); as only
  // changed cells are written, it would stay there for good otherwise.
  int8_t refresh = -1;
  if ((int32_t)(t0 - _refreshDueUs) >= 0) {
    _refreshDueUs = t0 + REFRESH_STEP_US;
    refresh = _refreshNext;
    _refreshNext = (_refreshNext + 1) % NUM_DISPLAYS;
  }
  for (uint8_t d = 0; d < NUM_DISPLAYS; d++) {
    uint8_t codes[DIGITS];
    uint8_t mask = d == refresh ? 0x0F : 0;
    for (uint8_t j = 0; j < DIGITS; j++) {          // j = digit from the left
      const uint16_t pos = posOf(d, j);
      const uint8_t addr = _digit0Right ? (DIGITS - 1 - j) : j;
      codes[addr] = _fb[pos];
      if (_fb[pos] != _shown[pos]) mask |= 1 << addr;
    }
    if (!mask) continue;
    writeAddrs(_map[d], mask, codes);
    for (uint8_t j = 0; j < DIGITS; j++) {
      const uint16_t pos = posOf(d, j);
      _shown[pos] = _fb[pos];
    }
  }
  _lastUpdateUs = micros() - t0;
}

// ---------------------------------------------------------------------
//  Hardware
// ---------------------------------------------------------------------
void SLO2016Bank::hwClear() {
#if PIN_CLR >= 0
  digitalWrite(PIN_CLR, LOW);
  delayMicroseconds(20);
  digitalWrite(PIN_CLR, HIGH);
  delay(2);
  memset(_shown, ' ', sizeof(_shown));
#else
  forceRefresh();
#endif
  memset(_fb, ' ', sizeof(_fb));
  update();
}

void SLO2016Bank::rawWrite(uint8_t output, uint8_t addr, uint8_t code) {
  if (output >= NUM_DISPLAYS || addr >= DIGITS) return;
  uint8_t codes[DIGITS] = {0};
  codes[addr] = code & 0x7F;
  writeAddrs(output, 1 << addr, codes);
  forceRefresh();   // the frame buffer no longer matches the glass
}

// Shifts a pattern in and reads it back through OUT32. Without STROBE the
// latch stays as it is, so no WR pulses are made.
bool SLO2016Bank::chainTest(uint32_t pattern, uint32_t& readBack) {
#if PIN_SR_OUT >= 0
  for (int i = 31; i >= 0; i--) rawClock((pattern >> i) & 1);   // bit 31 first
  uint32_t r = 0;
  for (int i = 31; i >= 0; i--) {
    waitNs(1000);
    if (digitalRead(PIN_SR_OUT)) r |= 1UL << i;                  // stage 32 = oldest bit
    clockBit(false);                                             // refill with inactive bits
  }
  readBack = r;
  return r == pattern;
#else
  (void)pattern;
  readBack = 0;
  return false;
#endif
}

void SLO2016Bank::identify() {
  for (uint8_t out = 0; out < NUM_DISPLAYS; out++) {
    char txt[8];
    snprintf(txt, sizeof(txt), "Q%02u ", out + 1);
    uint8_t codes[DIGITS];
    for (uint8_t j = 0; j < DIGITS; j++) {
      const uint8_t addr = _digit0Right ? (DIGITS - 1 - j) : j;
      codes[addr] = (uint8_t)txt[j];
    }
    writeAddrs(out, 0x0F, codes);
  }
  forceRefresh();
}

void SLO2016Bank::setPwmFrequency(uint32_t hz) {
#if PIN_BL >= 0
  _pwmHz = hz;
  #if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcChangeFrequency(PIN_BL, hz, BL_PWM_BITS);
  #else
    ledcChangeFrequency(0, hz, BL_PWM_BITS);
  #endif
  setBrightness(_bright);
#else
  (void)hz;
#endif
}

void SLO2016Bank::setBrightness(uint8_t percent) {
#if PIN_BL >= 0
  if (percent > 100) percent = 100;
  if (percent && percent < BL_MIN_PERCENT) percent = BL_MIN_PERCENT;
  _bright = percent;
  const uint32_t maxDuty = (1UL << BL_PWM_BITS) - 1;
  uint32_t duty = (maxDuty * percent) / 100;          // share "visible"
  if (!BL_ACTIVE_LOW) duty = maxDuty - duty;
  #if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(PIN_BL, duty);
  #else
    ledcWrite(0, duty);
  #endif
#else
  (void)percent;
#endif
}

// ---------------------------------------------------------------------
//  Mapping
// ---------------------------------------------------------------------
void SLO2016Bank::resetMap() {
  for (uint8_t i = 0; i < NUM_DISPLAYS; i++) _map[i] = i;
  forceRefresh();
}

void SLO2016Bank::assign(uint8_t display, uint8_t output) {
  if (display >= NUM_DISPLAYS || output >= NUM_DISPLAYS) return;
  for (uint8_t i = 0; i < NUM_DISPLAYS; i++) {
    if (_map[i] == output) { _map[i] = _map[display]; break; }
  }
  _map[display] = output;
  forceRefresh();
}

bool SLO2016Bank::setOrder(const uint8_t outputs[NUM_DISPLAYS]) {
  uint32_t seen = 0;
  for (uint8_t i = 0; i < NUM_DISPLAYS; i++) {
    if (outputs[i] >= NUM_DISPLAYS || (seen & (1UL << outputs[i]))) return false;
    seen |= 1UL << outputs[i];
  }
  memcpy(_map, outputs, NUM_DISPLAYS);
  forceRefresh();
  return true;
}

void SLO2016Bank::loadSettings() {
  Preferences p;
  if (!p.begin("slo2016", true)) return;
  uint8_t m[NUM_DISPLAYS];
  if (p.getBytesLength("map") == NUM_DISPLAYS && p.getBytes("map", m, NUM_DISPLAYS) == NUM_DISPLAYS)
    setOrder(m);
  _digit0Right = p.getBool("rev", DEFAULT_DIGIT0_RIGHT);
  p.end();
  forceRefresh();
}

void SLO2016Bank::saveSettings() {
  Preferences p;
  if (!p.begin("slo2016", false)) return;
  p.putBytes("map", _map, NUM_DISPLAYS);
  p.putBool("rev", _digit0Right);
  p.end();
}
