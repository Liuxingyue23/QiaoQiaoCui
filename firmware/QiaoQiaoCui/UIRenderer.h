#pragma once
#include <stdint.h>

enum class Page : uint8_t { PET, FOCUS, STATS, HELP };

namespace UI {
// RGB565 values copied from the sprite palette so this TU does not duplicate
// the 59 KB frame arrays.
constexpr uint16_t C_BG     = 0x10E6;
constexpr uint16_t C_GOLD   = 0xFEAA;
constexpr uint16_t C_TEAL   = 0x26B6;
constexpr uint16_t C_CREAM  = 0xFF75;
constexpr uint16_t C_MUTED  = 0x4A8E;
constexpr uint16_t C_DIM    = 0x29AA;
constexpr uint16_t C_RED    = 0xFB2C;
constexpr uint16_t C_BLUE   = 0x8D17;
constexpr uint16_t C_WHITE  = 0xFFFE;
constexpr uint16_t C_ORANGE = 0xFBA8;
constexpr uint16_t C_BROWN  = 0x6185;
constexpr uint16_t C_DEEP   = 0x0864;

extern uint16_t buf[135][240];

void clear();
void push();

void blitPose(const uint8_t *frame, int scale, int dx, int dy);

void px(int x, int y, uint16_t c);
void rect(int x, int y, int w, int h, uint16_t c);
void outline(int x, int y, int w, int h, uint16_t c);

int  textW(const char *s, int scale);
void text(int x, int y, const char *s, int scale, uint16_t c);
void textRight(int right, int y, const char *s, int scale, uint16_t c);
void textCenter(int cx, int y, const char *s, int scale, uint16_t c);

void dots(int active, int x, int y);
void progress(int x, int y, int w, int h, float p, uint16_t fg);

void sweat(int x, int y, uint32_t now);
void coffee(int x, int y, uint32_t now);
void flame(int x, int y, uint32_t now);
void zzz(int x, int y, uint32_t now);
void book(int x, int y, uint32_t now);

// 9x9 single-color pixel icons.
void iconChip(int x, int y, uint16_t c);
void iconClock(int x, int y, uint16_t c);
void iconChart(int x, int y, uint16_t c);
void iconTrophy(int x, int y, uint16_t c);
void iconPomo(int x, int y, uint16_t c);
void iconBook(int x, int y, uint16_t c);
void iconStar(int x, int y, uint16_t c);
void iconMute(int x, int y, uint16_t c);
void iconHeart(int x, int y, uint16_t c);

void iconBattery(int x, int y, int pct, bool charging, uint16_t c);
void crown(int cx, int y, uint16_t c);
void badgeGlasses(int x, int y, uint16_t c);
void badgeMedal(int x, int y, uint16_t c);
}  // namespace UI
