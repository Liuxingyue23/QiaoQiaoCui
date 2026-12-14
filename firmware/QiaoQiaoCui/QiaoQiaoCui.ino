#include <M5Unified.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ChipFrames.h"
#include "PetFrames2.h"
#include "StatsManager.h"
#include "TimerManager.h"
#include "UIRenderer.h"

// QiaoQiaoCui stage 7 - 240x135, serial ASCII 115200 8N1, newline-delimited.
// Layers: boot -> base work state (REST/TYPING/CHEER) -> temporary interaction
// (HAPPY/EATING/DIZZY/SCARED) -> pages (PET/FOCUS/STATS/HELP).
// AI timer and pomodoro run independently on millis() deltas.

enum BaseState : uint8_t { REST, TYPING, CHEER };
enum TempState : uint8_t { T_NONE, T_HAPPY, T_EATING, T_DIZZY, T_SCARED };
enum ToastKind : uint8_t { TOAST_AI_DONE, TOAST_POMO_DONE };

static BaseState base = REST;
static uint32_t baseSince = 0;
static TempState temp = T_NONE;
static uint32_t tempSince = 0;
static bool quiet = false;

static Page page = Page::PET;
static uint8_t statsSub = 0;  // 0 = AI, 1 = study
static uint8_t helpPage = 0;
static bool statsDirty = true;

static TimerManager timers;
static StatsManager stats;

// boot / hints / level
static bool booting = true;
static uint32_t bootStart = 0;
static uint32_t hintUntil = 0;
static char notice[26];
static uint32_t noticeUntil = 0;
static uint8_t lastLevel = 1;
static uint8_t levelFxLv = 0;
static uint32_t levelFxUntil = 0;

// pet life
static uint32_t lastActivity = 0;
static bool sleeping = false;
static uint32_t nextBlinkAt = 0, blinkUntil = 0;
static uint32_t nextIdleAt = 0, idleUntil = 0;
static int idleDx = 0;
static uint32_t rngS = 0x2545F491u;

// battery (hidden unless the PMIC reports a sane value)
static uint32_t nextBattAt = 0;
static int battPct = -1;
static bool battChg = false;

// link watchdog
static uint32_t lastPluggedAt = 0;

// buttons
static uint32_t aDownAt = 0, bDownAt = 0, lastBtnMs = 0;
static bool aLong = false, bLong = false;
static bool bPending = false;
static uint32_t bPendingAt = 0, bLastRelease = 0;
static uint32_t demoUntil = 0;

// IMU (BMI270; getAccel already returns the M5Unified device frame)
static float gRefX = 0, gRefY = 0, gRefZ = 1;
static bool gRefOk = false;
static float prevAx = 0, prevAy = 0, prevAz = 0;
static bool haveAccel = false;
static uint32_t lastImuMs = 0, shakeFirst = 0;
static int shakeHits = 0;
static uint32_t invSince = 0, upSince = 0;
static uint32_t dizzyReadyAt = 0;

// eating particles
struct Crumb { float x; int y0; uint32_t t0; };
static Crumb crumbs[6];
static uint32_t lastCrumbAt = 0;
static bool happyTone2 = false;

// ---------------------------------------------------------------- toasts
struct Toast { uint8_t kind; uint32_t until; uint32_t ms; uint16_t xp; };
static Toast toasts[4];
static uint8_t toastN = 0;

static void toastPush(uint8_t kind, uint32_t durMs, uint32_t valueMs, uint16_t xp,
                      uint32_t now) {
  if (toastN >= 4) return;
  uint32_t start = toastN ? toasts[toastN - 1].until : now;
  toasts[toastN++] = {kind, start + durMs, valueMs, xp};
}

static void toastPurge(uint32_t now) {
  while (toastN && (int32_t)(now - toasts[0].until) >= 0) {
    for (uint8_t i = 1; i < toastN; i++) toasts[i - 1] = toasts[i];
    toastN--;
  }
}

static const Toast *toastTop() { return toastN ? &toasts[0] : nullptr; }

// ---------------------------------------------------------------- helpers
static uint32_t rnd() {
  rngS = rngS * 1664525u + 1013904223u;
  return rngS >> 16;
}

static void wake(uint32_t now) { lastActivity = now; }

static void flashNotice(const char *s, uint32_t now, uint32_t durMs) {
  strncpy(notice, s, sizeof notice - 1);
  notice[sizeof notice - 1] = 0;
  noticeUntil = now + durMs;
}

static void fmtTime(uint32_t ms, char *out, size_t n, bool ceilSec) {
  uint32_t s = (ms + (ceilSec ? 999u : 0u)) / 1000u;
  uint32_t h = s / 3600u, m = (s / 60u) % 60u, sec = s % 60u;
  if (h)
    snprintf(out, n, "%02u:%02u:%02u", (unsigned)h, (unsigned)m, (unsigned)sec);
  else
    snprintf(out, n, "%02u:%02u", (unsigned)m, (unsigned)sec);
}

static const char *pomLabel(PomState s) {
  switch (s) {
    case PomState::FOCUSING: return "FOCUS";
    case PomState::PAUSED:   return "PAUSED";
    case PomState::BREAK:    return "BREAK";
    default:                 return "READY";
  }
}

