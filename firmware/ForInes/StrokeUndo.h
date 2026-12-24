#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

// Save the exact monochrome bitmap before each stroke, never the reply ID.
// One step is reserved. Extra history lives only while the pad is open.
class StrokeUndo {
  struct Snapshot {
    uint8_t bits[320 * 192 / 8];
    bool hasInk;
  };
  Snapshot reserved;
  std::unique_ptr<Snapshot[]> extra;
  unsigned count = 0, next = 0;
  unsigned capacity() const { return extra ? 4 : 1; }
  Snapshot &slot(unsigned i) { return i ? extra[i-1] : reserved; }
public:
  void begin(bool allowExtra) {
    clear();
    if (allowExtra) extra.reset(new (std::nothrow) Snapshot[3]);
  }
  void clear() {
    count = next = 0;
    extra.reset();
  }
  void save(const uint8_t *pixels, bool hasInk) {
    Snapshot &s = slot(next);
    s.hasInk = hasInk;
    memcpy(s.bits, pixels, sizeof(s.bits));
    next = (next + 1) % capacity();
    if (count < capacity()) ++count;
  }
  bool restore(uint8_t *pixels, bool &hasInk) {
    if (!count) return false;
    next = (next + capacity() - 1) % capacity();
    --count;
    Snapshot &s = slot(next);
    memcpy(pixels, s.bits, sizeof(s.bits));
    hasInk = s.hasInk;
    return true;
  }
};
