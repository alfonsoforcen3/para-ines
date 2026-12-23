#pragma once
#include <stdint.h>

// One intermediate stop for this trip only. Keep the saved relay date intact
// so clearing or changing it in the sender still takes effect immediately.
constexpr int64_t MountainAt = 1798272000LL; // 26 Dec 2026 09:00 Europe/Madrid
constexpr int64_t TurkeyAt   = 1801047600LL; // 27 Jan 2027 12:00 Europe/Madrid

struct ReunionStage {
  int64_t target;
  bool mountain;
};

constexpr ReunionStage reunionStage(int64_t saved, int64_t now) {
  return saved == TurkeyAt && now < MountainAt
    ? ReunionStage{MountainAt, true} : ReunionStage{saved, false};
}