static const char *presetLabel(PomPreset p) {
  switch (p) {
    case PomPreset::DEEP: return "DEEP 50/10";
    case PomPreset::DEMO: return "DEMO 30/10";
    default:              return "STD 25/5";
  }
}

static int bump(uint32_t t, uint32_t period, int amp) {
  uint32_t h = period / 2, m = t % period;
  uint32_t v = (m < h) ? m : h - (m - h);
  return (int)(v * amp / h);
}

static uint16_t dim565(uint16_t c, uint8_t lv) {
  uint16_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  return (uint16_t)(((r * lv / 4) << 11) | ((g * lv / 4) << 5) | (b * lv / 4));
}

static void drawHeartPx(int cx, int cy, int s, uint16_t c) {
  static const char *bmp[6] = {".11.11.", "1111111", "1111111", ".11111.", "..111..", "...1..."};
  for (int j = 0; j < 6; j++)
    for (int i = 0; i < 7; i++)
      if (bmp[j][i] == '1') UI::rect(cx + i * s, cy + j * s, s, s, c);
}

static void drawStarPx(int cx, int cy, int s, uint16_t c) {
  static const char *bmp[5] = {"..1..", "..1..", "11.11", "..1..", "..1.."};
  for (int j = 0; j < 5; j++)
    for (int i = 0; i < 5; i++)
      if (bmp[j][i] == '1') UI::rect(cx + (i - 2) * s, cy + (j - 2) * s, s, s, c);
}

static void drawSpark(int x, int y, uint16_t c) {
  UI::px(x, y, c);
  UI::px(x - 1, y, c);
  UI::px(x + 1, y, c);
  UI::px(x, y - 1, c);
  UI::px(x, y + 1, c);
}

static void drawCookiePx(int cx, int cy, int r) {
  if (r < 2) return;
  int r2 = r * r, ri = (r - 1) * (r - 1);
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      int d = x * x + y * y;
      if (d <= r2) UI::px(cx + x, cy + y, d > ri ? 0xFEAA : 0x6185);
    }
  if (r >= 6) {
    UI::px(cx - r / 3, cy - r / 3, 0xFF75);
    UI::px(cx + r / 3, cy + r / 4, 0xFF75);
    UI::px(cx - r / 4, cy + r / 3, 0xFF75);
  }
}

// ---------------------------------------------------------------- pet state
void setBase(BaseState next) {
  base = next;
  baseSince = millis();
  if (base == CHEER && !quiet) M5.Speaker.tone(1047, 115);
}

void startTemp(TempState s) {
  if (temp == T_SCARED && s != T_SCARED) return;
  temp = s;
  tempSince = millis();
  happyTone2 = false;
  lastActivity = tempSince;
  if (s == T_EATING) {
    for (int i = 0; i < 6; i++) crumbs[i].t0 = 0;
    lastCrumbAt = 0;
  }
  if (!quiet) {
    if (s == T_HAPPY) M5.Speaker.tone(1319, 80);
    else if (s == T_EATING) M5.Speaker.tone(659, 70);
    else if (s == T_DIZZY) M5.Speaker.tone(880, 70);
    else if (s == T_SCARED) M5.Speaker.tone(1760, 90);
  }
}

void endTemp() {
  if (temp == T_DIZZY) dizzyReadyAt = millis() + 2600;
  temp = T_NONE;
  tempSince = 0;
}

// ---------------------------------------------------------------- overlays
static const char *hintFor(Page p) {
  switch (p) {
    case Page::FOCUS: return "A START  HOLD RESET  B PAGE  B2 PRESET";
    case Page::STATS: return "A SWITCH  HOLD HOME  B PAGE  B2 HELP";
    case Page::HELP:  return "A NEXT  B EXIT  HOLD MUTE";
    default:          return "A HEAD  HOLD FEED  B PAGE  B2 DEMO";
  }
}

static void drawAiHud(uint32_t now) {
  if (timers.aiActive()) {
    char b[16];
    fmtTime(timers.aiElapsed(now), b, sizeof b, false);
    UI::rect(4, 6, 3, 3, UI::C_GOLD);
    UI::text(10, 5, "AI", 1, UI::C_GOLD);
    UI::text(22, 1, b, 2, UI::C_TEAL);
  } else {
    UI::text(4, 4, "AI IDLE", 1, UI::C_MUTED);
  }
  if (demoUntil) UI::text(4, 14, "DEMO", 1, UI::C_GOLD);
}

static void drawToast(uint32_t now) {
  toastPurge(now);
  const Toast *t = toastTop();
  if (!t) return;
  UI::rect(0, 0, 240, 16, UI::C_DEEP);
  UI::rect(0, 15, 240, 1, UI::C_TEAL);
  char b[16];
  if (t->kind == TOAST_AI_DONE) {
    UI::iconChip(5, 4, UI::C_TEAL);
    UI::text(19, 3, "AI DONE", 2, UI::C_GOLD);
    fmtTime(t->ms, b, sizeof b, false);
    UI::textRight(234, 7, b, 1, UI::C_TEAL);
  } else {
    UI::iconStar(5, 4, UI::C_GOLD);
    UI::text(19, 3, "FOCUS DONE", 2, UI::C_GOLD);
    if (timers.preset() == PomPreset::DEMO)
      snprintf(b, sizeof b, "DEMO");
    else
      snprintf(b, sizeof b, "+%u XP", (unsigned)t->xp);
    UI::textRight(234, 7, b, 1, UI::C_TEAL);
  }
}

