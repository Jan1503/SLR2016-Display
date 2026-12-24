// What the 16 x 8 characters should show, with an optional split-flap effect:
// a changed digit runs through the flaps that come before the new character,
// like the drums of an old departure board. Digits only turn through 0-9.
#pragma once
#include <Arduino.h>

#include "SLO2016Bank.h"

class Screen {
public:
  static constexpr uint16_t COLS = SLO2016Bank::COLS;
  static constexpr uint16_t ROWS = SLO2016Bank::ROWS;
  static constexpr uint16_t CELLS = SLO2016Bank::NUM_CHARS;

  void begin(SLO2016Bank* bank) {
    bank_ = bank;
    memset(target_, ' ', sizeof(target_));
    memset(shown_, ' ', sizeof(shown_));
  }

  // ---- Target content ----
  void clear();
  // animate = false: the cell changes at once, also with the flap effect on (tickers)
  void put(uint16_t pos, char c, bool animate = true);
  void setRow(uint8_t row, const char* s, int8_t align = -1, bool animate = true);  // -1 left, 0 centre, 1 right
  // Word-wraps text over the rows and centres the block vertically
  void setWrapped(const char* text);
  const char* target() const { return target_; }   // CELLS characters, not terminated

  // ---- Animation ----
  void setFlap(bool on) { flap_ = on; }
  bool flap() const { return flap_; }
  void tick();               // advances the flaps and writes to the glass
  void finish();             // all cells at once to their target

private:
  static uint8_t maxSteps(char from, char to);
  static char flapBefore(char target, uint8_t k, bool digitRing);

  SLO2016Bank* bank_ = nullptr;
  char     target_[CELLS];
  char     shown_[CELLS];    // what the animation shows right now
  uint8_t  steps_[CELLS] = {0};
  uint32_t due_[CELLS] = {0};
  bool     ring_[CELLS] = {false};
  bool     flap_ = true;
};
