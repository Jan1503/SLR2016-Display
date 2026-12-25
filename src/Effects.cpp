#include "Effects.h"

#include <math.h>
#include <time.h>

#include "Quotes.h"
#include "Settings.h"
#include "Weather.h"
#include "config.h"

namespace effects {
namespace {

constexpr int W = Screen::COLS;
constexpr int H = Screen::ROWS - FIRST_ROW;
constexpr char BLOCK = '\x7F';   // the SLR2016's checker block

const char* const NAMES[COUNT] = {"Word clock", "Quotes", "Forecast", "Wave",
                                  "Typewriter", "Matrix", "Stars",  "Snake"};

uint8_t current = WordClock;
char grid[H][W];
bool animate = false;   // words flip in (split-flap or decrypt), pictures change at once
uint32_t ms = 0;        // time since the start of the effect
uint32_t stepMs = 0;    // next step of the stepped effects

// xorshift: small and good enough for pictures
uint32_t rnd = 1;
uint32_t next() {
  rnd ^= rnd << 13;
  rnd ^= rnd >> 17;
  rnd ^= rnd << 5;
  return rnd;
}
int range(int lo, int hi) { return lo + static_cast<int>(next() % static_cast<uint32_t>(hi - lo + 1)); }
float unit() { return (next() & 0xFFFF) / 65535.0f; }
char letter() {
  static const char SET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789$%&*+<>=?";
  return SET[next() % (sizeof(SET) - 1)];
}
void clearGrid() { memset(grid, ' ', sizeof(grid)); }

bool due(uint32_t periodMs) {
  if ((int32_t)(ms - stepMs) < 0) return false;
  stepMs = ms + periodMs;
  return true;
}

void putText(int row, int col, const char* s) {
  for (; *s && col < W; s++, col++)
    if (row >= 0 && row < H && col >= 0) grid[row][col] = *s;
}
void putCentred(int row, const char* s) { putText(row, (W - static_cast<int>(strlen(s))) / 2, s); }

bool localTime(tm& t) {
  time_t now = time(nullptr);
  localtime_r(&now, &t);
  return t.tm_year + 1900 >= 2025;
}

// Lines centred, the block centred in the rows top .. top + rows
void putBlock(const char* text, int top, int rows) {
  char lines[H + 1][W + 1];
  uint8_t n = wrapText(text, lines, rows);
  if (n > rows) n = rows;
  const int first = top + (rows - n) / 2;
  for (int i = 0; i < n; i++) putCentred(first + i, lines[i]);
}

// ---- Word clock: the time in words, flipping in when it changes ----
const char* const HOURS_DE[] = {"ZW" "\x17" "LF", "EINS", "ZWEI", "DREI", "VIER", "F" "\x19" "NF",
                                "SECHS", "SIEBEN", "ACHT", "NEUN", "ZEHN", "ELF"};
const char* const HOURS_EN[] = {"TWELVE", "ONE", "TWO",   "THREE", "FOUR",  "FIVE",
                                "SIX",    "SEVEN", "EIGHT", "NINE", "TEN", "ELEVEN"};
int shownMinute = -1;

void wordClockText(const tm& t, char* out, size_t size) {
  const bool de = settings.german;
  int m = t.tm_min, h = t.tm_hour;
  // in between the five-minute steps: "just after" the one before, "almost" the next one
  const int rest = m % 5;
  const char* lead = rest == 0 ? "" : rest <= 2 ? (de ? "KURZ NACH " : "JUST AFTER ") : (de ? "GLEICH " : "ALMOST ");
  int step = (rest <= 2 ? m - rest : m - rest + 5) / 5;   // 0 .. 12
  if (step == 12) { step = 0; h++; }
  const int hNext = (h + 1) % 12, hNow = h % 12;
  const char* hourNow = de ? HOURS_DE[hNow] : HOURS_EN[hNow];
  const char* hourNext = de ? HOURS_DE[hNext] : HOURS_EN[hNext];
  char body[48];
  if (de) {
    static const char* const FORM[12] = {"%s UHR", "F" "\x19" "NF NACH %s", "ZEHN NACH %s", "VIERTEL NACH %s",
                                         "ZWANZIG NACH %s", "F" "\x19" "NF VOR HALB %s", "HALB %s",
                                         "F" "\x19" "NF NACH HALB %s", "ZWANZIG VOR %s", "VIERTEL VOR %s",
                                         "ZEHN VOR %s", "F" "\x19" "NF VOR %s"};
    const char* hour = step <= 4 ? hourNow : hourNext;
    if (step == 0 && hNow == 1) hour = "EIN";   // "ein Uhr", not "eins Uhr"
    snprintf(body, sizeof(body), FORM[step], hour);
    snprintf(out, size, "ES IST %s%s", lead, body);
  } else {
    static const char* const FORM[12] = {"%s O'CLOCK", "FIVE PAST %s", "TEN PAST %s", "QUARTER PAST %s",
                                         "TWENTY PAST %s", "TWENTY-FIVE PAST %s", "HALF PAST %s",
                                         "TWENTY-FIVE TO %s", "TWENTY TO %s", "QUARTER TO %s", "TEN TO %s",
                                         "FIVE TO %s"};
    snprintf(body, sizeof(body), FORM[step], step <= 6 ? hourNow : hourNext);
    snprintf(out, size, "IT IS %s%s", lead, body);
  }
}

void wordClockDraw() {
  tm t;
  if (!localTime(t)) {
    if (shownMinute != -2) { clearGrid(); putCentred(2, "--:--"); shownMinute = -2; }
    return;
  }
  if (t.tm_min == shownMinute) return;
  shownMinute = t.tm_min;
  char text[80];
  wordClockText(t, text, sizeof(text));
  clearGrid();
  putBlock(text, 0, H);
}

// ---- Quotes: a saying flips in like a departure board ----
void quotesStart() {
  clearGrid();
  quotes::Quote q;
  if (!quotes::take(q)) {
    putBlock(settings.german ? "Noch kein Spruch geladen" : "No saying loaded yet", 0, H);
    return;
  }
  if (!q.author[0]) { putBlock(q.text, 0, H); return; }
  putBlock(q.text, 0, H - 1);
  char line[48];
  snprintf(line, sizeof(line), "- %s", q.author);
  putText(H - 1, W - static_cast<int>(strlen(line)), line);
}

// ---- Forecast: temperature curve and chance of rain for the next 16 hours ----
// A row holds three heights: '_' low, '-' middle, '`' high.
constexpr char SUB[3] = {'_', '-', '`'};
int revealCols = 0;   // the curve is drawn from left to right

void forecastDraw() {
  const weather::Data w = weather::get();
  clearGrid();
  if (!w.valid) { putBlock(settings.german ? "Wetter l" GLYPH_STR_AE "dt" : "Loading weather", 0, H); return; }
  int lo = 127, hi = -128, rain = 0;
  for (int i = 0; i < weather::Data::HOURS; i++) {
    lo = min<int>(lo, w.hourT[i]);
    hi = max<int>(hi, w.hourT[i]);
    rain = max<int>(rain, w.hourRain[i]);
  }
  char line[40];
  snprintf(line, sizeof(line), "%d/%d" GLYPH_STR_DEG_C " %s %d%%", lo, hi, settings.german ? "Regen" : "Rain", rain);
  if (strlen(line) > W) snprintf(line, sizeof(line), "%d/%d" GLYPH_STR_DEG_C " %d%%", lo, hi, rain);   // frost and rain
  putCentred(0, line);
  if (due(45) && revealCols < W) revealCols++;
  constexpr int CURVE_ROWS = 3, LEVELS = CURVE_ROWS * 3;
  for (int c = 0; c < revealCols && c < weather::Data::HOURS; c++) {
    const int level = hi == lo ? LEVELS / 2 : (w.hourT[c] - lo) * (LEVELS - 1) / (hi - lo);
    grid[CURVE_ROWS - level / 3][c] = SUB[level % 3];
    const uint8_t r = w.hourRain[c];
    grid[4][c] = r < 10 ? ' ' : r < 35 ? '.' : r < 65 ? ':' : '|';
    if (c % 4 == 0) {
      snprintf(line, sizeof(line), "%02d", (w.firstHour + c) % 24);
      putText(5, c, line);
    }
  }
}

// ---- Wave: a line sways across the rows like on an oscilloscope ----
void waveDraw() {
  clearGrid();
  constexpr int LEVELS = H * 3;
  const float t = ms / 1000.0f;
  const float swing = 0.65f + 0.35f * sinf(t * 0.37f);
  int lastRow = -1;
  for (int x = 0; x < W; x++) {
    const float v = sinf(x * 0.42f + t * 2.1f) * swing + 0.35f * sinf(x * 1.1f - t * 3.3f);   // about -1.35 .. 1.35
    int level = static_cast<int>(lroundf((v / 1.35f + 1) / 2 * (LEVELS - 1)));
    level = level < 0 ? 0 : level >= LEVELS ? LEVELS - 1 : level;
    const int row = H - 1 - level / 3;
    grid[row][x] = SUB[level % 3];
    if (lastRow >= 0)   // steep: join the rows in between
      for (int r = min(row, lastRow) + 1; r < max(row, lastRow); r++) grid[r][x] = '|';
    lastRow = row;
  }
}

// ---- Typewriter: the weather as a sentence, typed letter by letter ----
char typed[H][W + 1];
int typeLines = 0, typeCount = 0, typeTotal = 0;

void typewriterStart() {
  const weather::Data w = weather::get();
  const bool de = settings.german;
  char text[200] = "";
  if (!w.valid) {
    strlcpy(text, de ? "Das Wetter l" GLYPH_STR_AE "dt noch." : "The weather is still loading.", sizeof(text));
  } else {
    // as many sentences as fit
    char part[3][80];
    snprintf(part[0], sizeof(part[0]), de ? "Jetzt %.0f" GLYPH_STR_DEG_C ", %s." : "Now %.0f" GLYPH_STR_DEG_C ", %s.",
             w.temp, weather::describe(w.code, de));
    snprintf(part[1], sizeof(part[1]),
             de ? "Heute %d bis %d" GLYPH_STR_DEG_C ", Regen %u%%." : "Today %d to %d" GLYPH_STR_DEG_C ", rain %u%%.",
             w.days[0].tMin, w.days[0].tMax, w.days[0].rainPct);
    snprintf(part[2], sizeof(part[2]),
             de ? "Morgen %s, %d bis %d" GLYPH_STR_DEG_C "." : "Tomorrow %s, %d to %d" GLYPH_STR_DEG_C ".",
             weather::describe(w.days[1].code, de), w.days[1].tMin, w.days[1].tMax);
    for (auto& p : part) {
      char test[300], lines[H + 1][W + 1];
      snprintf(test, sizeof(test), "%s%s%s", text, text[0] ? " " : "", p);
      if (wrapText(test, lines, H) <= H) strlcpy(text, test, sizeof(text));
    }
  }
  char lines[H + 1][W + 1];
  typeLines = wrapText(text, lines, H);
  if (typeLines > H) typeLines = H;
  typeTotal = 0;
  for (int i = 0; i < typeLines; i++) {
    strlcpy(typed[i], lines[i], sizeof(typed[i]));
    typeTotal += strlen(typed[i]) + 1;   // + 1: the step to the next line
  }
  typeCount = 0;
}

void typewriterDraw() {
  if (typeCount < typeTotal && due(0)) {
    typeCount++;
    // the letter just typed: a little uneven, longer after a full stop or comma
    int left = typeCount, row = 0;
    while (row < typeLines && left > static_cast<int>(strlen(typed[row])) + 1) left -= strlen(typed[row++]) + 1;
    const char last = row < typeLines && left > 0 && left <= static_cast<int>(strlen(typed[row])) ? typed[row][left - 1] : ' ';
    stepMs = ms + (last == '.' ? 450 : last == ',' ? 250 : range(55, 140));
  }
  clearGrid();
  int left = typeCount, row = 0, col = 0;
  for (; row < typeLines; row++) {
    const int len = strlen(typed[row]);
    if (left <= len) {
      for (int c = 0; c < left; c++) grid[row][c] = typed[row][c];
      col = left;
      break;
    }
    putText(row, 0, typed[row]);
    left -= len + 1;
    if (left < 0) left = 0;
  }
  if (row >= typeLines) { row = typeLines - 1; col = row >= 0 ? strlen(typed[row]) : 0; }
  const bool done = typeCount >= typeTotal;
  if ((!done || (ms / 500) % 2) && row >= 0 && col < W) grid[row][col] = BLOCK;   // the cursor
}

// ---- Matrix: letters rain down and leave a fading trail ----
struct Drop { float head, speed; int length; };
Drop drops[W];
void restartDrop(Drop& d, bool anywhere) {
  d.head = anywhere ? -unit() * 2 * H : -unit() * H;
  d.speed = 3 + unit() * 7;   // rows per second
  d.length = range(2, 5);
}
void matrixStart() {
  for (Drop& d : drops) restartDrop(d, true);
}
void matrixDraw(uint32_t dt) {
  for (int x = 0; x < W; x++) {
    Drop& d = drops[x];
    const int before = static_cast<int>(floorf(d.head));
    d.head += d.speed * dt / 1000.0f;
    const int head = static_cast<int>(floorf(d.head));
    for (int y = before + 1; y <= head; y++)
      if (y >= 0 && y < H) grid[y][x] = letter();   // a new letter where the head enters
    for (int y = 0; y < H; y++) {
      const int behind = head - y;
      if (behind < 0 || behind > d.length) grid[y][x] = ' ';
      else if (behind == d.length) grid[y][x] = '.';
      else if (behind > 0 && next() % 40 == 0) grid[y][x] = letter();   // the trail flickers
    }
    if (head - d.length > H) restartDrop(d, false);
  }
}

// ---- Stars: flight through a field of stars ----
struct Star { float x, y, z; };
constexpr int STARS = 18;
Star stars[STARS];
void restartStar(Star& s, bool anywhere) {
  s.x = unit() * 2 - 1;
  s.y = unit() * 2 - 1;
  s.z = anywhere ? 0.1f + unit() * 0.9f : 1;
}
void starsStart() {
  for (Star& s : stars) restartStar(s, true);
}
void starsDraw(uint32_t dt) {
  clearGrid();
  for (Star& s : stars) {
    s.z -= 0.45f * dt / 1000.0f;
    const int x = static_cast<int>(lroundf(s.x / s.z * W / 2 + (W - 1) / 2.0f));
    const int y = static_cast<int>(lroundf(s.y / s.z * H / 2 + (H - 1) / 2.0f));
    if (s.z < 0.05f || x < 0 || x >= W || y < 0 || y >= H) { restartStar(s, false); continue; }
    grid[y][x] = s.z > 0.66f ? '.' : s.z > 0.33f ? '+' : '*';
  }
}

// ---- Snake: finds its way to the food, grows and starts again ----
constexpr int CELLS = W * H;
constexpr int SNAKE_MAX = 40;
uint8_t body[SNAKE_MAX];   // cells, head first
int snakeLen = 0, grow = 0, food = 0;
uint32_t deadUntil = 0;    // > 0: blinks, then hatches again
uint8_t from[CELLS], queue[CELLS];

bool onSnake(int cell, bool withTail) {
  for (int i = 0; i < snakeLen - (withTail ? 0 : 1); i++)
    if (body[i] == cell) return true;
  return false;
}
int neighbour(int cell, int dir) {
  const int x = cell % W, y = cell / W;
  switch (dir) {
    case 0: return x + 1 < W ? cell + 1 : -1;
    case 1: return y + 1 < H ? cell + W : -1;
    case 2: return x > 0 ? cell - 1 : -1;
    default: return y > 0 ? cell - W : -1;
  }
}
void placeFood() {
  do food = range(0, CELLS - 1); while (onSnake(food, true));
}
void hatch() {
  snakeLen = 3;
  grow = 0;
  const int start = range(1, H - 2) * W + range(3, W - 4);
  for (int i = 0; i < snakeLen; i++) body[i] = start - i;
  placeFood();
  deadUntil = 0;
}
int snakeStep() {   // breadth-first search to the food, otherwise any free cell
  memset(from, 0xFF, sizeof(from));
  int head = 0, tail = 0;
  queue[tail++] = body[0];
  from[body[0]] = body[0];
  while (head < tail) {
    const int c = queue[head++];
    if (c == food) {
      int n = c;
      while (from[n] != body[0]) n = from[n];
      return n;
    }
    const int first = range(0, 3);   // so it does not always take the same turns
    for (int k = 0; k < 4; k++) {
      const int n = neighbour(c, (first + k) & 3);
      if (n < 0 || from[n] != 0xFF || onSnake(n, false)) continue;
      from[n] = c;
      queue[tail++] = n;
    }
  }
  for (int d = 0; d < 4; d++) {
    const int n = neighbour(body[0], d);
    if (n >= 0 && !onSnake(n, false)) return n;
  }
  return -1;
}
void snakeDraw() {
  if (deadUntil) {
    if ((int32_t)(ms - deadUntil) >= 0) hatch();
  } else if (due(130)) {
    const int n = snakeStep();
    if (n < 0) {
      deadUntil = ms + 1800;
    } else {
      if (grow > 0) { grow--; if (snakeLen < SNAKE_MAX) snakeLen++; }
      memmove(body + 1, body, (snakeLen - 1) * sizeof(body[0]));
      body[0] = n;
      if (n == food) {
        grow += 2;
        if (snakeLen + grow >= SNAKE_MAX) deadUntil = ms + 1800;   // full
        else placeFood();
      }
    }
  }
  clearGrid();
  const bool visible = !deadUntil || (ms / 200) % 2;
  if (!deadUntil) grid[food / W][food % W] = '*';
  if (visible)
    for (int i = snakeLen - 1; i >= 0; i--) grid[body[i] / W][body[i] % W] = i ? 'o' : '@';
}

}  // namespace

const char* name(uint8_t id) { return id < COUNT ? NAMES[id] : ""; }

bool ready(uint8_t id) {
  switch (id) {
    case Forecast:
    case Typewriter: return weather::get().valid;
    case WordClock: { tm t; return localTime(t); }
    default: return true;   // Quotes: says so on the glass if nothing came yet
  }
}

void start(uint8_t id, uint32_t seed) {
  current = id < COUNT ? id : static_cast<uint8_t>(WordClock);
  rnd = seed ? seed : 1;
  ms = stepMs = 0;
  animate = current == WordClock || current == Quotes;
  clearGrid();
  switch (current) {
    case WordClock:  shownMinute = -1; break;
    case Quotes:     quotesStart(); break;
    case Forecast:   revealCols = 0; break;
    case Typewriter: typewriterStart(); break;
    case Matrix:     matrixStart(); break;
    case Stars:      starsStart(); break;
    case Snake:      hatch(); break;
    default: break;
  }
}

void draw(Screen& screen, uint32_t dtMs) {
  if (dtMs > 200) dtMs = 200;   // after a pause no jump
  ms += dtMs;
  switch (current) {
    case WordClock:  wordClockDraw(); break;
    case Quotes:     break;   // stays as it flipped in
    case Forecast:   forecastDraw(); break;
    case Wave:       waveDraw(); break;
    case Typewriter: typewriterDraw(); break;
    case Matrix:     matrixDraw(dtMs); break;
    case Stars:      starsDraw(dtMs); break;
    case Snake:      snakeDraw(); break;
  }
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) screen.put((FIRST_ROW + y) * W + x, grid[y][x], animate);
}

}  // namespace effects
