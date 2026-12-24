// Sayings for the quote board: German quotations and Confucius from
// zitat-service.de, Chuck Norris facts (English) from chucknorris.io, and the
// user's own lines. A task of its own keeps one of each online source ready;
// only those that fit the rows below the clock are kept.
#pragma once
#include <Arduino.h>

namespace quotes {

enum Source : uint8_t { German, Confucius, Chuck, Own, SOURCES };

constexpr uint8_t ROWS = 6;   // rows below the clock

struct Quote {
  char text[200];     // for the glass (toGlass done)
  char author[40];    // for the glass, may be empty
};

void begin();
bool take(Quote& q);          // a ready saying from one of the chosen sources
const char* status();         // for the web UI

}  // namespace quotes