static void drawStrip(uint32_t now) {
  const char *txt = nullptr;
  if ((int32_t)(now - noticeUntil) < 0 && notice[0])
    txt = notice;
  else if ((int32_t)(now - hintUntil) < 0)
    txt = hintFor(page);
  if (!txt) return;
  UI::rect(2, 118, 236, 16, UI::C_DEEP);
  UI::outline(2, 118, 236, 16, UI::C_TEAL);
  UI::textCenter(120, 124, txt, 1, UI::C_CREAM);
}

static void drawLevelFx(uint32_t now) {
  if (!levelFxLv || (int32_t)(now - levelFxUntil) >= 0) return;
  UI::rect(56, 26, 128, 66, UI::C_DEEP);
  UI::outline(56, 26, 128, 66, UI::C_GOLD);
  UI::textCenter(120, 36, "LEVEL UP", 2, UI::C_GOLD);
  char b[8];
  snprintf(b, sizeof b, "LV%u", (unsigned)levelFxLv);
  UI::textCenter(120, 58, b, 3, UI::C_CREAM);
  for (int i = 0; i < 6; i++) {
    float a = (float)i * 1.047f + (float)(now / 90) * 0.25f;
    int sx = 120 + (int)(cosf(a) * 54.0f);
    int sy = 58 + (int)(sinf(a) * 26.0f);
    drawSpark(sx, sy, ((now / 150 + i) & 1) ? UI::C_GOLD : dim565(UI::C_GOLD, 2));
  }
}

static void drawOverlays(uint32_t now) {
  drawStrip(now);
  drawToast(now);
  drawLevelFx(now);
}

// ---------------------------------------------------------------- pages
static void renderTemp(uint32_t now) {
  static uint32_t lastDraw = 0;
  if (now - lastDraw < 33) return;
  lastDraw = now;

  uint32_t t = now - tempSince;
  int dx = 0, dy = 0;
  const uint8_t *fr = pixels4b[0];

  if (temp == T_HAPPY) {
    dy = -bump(t, 500, 6);
    if (!happyTone2 && t >= 150) {
      happyTone2 = true;
      if (!quiet) M5.Speaker.tone(1568, 95);
    }
  } else if (temp == T_EATING) {
    if (t < 2350) fr = pixels4b[((t / 140) & 1) ? 1 : 2];
    else { fr = pixels4b[0]; dy = -bump(t - 2350, 420, 3); }
  } else if (temp == T_DIZZY) {
    fr = pixels4b[((t / 150) & 1) ? 4 : 3];
    dx = (int)(sinf(t * 0.012f) * 6.0f);
  } else if (temp == T_SCARED) {
    fr = pixels4b[5];
    dx = ((now / 45) & 1) ? 2 : -2;
    dy = ((now / 70) & 1) ? 1 : 0;
  }

  UI::clear();
  UI::blitPose(fr, 3, dx, dy);

  if (temp == T_HAPPY) {
    for (int i = 0; i < 3; i++) {
      const uint32_t t0 = i * 340, dur = 1250;
      if (t < t0 || t >= t0 + dur) continue;
      uint32_t p = t - t0;
      int cy = 42 - (int)(p * 30 / dur);
      int cx = 104 + i * 16;
      uint16_t c = 0xFB2C;
      if (p * 5 > dur * 3) c = dim565(c, 2);
      if (p * 5 > dur * 4) c = dim565(c, 1);
      drawHeartPx(cx, cy, (i == 1) ? 1 : 2, c);
    }
    for (int i = 0; i < 4; i++) {
      uint32_t ph = (t + (uint32_t)i * 230u) % 900u;
      if (ph > 500) continue;
      int sx = 76 + i * 24 + (int)(sinf((float)ph * 0.02f) * 5.0f);
      int sy = 96 - (int)(ph * 36 / 500);
      UI::px(sx, sy, UI::C_CREAM);
      UI::px(sx + 1, sy, dim565(UI::C_GOLD, 2));
    }
  } else if (temp == T_EATING) {
    if (t < 2350) {
      if (t > 250 && now - lastCrumbAt >= 230) {
        lastCrumbAt = now;
        for (int i = 0; i < 6; i++) {
          if (crumbs[i].t0 == 0 || now - crumbs[i].t0 > 650) {
            crumbs[i].x = 120.0f + (((now / 37) % 2) ? 1 : -1) * (8 + (int)((now / 53) % 9));
            crumbs[i].y0 = 106 + (int)((now / 29) % 12);
            crumbs[i].t0 = now;
            break;
          }
        }
      }
      drawCookiePx(120, 111, 11 - (int)(t * 7 / 2350));
    }
    for (int i = 0; i < 6; i++) {
      if (!crumbs[i].t0 || now - crumbs[i].t0 > 650) continue;
      int y = crumbs[i].y0 + (int)((now - crumbs[i].t0) * 0.05f);
      UI::px((int)crumbs[i].x, y, 0x6185);
      UI::px((int)crumbs[i].x + 1, y, 0xFD03);
    }
  } else if (temp == T_DIZZY) {
    float a0 = t * 0.0070f;
    for (int i = 0; i < 3; i++) {
      float a = a0 + i * 2.0944f;
      int cx = 120 + dx + (int)(cosf(a) * 46.0f);
      int cy = 34 + (int)(sinf(a) * 18.0f);
      drawStarPx(cx, cy, 2, 0xFEAA);
    }
  } else if (temp == T_SCARED) {
    static const char *drop[4] = {".b.", "bccb", "bccb", ".b."};
    int sx = 146 + dx, sy = 54 + dy;
    for (int j = 0; j < 4; j++)
      for (int i = 0; i < 4; i++) {
        char v = drop[j][i];
        if (v != '.') UI::px(sx + i, sy + j, v == 'b' ? 0x4A8E : 0x8D17);
      }
    UI::px(sx + 2, sy + 2, 0xFFFE);
  }

  drawAiHud(now);
  drawOverlays(now);
  UI::push();
}

