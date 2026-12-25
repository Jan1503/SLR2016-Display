// Driver for 32 SLR2016/SLO2016 on a shared data and address bus.
// The WR input of each display is wired to one output of a UCN5833A.
//
// "Output k" (0..31) is the number of clocks that follow the active bit,
// which is usually OUT(k+1) on the UCN5833A. Which display hangs on which
// output is found with identify() and stored with saveSettings().
#pragma once
#include <Arduino.h>
#include "config.h"

class SLO2016Bank {
public:
  static constexpr uint8_t  NUM_DISPLAYS = 32;
  static constexpr uint8_t  DIGITS       = 4;
  static constexpr uint16_t NUM_CHARS    = NUM_DISPLAYS * DIGITS;
  static constexpr uint16_t COLS         = DISPLAYS_PER_ROW * DIGITS;
  static constexpr uint16_t ROWS         = NUM_ROWS;

  bool begin();

  // ---- Frame buffer (shown by update()) ----
  void clear();                                       // all spaces
  void setChar(uint16_t pos, char c);                 // with character mapping
  void setRaw(uint16_t pos, uint8_t code);            // code 0..127 as is
  uint16_t print(uint16_t pos, const char* s);        // returns the next position
  void printRow(uint8_t row, const char* s, int8_t align = -1); // -1 left, 0 centre, 1 right

  void update();          // writes only the characters that changed
  void forceRefresh();    // rewrite everything on the next update()

  // ---- Hardware ----
  void hwClear();                                     // CLR pin or spaces
  void rawWrite(uint8_t output, uint8_t addr, uint8_t code);
  void identify();                                    // shows "Qnn " on every output
  bool chainTest(uint32_t pattern, uint32_t& readBack); // read back through OUT32
  void setBrightness(uint8_t percent);                // only with PIN_BL
  void setPwmFrequency(uint32_t hz);                  // BLANK dimming frequency
  uint32_t pwmFrequency() const { return _pwmHz; }

  // ---- Logical display -> output ----
  uint8_t getMap(uint8_t display) const { return _map[display]; }
  void    assign(uint8_t display, uint8_t output);    // swaps, stays unique
  bool    setOrder(const uint8_t outputs[NUM_DISPLAYS]); // false if not a permutation
  void    resetMap();
  bool    digitReversed() const { return _digit0Right; }
  void    setDigitReversed(bool r) { _digit0Right = r; forceRefresh(); }
  void    loadSettings();
  void    saveSettings();

  uint32_t lastUpdateMicros() const { return _lastUpdateUs; }

private:
  static uint8_t encode(char c);
  inline void waitNs(uint32_t ns) const;
  inline void clockBit(bool active);
  inline void rawClock(bool level);
  inline void strobe();
  inline void setBus(uint8_t addr, uint8_t code);
  inline void oeActive(bool on);
  void selectOutput(uint8_t k);   // shift register: active bit at stage k
  void releaseOutput(uint8_t k);  // shift the active bit out again
  void writeAddrs(uint8_t output, uint8_t addrMask, const uint8_t codes[DIGITS]);
  uint16_t posOf(uint8_t display, uint8_t digit) const;

  uint8_t  _fb[NUM_CHARS];
  uint8_t  _shown[NUM_CHARS];     // 0xFF = unknown
  uint8_t  _map[NUM_DISPLAYS];
  bool     _digit0Right = DEFAULT_DIGIT0_RIGHT;
  uint32_t _cpuMHz = 240;
  uint32_t _mClk = 0, _mData = 0, _mStrobe = 0, _mOE = 0;
  uint32_t _mD[7] = {0}, _mA[2] = {0};
  uint32_t _lastUpdateUs = 0;
  static constexpr uint32_t REFRESH_STEP_US = 250000;   // one display every 250 ms: all in 8 s
  uint32_t _refreshDueUs = 0;
  uint8_t  _refreshNext = 0;
  uint32_t _pwmHz = BL_PWM_FREQ;
  uint8_t  _bright = 100;
};
