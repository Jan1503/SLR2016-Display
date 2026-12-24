// What the 16 x 8 characters should show, with an optional split-flap effect:
// a changed digit runs through the flaps that come before the new character,
// like the drums of an old departure board. Digits only turn through 0-9.
// "Decrypt" instead shows random characters a while before a letter settles.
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
  void setDecrypt(bool on) { decrypt_ = on; }   // with the flap effect on: noise instead of flaps
  bool flap() const { return flap_; }
  void tick();               // advances the flaps and writes to the glass
  void finish();             // all cells at once to their target

private:
  static uint8_t maxSteps(char from, char to);
  char flapBefore(char target, uint8_t k, bool digitRing, uint16_t cell) const;

  SLO2016Bank* bank_ = nullptr;
  char     target_[CELLS];
  char     shown_[CELLS];    // what the animation shows right now
  uint8_t  steps_[CELLS] = {0};
  uint32_t due_[CELLS] = {0};
  bool     ring_[CELLS] = {false};
  bool     flap_ = true;
  bool     decrypt_ = false;
};

// UTF-8 to the SLR2016's characters: umlauts, ß and °C/°F become its own codes below 32
void toGlass(const char* in, char* out, size_t size);
// Word-wraps into lines of at most COLS; returns the number of lines, maxLines + 1 if it does not fit
uint8_t wrapText(const char* text, char (*lines)[Screen::COLS + 1], uint8_t maxLines);