static void drawLevelDecor(int dx, int dy) {
  uint8_t lv = stats.level();
  if (lv >= 5) UI::crown(120 + dx, 20 + dy, UI::C_GOLD);
  else if (lv == 4) UI::badgeMedal(198 + dx, 76 + dy, UI::C_GOLD);
  else if (lv == 3) UI::badgeGlasses(198 + dx, 78 + dy, UI::C_TEAL);
  else if (lv == 2) drawStarPx(202 + dx, 82 + dy, 2, UI::C_GOLD);
}

static void drawHomeStatus(uint32_t now) {
  uint8_t lv = stats.level();
  char b[12];
  snprintf(b, sizeof b, "LV%u", (unsigned)lv);
  UI::textRight(236, 2, b, 1, UI::C_GOLD);
  uint32_t x = stats.xp(), f = stats.levelFloor(lv), c = stats.levelCeil(lv);
  float p = lv >= 5 ? 1.0f : (c > f ? (float)(x - f) / (float)(c - f) : 1.0f);
  UI::progress(196, 11, 40, 2, p, UI::C_TEAL);
  if (battPct >= 0) UI::iconBattery(190, 116, battPct, battChg, UI::C_MUTED);
  if (quiet) UI::iconMute(214, 116, UI::C_MUTED);
  (void)now;
}

static void renderPet(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 33) return;
  last = now;

  UI::clear();
  uint32_t elapsed = now - baseSince;
  int frame;
  if (base == REST) {
    frame = (elapsed / (sleeping ? 700 : 350)) % 4;
  } else if (base == TYPING) {
    uint32_t iv = 100;
    if (timers.aiActive()) {
      uint32_t e = timers.aiElapsed(now);
      if (e >= 30000) iv = 75;
      if (e >= 180000) iv = 66;
    }
    frame = 4 + (elapsed / iv) % 4;
  } else {
    frame = 8 + (elapsed / 110) % 6;
  }

  int dx = 0, dy = 0;
  if (base == REST) dy = -bump(now, sleeping ? 4200 : 2600, sleeping ? 2 : 1);
  if ((int32_t)(now - idleUntil) < 0) dx = idleDx;

  UI::blitPose(pixels4[frame], 3, dx, dy);

  if (sleeping || (base == REST && (int32_t)(now - blinkUntil) < 0)) {
    UI::rect(88 + dx, 76 + dy, 17, 10, UI::C_GOLD);
    UI::rect(136 + dx, 76 + dy, 17, 10, UI::C_GOLD);
  }
  if (sleeping) UI::zzz(186, 30, now);

  if (timers.aiActive()) {
    uint32_t e = timers.aiElapsed(now);
    if (e >= 60000) UI::sweat(172, 36, now);
    if (e >= 180000) UI::coffee(6, 100, now);
    if (e >= 300000) UI::flame(196, 108, now);
  }

  drawAiHud(now);
  drawLevelDecor(dx, dy);
  drawHomeStatus(now);
  UI::dots(0, 220, 129);
  drawOverlays(now);
  UI::push();
}

