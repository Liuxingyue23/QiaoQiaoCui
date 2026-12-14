#pragma once
#include <stdint.h>

enum class PomState : uint8_t { READY, FOCUSING, PAUSED, BREAK };
enum class PomPreset : uint8_t { STANDARD, DEEP, DEMO };

// Non-blocking timers driven by millis() and unsigned deltas.
// One AI session at a time; the pomodoro state machine is independent.
class TimerManager {
 public:
  void begin();
  void tick(uint32_t now);  // transitions on deadline, sets event flags

  // ---- AI session ----
  bool aiActive() const { return aiOn; }
  bool aiStart(uint32_t now);                  // false if already running
  bool aiFinish(uint32_t now, uint32_t &ms);   // true if a session was running
  bool aiCancel();                             // true if a running session was cancelled
  uint32_t aiElapsed(uint32_t now) const { return aiOn ? (now - aiStartMs) : 0; }

  // ---- pomodoro ----
  PomState state() const { return st; }
  PomPreset preset() const { return pre; }
  void cyclePreset(uint32_t now);   // only in READY
  void primary(uint32_t now);       // A short: start / pause / resume
  void reset(uint32_t now);         // A long
  uint32_t remainMs(uint32_t now) const;
  uint32_t focusDurationMs() const { return focusMs; }
  float progress(uint32_t now) const;
  bool wasCompleted() { bool b = evDone; evDone = false; return b; }
  bool wasBreakEnded() { bool b = evBreak; evBreak = false; return b; }

 private:
  void applyPreset();
  bool aiOn = false;
  uint32_t aiStartMs = 0;

  PomState st = PomState::READY;
  PomPreset pre = PomPreset::STANDARD;
  uint32_t focusMs = 25u * 60u * 1000u;
  uint32_t breakMs = 5u * 60u * 1000u;
  uint32_t endAt = 0;    // absolute end time while FOCUSING/BREAK
  uint32_t remain = 25u * 60u * 1000u;
  bool evDone = false, evBreak = false;
};
