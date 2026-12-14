#include "TimerManager.h"

void TimerManager::begin() {
  pre = PomPreset::STANDARD;
  applyPreset();
}

void TimerManager::applyPreset() {
  switch (pre) {
    case PomPreset::DEEP:
      focusMs = 50u * 60u * 1000u;
      breakMs = 10u * 60u * 1000u;
      break;
    case PomPreset::DEMO:
      focusMs = 30u * 1000u;
      breakMs = 10u * 1000u;
      break;
    default:
      focusMs = 25u * 60u * 1000u;
      breakMs = 5u * 60u * 1000u;
      break;
  }
  st = PomState::READY;
  remain = focusMs;
  endAt = 0;
}

bool TimerManager::aiStart(uint32_t now) {
  if (aiOn) return false;
  aiOn = true;
  aiStartMs = now;
  return true;
}

bool TimerManager::aiFinish(uint32_t now, uint32_t &ms) {
  if (!aiOn) return false;
  ms = now - aiStartMs;
  aiOn = false;
  return true;
}

bool TimerManager::aiCancel() {
  if (!aiOn) return false;
  aiOn = false;
  return true;
}

void TimerManager::tick(uint32_t now) {
  if ((st == PomState::FOCUSING || st == PomState::BREAK) &&
      (int32_t)(now - endAt) >= 0) {
    if (st == PomState::FOCUSING) {
      st = PomState::BREAK;
      endAt = now + breakMs;
      remain = 0;
      evDone = true;
    } else {
      st = PomState::READY;
      remain = focusMs;
      endAt = 0;
      evBreak = true;
    }
  }
}

void TimerManager::cyclePreset(uint32_t now) {
  if (st != PomState::READY) return;
  pre = pre == PomPreset::STANDARD ? PomPreset::DEEP
      : pre == PomPreset::DEEP     ? PomPreset::DEMO
                                   : PomPreset::STANDARD;
  applyPreset();
  (void)now;
}

void TimerManager::primary(uint32_t now) {
  switch (st) {
    case PomState::READY:
      st = PomState::FOCUSING;
      endAt = now + remain;
      break;
    case PomState::FOCUSING:
      remain = (int32_t)(endAt - now) > 0 ? endAt - now : 0;
      st = PomState::PAUSED;
      break;
    case PomState::PAUSED:
      st = PomState::FOCUSING;
      endAt = now + remain;
      break;
    default:
      break;
  }
}

void TimerManager::reset(uint32_t now) {
  st = PomState::READY;
  remain = focusMs;
  endAt = 0;
  (void)now;
}

uint32_t TimerManager::remainMs(uint32_t now) const {
  if (st == PomState::FOCUSING || st == PomState::BREAK) {
    int32_t left = (int32_t)(endAt - now);
    return left > 0 ? (uint32_t)left : 0;
  }
  if (st == PomState::PAUSED) return remain;
  return focusMs;
}

float TimerManager::progress(uint32_t now) const {
  if (st == PomState::READY) return 0.0f;
  if (st == PomState::BREAK) {
    uint32_t left = remainMs(now);
    return breakMs ? 1.0f - (float)left / (float)breakMs : 1.0f;
  }
  uint32_t left = remainMs(now);
  return focusMs ? 1.0f - (float)left / (float)focusMs : 1.0f;
}
