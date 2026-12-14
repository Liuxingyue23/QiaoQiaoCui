#include "UIRenderer.h"

#include <M5Unified.h>
#include <string.h>

namespace UI {

uint16_t buf[135][240];

static const uint16_t PAL[16] = {
    4326, 14563, 65194, 64771, 65397, 64424, 65534, 9910,
    5234, 24965, 2148, 19086, 36119, 34773, 64300, 10666};

// 3x5 pixel font. Each row is 3 bits, bit2 = leftmost column.
static const uint8_t FONT_DIG[10][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
    {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2},
    {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};

static const uint8_t FONT_LET[26][5] = {
    {7, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {7, 4, 4, 4, 7}, {6, 5, 5, 5, 6},
    {7, 4, 6, 4, 7}, {7, 4, 6, 4, 4}, {7, 4, 5, 5, 7}, {5, 5, 7, 5, 5},
    {7, 2, 2, 2, 7}, {1, 1, 1, 5, 7}, {5, 5, 6, 5, 5}, {4, 4, 4, 4, 7},
    {5, 7, 7, 5, 5}, {6, 5, 5, 5, 5}, {7, 5, 5, 5, 7}, {7, 5, 7, 4, 4},
    {7, 5, 5, 7, 1}, {7, 5, 7, 6, 5}, {7, 4, 7, 1, 7}, {7, 2, 2, 2, 2},
    {5, 5, 5, 5, 7}, {5, 5, 5, 5, 2}, {5, 5, 7, 7, 5}, {5, 5, 2, 5, 5},
    {5, 5, 2, 2, 2}, {7, 1, 2, 4, 7}};

static const uint8_t G_COLON[5] = {0, 2, 0, 2, 0};
static const uint8_t G_DASH[5]  = {0, 0, 7, 0, 0};
static const uint8_t G_SLASH[5] = {1, 1, 2, 4, 4};
static const uint8_t G_DOT[5]   = {0, 0, 0, 0, 2};
static const uint8_t G_PLUS[5]  = {0, 2, 7, 2, 0};
static const uint8_t G_BANG[5]  = {2, 2, 2, 0, 2};
static const uint8_t G_BLANK[5] = {0, 0, 0, 0, 0};

static const uint8_t *glyphFor(char c) {
  if (c >= '0' && c <= '9') return FONT_DIG[c - '0'];
  if (c >= 'A' && c <= 'Z') return FONT_LET[c - 'A'];
  if (c >= 'a' && c <= 'z') return FONT_LET[c - 'a'];
  switch (c) {
    case ':': return G_COLON;
    case '-': return G_DASH;
    case '/': return G_SLASH;
    case '.': return G_DOT;
    case '+': return G_PLUS;
    case '!': return G_BANG;
    default: return G_BLANK;
  }
}

void clear() {
  for (int y = 0; y < 135; y++) {
    uint16_t *r = buf[y];
    for (int x = 0; x < 240; x++) r[x] = C_BG;
  }
}

void push() { M5.Display.pushImage(0, 0, 240, 135, &buf[0][0]); }

void px(int x, int y, uint16_t c) {
  if ((unsigned)x < 240u && (unsigned)y < 135u) buf[y][x] = c;
}

void rect(int x, int y, int w, int h, uint16_t c) {
  int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
  int x1 = x + w > 240 ? 240 : x + w;
  int y1 = y + h > 135 ? 135 : y + h;
  for (int j = y0; j < y1; j++) {
    uint16_t *r = buf[j];
    for (int i = x0; i < x1; i++) r[i] = c;
  }
}

void outline(int x, int y, int w, int h, uint16_t c) {
  rect(x, y, w, 1, c);
  rect(x, y + h - 1, w, 1, c);
  rect(x, y, 1, h, c);
  rect(x + w - 1, y, 1, h, c);
}

void blitPose(const uint8_t *src, int scale, int dx, int dy) {
  for (int y = 0; y < 45; y++) {
    for (int x = 0; x < 80; x++) {
      uint8_t b = src[y * 40 + (x >> 1)];
      uint8_t idx = (x & 1) ? (b & 15) : (b >> 4);
      if (!idx) continue;
      uint16_t c = PAL[idx];
      int sx = dx + x * scale, sy = dy + y * scale;
      for (int j = 0; j < scale; j++) {
        int yy = sy + j;
        if ((unsigned)yy >= 135u) continue;
        uint16_t *r = buf[yy];
        for (int i = 0; i < scale; i++) {
          int xx = sx + i;
          if ((unsigned)xx < 240u) r[xx] = c;
        }
      }
    }
  }
}

int textW(const char *s, int scale) {
  int n = (int)strlen(s);
  return n > 0 ? n * 4 * scale - scale : 0;
}

void text(int x, int y, const char *s, int scale, uint16_t c) {
  for (; *s; s++) {
    const uint8_t *g = glyphFor(*s);
    for (int r = 0; r < 5; r++) {
      uint8_t row = g[r];
      if (!row) continue;
      for (int col = 0; col < 3; col++) {
        if (row & (4 >> col))
          rect(x + col * scale, y + r * scale, scale, scale, c);
      }
    }
    x += 4 * scale;
  }
}

void textRight(int right, int y, const char *s, int scale, uint16_t c) {
  text(right - textW(s, scale), y, s, scale, c);
}

void textCenter(int cx, int y, const char *s, int scale, uint16_t c) {
  text(cx - textW(s, scale) / 2, y, s, scale, c);
}

void dots(int active, int x, int y) {
  for (int i = 0; i < 3; i++)
    rect(x + i * 7, y, 3, 3, i == active ? C_GOLD : C_DIM);
}

void progress(int x, int y, int w, int h, float p, uint16_t fg) {
  if (p < 0) p = 0;
  if (p > 1) p = 1;
  rect(x, y, w, h, C_DIM);
  int fill = (int)(p * w + 0.5f);
  if (fill > 0) rect(x, y, fill, h, fg);
}

void sweat(int x, int y, uint32_t now) {
  int yy = y + (int)((now / 300) % 4);
  px(x, yy + 1, C_BLUE);
  px(x + 1, yy + 1, C_BLUE);
  px(x, yy + 2, C_BLUE);
  px(x + 1, yy + 2, C_WHITE);
  px(x + 1, yy + 3, C_BLUE);
}

void coffee(int x, int y, uint32_t now) {
  int ph = (int)((now / 220) % 4) / 2;
  rect(x + 4, y + 2 - ph, 1, 3, C_MUTED);
  rect(x + 9, y + 1 - ph, 1, 3, C_MUTED);
  outline(x + 1, y + 5, 11, 8, C_BROWN);
  rect(x + 2, y + 6, 9, 6, C_CREAM);
  rect(x + 3, y + 7, 7, 1, C_BROWN);
  outline(x + 12, y + 7, 4, 4, C_BROWN);
  rect(x, y + 13, 14, 1, C_MUTED);
}

void flame(int x, int y, uint32_t now) {
  for (int i = 0; i < 3; i++) {
    int h = 5 + (int)((now / 90 + i * 37) % 6);
    int fx = x + i * 5;
    for (int r = 0; r < h; r++) {
      int wdt = 3 - (r * 3) / h;
      if (wdt < 1) wdt = 1;
      rect(fx, y + 14 - r, wdt, 1, r < h / 2 ? C_ORANGE : C_GOLD);
    }
  }
  rect(x, y + 14, 15, 1, C_RED);
}

void zzz(int x, int y, uint32_t now) {
  int ph = (int)((now / 350) % 3);
  text(x, y - ph * 3, "Z", 2, C_TEAL);
  text(x + 12, y + 12 - ph * 3, "Z", 1, C_MUTED);
}

void book(int x, int y, uint32_t now) {
  int b = (int)((now / 600) % 2);
  outline(x, y + b, 86, 24, C_BROWN);
  rect(x + 2, y + 2 + b, 39, 20, C_CREAM);
  rect(x + 45, y + 2 + b, 39, 20, C_CREAM);
  rect(x + 42, y + 1 + b, 2, 22, C_BROWN);
  for (int i = 0; i < 3; i++) {
    rect(x + 6, y + 6 + b + i * 5, 31, 1, C_MUTED);
    rect(x + 49, y + 6 + b + i * 5, 31, 1, C_MUTED);
  }
  if ((now / 1200) % 2) rect(x + 45, y + 3 + b, 6, 5, C_DIM);
}

// ---------------------------------------------------------------- icons
static void bmp(const char *const *rows, int n, int w, int x, int y, uint16_t c) {
  for (int j = 0; j < n; j++)
    for (int i = 0; i < w; i++)
      if (rows[j][i] == '1') px(x + i, y + j, c);
}

void iconChip(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "111111111", "1.......1", "1.11111.1", "1.1...1.1", "1.11111.1",
      "1.......1", "111111111", "....1....", "...111..."};
  bmp(r, 9, 9, x, y, c);
}

void iconClock(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "..11111..", ".1.....1.", "1...1...1", "1...1...1", "1...11..1",
      "1.......1", ".1.....1.", "..11111..", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconChart(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "........1", ".....1..1", ".....1..1", "..1..1..1", "..1..1..1",
      "..1..1..1", "111111111", ".........", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconTrophy(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "111111111", ".1.....1.", "..11111..", "...111...", "....1....",
      "....1....", "...111...", "..11111..", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconPomo(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "....1....", "...111...", "..11111..", ".1111111.", "111111111",
      "111111111", ".1111111.", "..11111..", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconBook(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "1111.1111", "1..1.1..1", "1..1.1..1", "1..1.1..1", "1111.1111",
      "1..1.1..1", "1..1.1..1", "1111.1111", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconStar(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "....1....", "...111...", "111111111", ".1111111.", "..11111..",
      ".1111111.", ".11...11.", "11.....11", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconMute(int x, int y, uint16_t c) {
  static const char *r[9] = {
      "...1.....", "..11..1.1", "1111...1.", "1111..1.1", "1111...1.",
      "..11..1.1", "...1.....", ".........", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconHeart(int x, int y, uint16_t c) {
  static const char *r[9] = {
      ".11...11.", "1111.1111", "111111111", "111111111", ".1111111.",
      "..11111..", "...111...", "....1....", "........."};
  bmp(r, 9, 9, x, y, c);
}

void iconBattery(int x, int y, int pct, bool charging, uint16_t c) {
  outline(x, y, 12, 7, c);
  rect(x + 12, y + 2, 2, 3, c);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  int fill = (10 * pct + 50) / 100;
  uint16_t fillC = pct > 50 ? C_TEAL : pct > 20 ? C_ORANGE : C_RED;
  if (fill > 0) rect(x + 1, y + 1, fill, 5, fillC);
  if (charging) {
    px(x + 5, y + 1, C_WHITE);
    px(x + 4, y + 2, C_WHITE);
    px(x + 5, y + 2, C_WHITE);
    px(x + 6, y + 2, C_WHITE);
    px(x + 5, y + 3, C_WHITE);
    px(x + 4, y + 4, C_WHITE);
    px(x + 5, y + 4, C_WHITE);
  }
}

void crown(int cx, int y, uint16_t c) {
  static const char *r[7] = {
      "1.....1.....1", "1.....1.....1", "11...111...11", "111.11111.111",
      "1111111111111", "1111111111111", "............."};
  bmp(r, 7, 13, cx - 6, y, c);
}

void badgeGlasses(int x, int y, uint16_t c) {
  static const char *r[8] = {
      ".11111111.", "1........1", "1.11..11.1", "1.11..11.1",
      "1........1", "1...11...1", ".11111111.", ".........."};
  bmp(r, 8, 10, x, y, c);
}

void badgeMedal(int x, int y, uint16_t c) {
  static const char *r[11] = {
      "11.....11", ".11...11.", "..11.11..", "...111...", "..11111..",
      ".1111111.", ".1111111.", ".1111111.", "..11111..", "...111...",
      "........."};
  bmp(r, 11, 9, x, y, c);
}

}  // namespace UI