static void renderFocus(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 50) return;
  last = now;

  UI::clear();

  PomState st = timers.state();
  toastPurge(now);
  bool celebrating = toastTop() != nullptr;

  const uint8_t *fr;
  if (celebrating) fr = pixels4[8 + ((now / 110) % 6)];
  else if (st == PomState::BREAK) fr = pixels4b[0];
  else fr = pixels4[(now / 350) % 4];
  UI::blitPose(fr, 2, 4, 38);

  if (!celebrating) {
    if (st == PomState::BREAK) UI::zzz(166, 34, now);
    else if (st == PomState::FOCUSING || st == PomState::PAUSED) UI::book(40, 98, now);
  }

  char b[16];
  fmtTime(timers.remainMs(now), b, sizeof b, true);
  uint16_t timeCol = st == PomState::BREAK ? UI::C_ORANGE
                     : st == PomState::PAUSED ? UI::C_MUTED
                                              : UI::C_TEAL;
  UI::textCenter(120, 17, b, 3, timeCol);

  UI::text(6, 3, pomLabel(st), 2,
           st == PomState::BREAK ? UI::C_ORANGE : UI::C_GOLD);
  UI::text(6, 19, presetLabel(timers.preset()), 1, UI::C_MUTED);

  UI::progress(4, 129, 232, 4, timers.progress(now),
               st == PomState::BREAK ? UI::C_ORANGE : UI::C_TEAL);

  if (timers.aiActive()) {
    char e[16];
    fmtTime(timers.aiElapsed(now), e, sizeof e, false);
    UI::iconChip(174, 34, UI::C_GOLD);
    if ((now / 500) & 1) UI::px(186, 38, UI::C_GOLD);
    UI::textRight(236, 50, e, 1, UI::C_TEAL);
  }

  UI::dots(1, 220, 4);
  drawOverlays(now);
  UI::push();
}

static void statRow(int y, void (*icon)(int, int, uint16_t), const char *label,
                    const char *value) {
  icon(10, y, UI::C_GOLD);
  UI::text(26, y + 3, label, 1, UI::C_MUTED);
  UI::textRight(232, y - 1, value, 2, UI::C_TEAL);
}

static void drawXpRow(uint32_t now) {
  uint8_t lv = stats.level();
  char b[12];
  UI::iconStar(6, 114, UI::C_GOLD);
  UI::text(20, 117, "XP", 1, UI::C_GOLD);
  snprintf(b, sizeof b, "%u", (unsigned)stats.xp());
  UI::text(34, 113, b, 2, UI::C_CREAM);
  snprintf(b, sizeof b, "LV%u", (unsigned)lv);
  UI::textRight(234, 117, b, 1, UI::C_GOLD);
  uint32_t x = stats.xp(), f = stats.levelFloor(lv), c = stats.levelCeil(lv);
  float p = lv >= 5 ? 1.0f : (c > f ? (float)(x - f) / (float)(c - f) : 1.0f);
  UI::progress(70, 119, 130, 3, p, UI::C_TEAL);
  (void)now;
}

static void renderStats(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 100) return;
  last = now;

  toastPurge(now);
  const Toast *tt = toastTop();
  uint8_t sig = (uint8_t)(statsSub | (tt ? (0x80 | (1 << tt->kind)) : 0));
  static uint8_t lastSig = 0xFF;
  bool fx = levelFxLv && (int32_t)(now - levelFxUntil) < 0;
  if (!statsDirty && sig == lastSig && !fx) return;
  statsDirty = false;
  lastSig = sig;

  UI::clear();
  char v[16];
  if (statsSub == 0) {
    UI::text(10, 4, "AI STATS", 2, UI::C_GOLD);
    UI::rect(10, 20, 220, 1, UI::C_TEAL);
    snprintf(v, sizeof v, "%u", (unsigned)stats.aiTasks());
    statRow(28, UI::iconChip, "TASKS", v);
    fmtTime(stats.aiTotalMs(), v, sizeof v, false);
    statRow(52, UI::iconClock, "TOTAL", v);
    fmtTime(stats.aiAvgMs(), v, sizeof v, false);
    statRow(76, UI::iconChart, "AVG", v);
    fmtTime(stats.aiLongestMs(), v, sizeof v, false);
    statRow(100, UI::iconTrophy, "BEST", v);
  } else {
    UI::text(10, 4, "STUDY STATS", 2, UI::C_GOLD);
    UI::rect(10, 20, 220, 1, UI::C_TEAL);
    snprintf(v, sizeof v, "%u", (unsigned)stats.pomos());
    statRow(44, UI::iconPomo, "POMOS", v);
    fmtTime(stats.focusTotalMs(), v, sizeof v, false);
    statRow(78, UI::iconClock, "FOCUS", v);
    UI::iconBook(196, 44, UI::C_MUTED);
  }
  drawXpRow(now);

  UI::dots(2, 220, 6);
  drawOverlays(now);
  UI::push();
}

static void renderHelp(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 100) return;
  last = now;

  UI::clear();
  static const char *TITLE[3] = {"PET", "FOCUS", "STATS"};
  static const char *ROWS[3][6] = {
      {"A TAP    PET HEAD", "A HOLD   FEED SNACK", "B TAP    NEXT PAGE",
       "B 2X     DEMO WORK", "SHAKE    DIZZY", "FLIP     SCARED"},
      {"A TAP    START PAUSE", "A HOLD   RESET TIMER", "B TAP    NEXT PAGE",
       "B 2X     PRESET MODE", "B HOLD   MUTE", "AI TIMER RUNS ALONG"},
      {"A TAP    SWITCH DATA", "A HOLD   BACK HOME", "B TAP    NEXT PAGE",
       "B 2X     OPEN HELP", "B HOLD   MUTE", "STATS SAVED ON EVENT"}};
  if (helpPage > 2) helpPage = 0;

  UI::text(10, 4, "HELP", 2, UI::C_GOLD);
  UI::textRight(190, 6, TITLE[helpPage], 1, UI::C_TEAL);
  UI::dots(helpPage, 206, 6);
  UI::rect(10, 20, 220, 1, UI::C_TEAL);
  for (int i = 0; i < 6; i++) {
    int y = 30 + i * 15;
    UI::rect(12, y + 1, 3, 3, UI::C_GOLD);
    UI::text(22, y, ROWS[helpPage][i], 1, UI::C_CREAM);
  }
  UI::textCenter(120, 124, "A NEXT   B EXIT", 1, UI::C_MUTED);
  drawOverlays(now);
  UI::push();
}

