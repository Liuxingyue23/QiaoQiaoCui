#include "StatsManager.h"

void StatsManager::begin() {
  ok = prefs.begin("qqcstats", false);
  if (!ok) return;
  nAi = prefs.getUInt("aiN", 0);
  totAi = prefs.getUInt("aiTot", 0);
  maxAi = prefs.getUInt("aiMax", 0);
  nPomo = prefs.getUInt("pomoN", 0);
  totFocus = prefs.getUInt("focusT", 0);
}

static uint32_t satAdd(uint32_t a, uint32_t b) {
  uint32_t s = a + b;
  return s < a ? 0xFFFFFFFFu : s;
}

void StatsManager::addAi(uint32_t ms) {
  nAi++;
  totAi = satAdd(totAi, ms);
  if (ms > maxAi) maxAi = ms;
  save();
}

void StatsManager::addPomodoro(uint32_t focusMs) {
  nPomo++;
  totFocus = satAdd(totFocus, focusMs);
  save();
}

void StatsManager::save() {
  if (!ok) return;
  prefs.putUInt("aiN", nAi);
  prefs.putUInt("aiTot", totAi);
  prefs.putUInt("aiMax", maxAi);
  prefs.putUInt("pomoN", nPomo);
  prefs.putUInt("focusT", totFocus);
}

uint32_t StatsManager::aiXp() const {
  uint64_t v = (uint64_t)nAi * 2ull;
  return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v;
}

uint32_t StatsManager::focusXp() const {
  uint64_t chunks = (uint64_t)totFocus / (uint64_t)kFocusChunkMs;
  uint64_t v = chunks * 10ull;
  return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v;
}

uint32_t StatsManager::xp() const {
  uint64_t v = (uint64_t)aiXp() + (uint64_t)focusXp();
  return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v;
}

uint32_t StatsManager::levelFloor(uint8_t lv) const {
  static const uint32_t FLOOR[6] = {0, 0, 20, 60, 120, 200};
  if (lv < 1) lv = 1;
  if (lv > 5) lv = 5;
  return FLOOR[lv];
}

uint32_t StatsManager::levelCeil(uint8_t lv) const {
  static const uint32_t CEIL[6] = {20, 20, 60, 120, 200, 200};
  if (lv < 1) lv = 1;
  if (lv > 5) lv = 5;
  return CEIL[lv];
}

uint8_t StatsManager::level() const {
  uint32_t x = xp();
  if (x >= 200u) return 5;
  if (x >= 120u) return 4;
  if (x >= 60u) return 3;
  if (x >= 20u) return 2;
  return 1;
}
