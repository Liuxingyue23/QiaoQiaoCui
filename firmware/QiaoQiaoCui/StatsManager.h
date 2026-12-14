#pragma once
#include <Preferences.h>
#include <stdint.h>

// All-time cumulative statistics in NVS. Saved only on settlement.
class StatsManager {
 public:
  void begin();
  void addAi(uint32_t ms);
  void addPomodoro(uint32_t focusMs);

  uint32_t aiTasks() const { return nAi; }
  uint32_t aiTotalMs() const { return totAi; }
  uint32_t aiLongestMs() const { return maxAi; }
  uint32_t aiAvgMs() const { return nAi ? totAi / nAi : 0; }
  uint32_t pomos() const { return nPomo; }
  uint32_t focusTotalMs() const { return totFocus; }

  // XP is derived from the existing counters, so no extra flash writes.
  uint32_t aiXp() const;
  uint32_t focusXp() const;
  uint32_t xp() const;
  uint8_t level() const;              // 1..5
  uint32_t levelFloor(uint8_t lv) const;
  uint32_t levelCeil(uint8_t lv) const;

 private:
  void save();
  Preferences prefs;
  bool ok = false;
  uint32_t nAi = 0, totAi = 0, maxAi = 0;
  uint32_t nPomo = 0, totFocus = 0;

  // +2 XP per AI task, +10 XP per full 25 min of formal focus.
  static constexpr uint32_t kFocusChunkMs = 25u * 60u * 1000u;
};
