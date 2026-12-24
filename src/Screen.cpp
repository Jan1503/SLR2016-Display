#include "Screen.h"

#include "config.h"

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
// Decrypt: every changed cell scrambles at once and locks in at its own random moment
constexpr char NOISE[] = "#$%&*+/<=>?@\\^~!0123456789";
constexpr uint8_t NOISE_LEN = sizeof(NOISE) - 1;

int drumIndex(char c) {
  for (uint8_t i = 0; i < DRUM_LEN; i++)
    if (DRUM[i] == c) return i;
  return -1;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

// Text for the glass: UTF-8 umlauts and a few more become the SLR2016's own
// characters (codes below 32), the rest it cannot show becomes '?'.
void toGlass(const char* in, char* out, size_t size) {
  size_t n = 0;
  auto add = [&](const char* s) { while (*s && n + 1 < size) out[n++] = *s++; };
  auto code = [&](char c) { if (n + 1 < size) out[n++] = c; };
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(in); *p && n + 1 < size;) {
    if (*p < 0x80) { out[n++] = (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p; p++; continue; }
    if (p[0] == 0xC3 && p[1]) {
      switch (p[1]) {
        case 0x84: code(GLYPH_AE_BIG); break;    case 0xA4: code(GLYPH_AE); break;
        case 0x96: code(GLYPH_OE_BIG); break;    case 0xB6: code(GLYPH_OE); break;
        case 0x9C: code(GLYPH_UE_BIG); break;    case 0xBC: code(GLYPH_UE); break;
        case 0x9F: code(GLYPH_SZ); break;
        default: {   // accented letters lose their accent
          const uint8_t c = p[1];
          if (c >= 0xA0 && c <= 0xA5) code('a');
          else if (c == 0xA7) code('c');
          else if (c >= 0xA8 && c <= 0xAB) code('e');
          else if (c >= 0xAC && c <= 0xAF) code('i');
          else if (c == 0xB1) code('n');
          else if (c >= 0xB2 && c <= 0xB5) code('o');
          else if (c >= 0xB9 && c <= 0xBB) code('u');
          else if (c >= 0x80 && c <= 0x83) code('A');
          else if (c >= 0x88 && c <= 0x8B) code('E');
          else add("?");
        }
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
    if (p[0] == 0xE2 && p[1] == 0x80 && p[2]) {   // typographic quotes, dashes and the ellipsis
      const uint8_t c = p[2];
      if (c == 0x9C || c == 0x9D || c == 0x9E) code('"');
      else if (c == 0x98 || c == 0x99 || c == 0x9A) code('\'');
      else if (c >= 0x90 && c <= 0x95) code('-');
      else if (c == 0xA6) add("...");
      else add("?");
      p += 3;
      continue;
    }
    if (p[0] == 0xC2 && (p[1] == 0xAB || p[1] == 0xBB)) { code('"'); p += 2; continue; }   // guillemets
    if (p[0] == 0xC2 && p[1] == 0xA0) { code(' '); p += 2; continue; }                     // no-break space
    add("?");                                                           // skip the sequence
    p++;
    while ((*p & 0xC0) == 0x80) p++;
  }
  out[n] = 0;
}


uint8_t wrapText(const char* text, char (*lines)[Screen::COLS + 1], uint8_t maxLines) {
  uint8_t n = 0;
  const char* p = text;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    if (n == maxLines) return maxLines + 1;
    // take as many words as fit; a word longer than a row is cut
    size_t take = 0, lastSpace = 0;
    while (p[take] && p[take] != '\n' && take < Screen::COLS) {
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
  return n;
}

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
  const bool scramble = decrypt_ && !ring_[pos];
  steps_[pos] = scramble ? 6 + esp_random() % 30 : maxSteps(from, c);   // 0.25 .. 1.4 s
  if (idle && scramble) {
    due_[pos] = millis();
  } else if (idle) {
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
  uint8_t n = wrapText(text, lines, ROWS);
  if (n > ROWS) n = ROWS;   // too long: the start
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
char Screen::flapBefore(char target, uint8_t k, bool digitRing, uint16_t cell) const {
  if (digitRing) return '0' + ((target - '0' - k) % 10 + 10) % 10;
  if (decrypt_) return NOISE[(k * 37 + cell * 11 + static_cast<uint8_t>(target)) % NOISE_LEN];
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
      if (steps_[i]) c = flapBefore(target_[i], steps_[i], ring_[i], i);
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
