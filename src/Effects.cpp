#include "Effects.h"

#include <math.h>

namespace effects {
namespace {

constexpr int W = Screen::COLS;
constexpr int H = Screen::ROWS - FIRST_ROW;
constexpr char BLOCK = '\x7F';   // the SLR2016's checker block

const char* const NAMES[COUNT] = {"Matrix", "Stars", "Snake", "Fire", "Life", "Plasma"};

uint8_t current = Matrix;
char grid[H][W];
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

// ---- Matrix: letters rain down and leave a fading trail ----
struct Drop { float head, speed; int length; };
Drop drops[W];
void restartDrop(Drop& d, bool anywhere) {
  d.head = anywhere ? -unit() * 2 * H : -unit() * H;
  d.speed = 4 + unit() * 9;   // rows per second
  d.length = range(3, 7);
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
constexpr int STARS = 22;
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
constexpr int SNAKE_MAX = 48;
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
  } else if (due(110)) {
    const int n = snakeStep();
    if (n < 0) {
      deadUntil = ms + 1800;
    } else {
      if (grow > 0) { grow--; if (snakeLen < SNAKE_MAX) snakeLen++; }
      memmove(body + 1, body, (snakeLen - 1) * sizeof(body[0]));
      body[0] = n;
      if (n == food) {
        grow += 2;
        if (snakeLen + grow >= SNAKE_MAX || snakeLen + grow >= CELLS - 1) deadUntil = ms + 1800;   // full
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

// ---- Fire: heat rises from the bottom row and cools down ----
uint8_t heat[H][W];
void fireDraw() {
  if (due(70)) {
    for (int x = 0; x < W; x++) heat[H - 1][x] = next() % 4 ? range(150, 255) : range(40, 120);
    for (int y = 0; y < H - 1; y++)
      for (int x = 0; x < W; x++) {
        const int l = heat[y + 1][x > 0 ? x - 1 : x], r = heat[y + 1][x < W - 1 ? x + 1 : x];
        const int below2 = y + 2 < H ? heat[y + 2][x] : heat[y + 1][x];
        const int v = (l + 2 * heat[y + 1][x] + r + below2) / 5 - range(18, 52);
        heat[y][x] = v > 0 ? v : 0;
      }
  }
  static const char RAMP[] = " .:-=+*#%";
  constexpr int STEPS = sizeof(RAMP) - 1;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) grid[y][x] = heat[y][x] > 235 ? BLOCK : RAMP[heat[y][x] * STEPS / 256];
}

// ---- Life: Conway's Game of Life on a wrapped field, starts anew when it gets boring ----
bool alive[H][W];
constexpr int MEMORY = 12;
uint32_t seen[MEMORY];
int generation = 0;
void populate() {
  for (auto& row : alive)
    for (bool& a : row) a = next() % 100 < 35;
  memset(seen, 0, sizeof(seen));
  generation = 0;
}
uint32_t fingerprint() {
  uint32_t h = 2166136261u;
  for (auto& row : alive)
    for (bool a : row) h = (h ^ a) * 16777619u;
  return h;
}
void lifeDraw() {
  if (due(350)) {
    bool nextGen[H][W];
    int population = 0;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        int n = 0;
        for (int dy = -1; dy <= 1; dy++)
          for (int dx = -1; dx <= 1; dx++)
            if ((dx || dy) && alive[(y + dy + H) % H][(x + dx + W) % W]) n++;
        nextGen[y][x] = n == 3 || (n == 2 && alive[y][x]);
        population += nextGen[y][x];
      }
    memcpy(alive, nextGen, sizeof(alive));
    const uint32_t f = fingerprint();
    bool repeats = false;
    for (uint32_t s : seen) repeats |= s == f;
    seen[generation % MEMORY] = f;
    if (repeats || population == 0 || ++generation > 400) populate();
  }
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) grid[y][x] = alive[y][x] ? BLOCK : ' ';
}

// ---- Plasma: overlapping waves, shown as denser and lighter characters ----
void plasmaDraw() {
  static const char RAMP[] = " .:-=+*#%";
  constexpr int STEPS = sizeof(RAMP) - 1;
  const float t = ms / 1000.0f;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const float dx = x - 7.5f + 3 * sinf(t * 0.4f), dy = (y - (H - 1) / 2.0f) * 1.6f;
      const float v = sinf(x * 0.45f + t) + sinf(y * 0.9f - t * 1.3f) + sinf((x + y) * 0.3f + t * 0.7f) +
                      sinf(sqrtf(dx * dx + dy * dy) * 0.7f - t * 1.6f);   // -4 .. 4
      int i = static_cast<int>((v + 4) / 8 * STEPS);
      grid[y][x] = RAMP[i < 0 ? 0 : i >= STEPS ? STEPS - 1 : i];
    }
}

}  // namespace

const char* name(uint8_t id) { return id < COUNT ? NAMES[id] : ""; }

void start(uint8_t id, uint32_t seed) {
  current = id < COUNT ? id : static_cast<uint8_t>(Matrix);
  rnd = seed ? seed : 1;
  ms = stepMs = 0;
  clearGrid();
  switch (current) {
    case Matrix: matrixStart(); break;
    case Stars:  starsStart(); break;
    case Snake:  hatch(); break;
    case Fire:   memset(heat, 0, sizeof(heat)); break;
    case Life:   populate(); break;
    default: break;
  }
}

void draw(Screen& screen, uint32_t dtMs) {
  if (dtMs > 200) dtMs = 200;   // after a pause no jump
  ms += dtMs;
  switch (current) {
    case Matrix:   matrixDraw(dtMs); break;
    case Stars:    starsDraw(dtMs); break;
    case Snake:    snakeDraw(); break;
    case Fire:     fireDraw(); break;
    case Life:     lifeDraw(); break;
    case Plasma:   plasmaDraw(); break;
  }
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) screen.put((FIRST_ROW + y) * W + x, grid[y][x], false);
}

}  // namespace effects
