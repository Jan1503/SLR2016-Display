#include "Screen.h"

namespace {

// The flaps of one drum, in order. Characters not on the drum flip a few
// random flaps and then show up.
constexpr char DRUM[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:;-+/%!?'()";
constexpr uint8_t DRUM_LEN = sizeof(DRUM) - 1;
constexpr uint8_t MAX_FLAPS = 14;      // a cell never flips longer than this
constexpr uint8_t OFF_DRUM_FLAPS = 6;
constexpr uint32_t FLAP_MS = 40;       // one flap
constexpr uint32_t WAVE_COL_MS = 15;   // start delay per column ...
constexpr uint32_t WAVE_ROW_MS = 30;   // ... and per row: the change runs over the board

int drumIndex(char c) {
  for (uint8_t i = 0; i < DRUM_LEN; i++)
    if (DRUM[i] == c) return i;
  return -1;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

void Screen::clear() {
  for (uint16_t i = 0; i < CELLS; i++) put(i, ' ');
}

void Screen::put(uint16_t pos, char c, bool animate) {
  if (pos >= CELLS || target_[pos] == c) return;
  target_[pos] = c;
  if (!flap_ || !animate) {
    steps_[pos] = 0;
    return;
  }
  const char from = shown_[pos];
  ring_[pos] = isDigit(from) && isDigit(c);
  const bool idle = steps_[pos] == 0;
  steps_[pos] = maxSteps(from, c);
  if (idle) {
    const uint16_t row = pos / COLS, col = pos % COLS;
    due_[pos] = millis() + col * WAVE_COL_MS + row * WAVE_ROW_MS;
  }
}

void Screen::setRow(uint8_t row, const char* s, int8_t align, bool animate) {
  if (row >= ROWS) return;
  char line[COLS];
  memset(line, ' ', COLS);
  size_t len = strlen(s);
  if (len > COLS) len = COLS;
  uint16_t start = 0;
  if (align == 0) start = (COLS - len) / 2;
  else if (align > 0) start = COLS - len;
  memcpy(line + start, s, len);
  for (uint16_t c = 0; c < COLS; c++) put(row * COLS + c, line[c], animate);
}

void Screen::setWrapped(const char* text) {
  char lines[ROWS][COLS + 1];
  uint8_t n = 0;
  const char* p = text;
  while (*p && n < ROWS) {
    while (*p == ' ') p++;
    if (!*p) break;
    // take as many words as fit; a word longer than a row is cut
    size_t take = 0, lastSpace = 0;
    while (p[take] && p[take] != '\n' && take < COLS) {
      if (p[take] == ' ') lastSpace = take;
      take++;
    }
    if (p[take] && p[take] != '\n' && p[take] != ' ' && lastSpace) take = lastSpace;
    memcpy(lines[n], p, take);
    lines[n][take] = 0;
    while (take && lines[n][take - 1] == ' ') lines[n][--take] = 0;
    n++;
    p += take;
    if (*p == '\n') p++;
  }
  const uint8_t top = (ROWS - n) / 2;
  for (uint8_t r = 0; r < ROWS; r++)
    setRow(r, (r >= top && r < top + n) ? lines[r - top] : "", 0);
}

uint8_t Screen::maxSteps(char from, char to) {
  if (from == to) return 0;
  if (isDigit(from) && isDigit(to)) return (to - from + 10) % 10;
  const int a = drumIndex(from), b = drumIndex(to);
  if (b < 0) return OFF_DRUM_FLAPS;
  const uint8_t dist = a < 0 ? MAX_FLAPS : (b - a + DRUM_LEN) % DRUM_LEN;
  return dist < MAX_FLAPS ? dist : MAX_FLAPS;
}

// The flap k positions before the target
char Screen::flapBefore(char target, uint8_t k, bool digitRing) {
  if (digitRing) return '0' + ((target - '0' - k) % 10 + 10) % 10;
  const int b = drumIndex(target);
  if (b < 0) return DRUM[1 + (k * 7 + target) % (DRUM_LEN - 1)];
  return DRUM[(b - k + DRUM_LEN * 2) % DRUM_LEN];
}

void Screen::tick() {
  const uint32_t now = millis();
  for (uint16_t i = 0; i < CELLS; i++) {
    char c = target_[i];
    if (steps_[i]) {
      if ((int32_t)(now - due_[i]) >= 0) {
        steps_[i]--;
        due_[i] = now + FLAP_MS;
      }
      if (steps_[i]) c = flapBefore(target_[i], steps_[i], ring_[i]);
    }
    shown_[i] = c;
    if (bank_) bank_->setChar(i, c);
  }
  if (bank_) bank_->update();
}

void Screen::finish() {
  memset(steps_, 0, sizeof(steps_));
  tick();
}
