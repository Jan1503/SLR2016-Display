// Effects that take turns with the weather below the clock: drawn with whole
// characters, since the SLR2016 shows characters, not free pixels. They fill the
// rows from FIRST_ROW down, date and time above stay.
#pragma once
#include <Arduino.h>

#include "Screen.h"

namespace effects {

enum Id : uint8_t { Matrix, Stars, Snake, Fire, Life, Plasma, COUNT };

constexpr uint8_t FIRST_ROW = 2;

const char* name(uint8_t id);           // English, for the web UI
void start(uint8_t id, uint32_t seed);  // from a fresh start
void draw(Screen& screen, uint32_t dtMs);

}  // namespace effects
