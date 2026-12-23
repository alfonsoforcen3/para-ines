#pragma once
// Session-specific consent. Never resume sharing after a restart.
struct Sharing {
  String id;
  uint32_t since = 0;
  bool active = false;
  String stopped;
  void stop() {
    stopped = id;
    id = "";
    active = false;
  }
  void offer(const String &value, uint32_t now) {
    if (id == value) return;
    stop();
    if (value.length() != 36) return;
    id = value;
    since = now;
  }
  bool expire(uint32_t now) {
    if (id.isEmpty() || now - since < 300000) return false;
    stop();
    return true;
  }
};
inline uint8_t pixel332(uint8_t r, uint8_t g, uint8_t b) {
  return (r & 224) | ((g >> 3) & 28) | (b >> 6);
}
