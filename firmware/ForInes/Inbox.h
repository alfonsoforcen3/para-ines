#pragma once
// Index 0 always refers to the locally saved, most recent delivery.
struct Inbox {
  int older = 0, index = 0, requested = -1;
  bool busy = false;
  bool latestOpen = false;
  unsigned char latestOptions = 0;
  uint32_t latestDay = 0;
  int latestCount = 1;
  int adjacent(bool previous) const {
    return (index + (previous ? 1 : older)) % (older + 1);
  }
};