static void renderBoot(uint32_t now) {
  uint32_t t = now - bootStart;
  UI::clear();

  static const int16_t sx[7] = {24, 56, 86, 152, 192, 216, 204};
  static const int16_t sy[7] = {20, 58, 12, 70, 26, 80, 104};
  for (int i = 0; i < 7; i++) {
    if (t < 300u + (uint32_t)i * 80u) continue;
    bool on = ((t / 220 + (uint32_t)i) & 1);
    drawSpark(sx[i], sy[i], on ? UI::C_GOLD : UI::C_DIM);
  }

  int dy;
  if (t < 460) {
    float p = (float)t / 460.0f;
    dy = (int)((1.0f - p) * (1.0f - p) * 150.0f) -
         (int)(10.0f * sinf(p * 3.14159f));
  } else if (t < 620) {
    dy = 0;
  } else {
    dy = -(int)(((t - 620) % 260) * 6 / 260);
  }
  const uint8_t *fr = t < 460 ? pixels4[(t / 150) % 4]
                              : pixels4[8 + ((t / 110) % 6)];
  UI::blitPose(fr, 3, 0, dy);

  UI::textCenter(120, 7, "QIAO QIAO CUI", 2, UI::C_GOLD);
  UI::textCenter(120, 21, "HELLO", 1, UI::C_TEAL);

  float p = (float)t / 2000.0f;
  if (p > 1) p = 1;
  UI::progress(20, 126, 200, 4, p, UI::C_TEAL);
  UI::push();
}

static void render(uint32_t now) {
  if (booting) {
    renderBoot(now);
    return;
  }
  if (temp != T_NONE) {
    renderTemp(now);
    return;
  }
  if (page == Page::PET) renderPet(now);
  else if (page == Page::FOCUS) renderFocus(now);
  else if (page == Page::STATS) renderStats(now);
  else renderHelp(now);
}

// ---------------------------------------------------------------- growth
static void checkLevel(uint32_t now) {
  uint8_t lv = stats.level();
  if (lv > lastLevel) {
    lastLevel = lv;
    levelFxLv = lv;
    levelFxUntil = now + 1800;
    if (!quiet) M5.Speaker.tone(1568, 120);
  } else if (lv < lastLevel) {
    lastLevel = lv;
  }
}

// ---------------------------------------------------------------- input
void serialEvents(uint32_t now) {
  static char cmd[24];
  static unsigned n = 0;
  while (Serial.available()) {
    int b = Serial.read();
    if (b == '\r') continue;
    if (b != '\n') {
      if (n < sizeof(cmd)) cmd[n++] = char(b);
      continue;
    }
    if (n > 0 && n < sizeof(cmd)) {
      cmd[n] = 0;
      if (!strcmp(cmd, "WORKING")) {
        bool wasActive = timers.aiActive();
        timers.aiStart(now);
        demoUntil = 0;
        if (temp != T_NONE && temp != T_SCARED) endTemp();
        if (!wasActive || base != TYPING) setBase(TYPING);
        wake(now);
        booting = false;
      } else if (!strcmp(cmd, "DONE")) {
        uint32_t dur = 0;
        if (timers.aiFinish(now, dur)) {
          stats.addAi(dur);
          statsDirty = true;
          toastPush(TOAST_AI_DONE, 3000, dur, 0, now);
          setBase(CHEER);
          checkLevel(now);
        }
        booting = false;
      } else if (!strcmp(cmd, "IDLE")) {
        if (timers.aiCancel()) {
          demoUntil = 0;
          if (base == TYPING) setBase(REST);
        }
        demoUntil = 0;
        wake(now);
        booting = false;
      } else if (!strcmp(cmd, "PING")) {
        Serial.println("QIAOQIAOCUI_READY");
        booting = false;
      } else if (!strcmp(cmd, "STATUS")) {
        char s[84];
        snprintf(s, sizeof s, "QQC ai=%u xp=%u lv=%u batt=%d chg=%u pomo=%s tasks=%u",
                 timers.aiActive() ? 1u : 0u, (unsigned)stats.xp(),
                 (unsigned)stats.level(), battPct, battChg ? 1u : 0u,
                 pomLabel(timers.state()), (unsigned)stats.aiTasks());
        Serial.println(s);
      }
    }
    n = 0;
  }
}

static void switchHint(uint32_t now) { hintUntil = now + 2000; }

static void onAShort(uint32_t now) {
  wake(now);
  if (page == Page::PET) {
    if (temp != T_SCARED) startTemp(T_HAPPY);
  } else if (page == Page::FOCUS) {
    timers.primary(now);
  } else if (page == Page::STATS) {
    statsSub ^= 1;
    statsDirty = true;
    flashNotice(statsSub ? "STUDY STATS" : "AI STATS", now, 1300);
  } else {
    helpPage = (helpPage + 1) % 3;
  }
}

static void onALong(uint32_t now) {
  wake(now);
  if (page == Page::PET) {
    if (temp != T_SCARED) startTemp(T_EATING);
  } else if (page == Page::FOCUS) {
    timers.reset(now);
    flashNotice("TIMER RESET", now, 1300);
  } else if (page == Page::STATS) {
    page = Page::PET;
    switchHint(now);
  } else {
    page = Page::PET;
    switchHint(now);
  }
}

static void onBShort(uint32_t now) {
  wake(now);
  if (page == Page::HELP) {
    page = Page::STATS;
    statsDirty = true;
    switchHint(now);
    return;
  }
  uint8_t p = (uint8_t)page;
  p = (p + 1) % 3;
  page = (Page)p;
  if (page == Page::STATS) statsDirty = true;
  switchHint(now);
}

static void onBDouble(uint32_t now) {
  wake(now);
  if (page == Page::PET) {
    if (!timers.aiActive() && temp == T_NONE) {
      demoUntil = now + 8000;
      setBase(TYPING);
      flashNotice("DEMO 8S", now, 1500);
    }
  } else if (page == Page::FOCUS) {
    timers.cyclePreset(now);
    flashNotice(presetLabel(timers.preset()), now, 1500);
  } else if (page == Page::STATS) {
    page = Page::HELP;
    helpPage = 0;
    switchHint(now);
  } else {
    page = Page::STATS;
    statsDirty = true;
    switchHint(now);
  }
}

void buttons(uint32_t now) {
  if (M5.BtnA.wasPressed()) {
    aDownAt = now;
    aLong = false;
    lastBtnMs = now;
    wake(now);
  }
  if (M5.BtnA.isPressed() && !aLong && now - aDownAt >= 800) {
    aLong = true;
    lastBtnMs = now;
    onALong(now);
  }
  if (M5.BtnA.wasReleased()) {
    lastBtnMs = now;
    wake(now);
    if (!aLong) onAShort(now);
  }

  if (M5.BtnB.wasPressed()) {
    bDownAt = now;
    bLong = false;
    lastBtnMs = now;
    wake(now);
  }
  if (M5.BtnB.isPressed() && !bLong && now - bDownAt >= 800) {
    bLong = true;
    lastBtnMs = now;
    quiet = !quiet;
    flashNotice(quiet ? "MUTE ON" : "SOUND ON", now, 1500);
    if (!quiet) M5.Speaker.tone(784, 90);
  }
  if (M5.BtnB.wasReleased()) {
    lastBtnMs = now;
    wake(now);
    if (!bLong) {
      if (bPending && now - bLastRelease <= 400) {
        bPending = false;
        onBDouble(now);
      } else {
        bPending = true;
        bPendingAt = now + 400;
      }
      bLastRelease = now;
    }
  }
  if (bPending && (int32_t)(now - bPendingAt) >= 0) {
    bPending = false;
    onBShort(now);
  }
}

// ---------------------------------------------------------------- timing
static void timerEvents(uint32_t now) {
  if (timers.wasCompleted()) {
    uint16_t xp = 0;
    if (timers.preset() != PomPreset::DEMO) {
      uint32_t before = stats.focusXp();
      stats.addPomodoro(timers.focusDurationMs());
      uint32_t gained = stats.focusXp() - before;
      xp = gained > 65535u ? 65535u : (uint16_t)gained;
    }
    statsDirty = true;
    toastPush(TOAST_POMO_DONE, 2200, 0, xp, now);
    if (!quiet) M5.Speaker.tone(1319, 110);
    setBase(CHEER);
    checkLevel(now);
  }
  if (timers.wasBreakEnded()) {
    if (!quiet) M5.Speaker.tone(1047, 90);
    setBase(timers.aiActive() ? TYPING : REST);
  }
}

void baseTick(uint32_t now) {
  if (base == CHEER && now - baseSince >= 1980)
    setBase(timers.aiActive() ? TYPING : REST);
  if (demoUntil && (int32_t)(now - demoUntil) >= 0) {
    demoUntil = 0;
    if (base == TYPING && !timers.aiActive()) setBase(REST);
  }
}

static void petTick(uint32_t now) {
  sleeping = page == Page::PET && temp == T_NONE && !timers.aiActive() &&
             !booting && base == REST && (now - lastActivity) >= 90000u;
  bool calm = page == Page::PET && temp == T_NONE && !booting && !sleeping &&
              base == REST && !timers.aiActive();
  if (calm) {
    if (blinkUntil && (int32_t)(now - blinkUntil) >= 0) blinkUntil = 0;
    if (!blinkUntil && (int32_t)(now - nextBlinkAt) >= 0) {
      blinkUntil = now + 130;
      nextBlinkAt = now + 3500 + rnd() % 6000;
    }
    if (idleUntil && (int32_t)(now - idleUntil) >= 0) {
      idleUntil = 0;
      idleDx = 0;
    }
    if (!idleUntil && (int32_t)(now - nextIdleAt) >= 0) {
      idleUntil = now + 280;
      idleDx = (rnd() & 1) ? 2 : -2;
      nextIdleAt = now + 6000 + rnd() % 9000;
    }
  } else {
    blinkUntil = 0;
    idleUntil = 0;
  }
}

static void slowTick(uint32_t now) {
  if ((int32_t)(now - nextBattAt) >= 0) {
    nextBattAt = now + 10000u;
    int32_t lvl = M5.Power.getBatteryLevel();
    battPct = (lvl > 0 && lvl <= 100) ? (int)lvl : -1;
    battChg = M5.Power.isCharging();
  }
}

static void linkTick(uint32_t now) {
  if (booting) {
    lastPluggedAt = now;
    return;
  }
  if (Serial.isPlugged()) {
    lastPluggedAt = now;
  } else if (now - lastPluggedAt > 3000u && timers.aiActive()) {
    timers.aiCancel();
    demoUntil = 0;
    if (base == TYPING) setBase(REST);
    flashNotice("AI LINK LOST", now, 2500);
    wake(now);
  }
}

// ---------------------------------------------------------------- IMU
void calibrateGravity() {
  float sx = 0, sy = 0, sz = 0;
  int n = 0;
  for (int i = 0; i < 8; i++) {
    float ax, ay, az;
    if (M5.Imu.getAccel(&ax, &ay, &az)) { sx += ax; sy += ay; sz += az; n++; }
    delay(12);
  }
  if (n) {
    float len = sqrtf(sx * sx + sy * sy + sz * sz);
    if (len > 0.5f) {
      gRefX = sx / len;
      gRefY = sy / len;
      gRefZ = sz / len;
      gRefOk = true;
    }
  }
}

void imuTick() {
  uint32_t now = millis();
  if (now - lastImuMs < 20) return;
  lastImuMs = now;

  float ax, ay, az;
  if (!M5.Imu.getAccel(&ax, &ay, &az)) return;

  // upside-down: gravity opposes the boot reference for 500ms; exits 250ms after upright
  if (gRefOk) {
    float n = sqrtf(ax * ax + ay * ay + az * az);
    if (n > 0.2f) {
      float dot = (ax * gRefX + ay * gRefY + az * gRefZ) / n;
      if (dot < -0.55f) {
        upSince = 0;
        if (!invSince) invSince = now;
        wake(now);
        if (temp != T_SCARED && now - invSince >= 500) startTemp(T_SCARED);
      } else {
        invSince = 0;
        if (temp == T_SCARED) {
          if (!upSince) upSince = now;
          if (now - upSince >= 250) endTemp();
        } else {
          upSince = 0;
        }
      }
    }
  }

  // shake: several large sample-to-sample deltas inside a 900ms window
  if (haveAccel) {
    float ddx = ax - prevAx, ddy = ay - prevAy, ddz = az - prevAz;
    if (sqrtf(ddx * ddx + ddy * ddy + ddz * ddz) > 1.0f) {
      if (shakeHits == 0) shakeFirst = now;
      shakeHits++;
      wake(now);
    }
  }
  prevAx = ax;
  prevAy = ay;
  prevAz = az;
  haveAccel = true;

  if (shakeHits > 0 && now - shakeFirst > 900) { shakeHits = 0; shakeFirst = 0; }
  if (shakeHits >= 5 && temp == T_NONE && now >= dizzyReadyAt && now - lastBtnMs > 300) {
    shakeHits = 0;
    shakeFirst = 0;
    startTemp(T_DIZZY);
  }
}

// ---------------------------------------------------------------- main
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setSwapBytes(true);
  Serial.begin(115200);
  M5.Display.setRotation(1);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(0);
  M5.Display.setBrightness(130);
  M5.Speaker.setVolume(45);

  stats.begin();
  timers.begin();
  calibrateGravity();

  uint32_t now = millis();
  lastImuMs = now;
  lastActivity = now;
  lastPluggedAt = now;
  bootStart = now;
  booting = true;
  lastLevel = stats.level();
  nextBlinkAt = now + 4000;
  nextIdleAt = now + 9000;
  nextBattAt = now + 1000;
  setBase(REST);

  UI::clear();
  UI::push();
}

void loop() {
  M5.update();
  uint32_t now = millis();

  serialEvents(now);
  buttons(now);
  imuTick();
  timers.tick(now);
  timerEvents(now);
  baseTick(now);
  slowTick(now);
  linkTick(now);
  petTick(now);

  if (booting && (int32_t)(now - bootStart) >= 2000) {
    booting = false;
    hintUntil = now + 1800;
    lastActivity = now;
  }

  if (temp != T_NONE) {
    uint32_t held = now - tempSince;
    if ((temp == T_HAPPY && held >= 2000) ||
        (temp == T_EATING && held >= 3000) ||
        (temp == T_DIZZY && held >= 3000)) {
      endTemp();
    }
  }

  render(now);
  delay(8);
}
