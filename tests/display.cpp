// Run via tests/display.py. The included functions come from the shipping sketch.
// Only peripheral I/O and functions outside the navigation path are simulated.

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
using namespace std;
constexpr int Width = 320, Height = 240, PadHeight = 192, middle_center = 0, WL_CONNECTED = 3,
              ESP_OK = 0, BackButtonX = 274, BackButtonY = 215, AnimationFlag = 4;
namespace fonts {
int Font2, Font0;
}
uint32_t t = 10;
uint32_t millis() { return t; }
int online = 3;
struct {
  int status() { return online; }
} WiFi;
struct wifi_ap_record_t {
  uint8_t ssid[33];
};
string network = "network-1";
int esp_wifi_sta_get_ap_info(wifi_ap_record_t *ap) {
  memcpy(ap->ssid, network.data(), network.size());
  return 0;
}
string label;
struct Screen {
  int x, y;
  bool touch;
  bool getTouch(uint16_t *a, uint16_t *b) {
    *a = x;
    *b = y;
    return touch;
  }
  void fillRoundRect(...) {}
  void setTextColor(...) {}
  void setTextDatum(...) {}
  void setTextSize(...) {}
  void setFont(int *) {}
  void drawString(const char *s, int, int) { label = s; }
  void fillRect(...) {}
  void fillScreen(...) {}
  void startWrite() {}
  void endWrite() {}
  void fillCircle(...) {}
  void fillArc(...) {}
  int textWidth(const char *s) { return 9 * strlen(s); }
  void drawRect(...) {}
} display;
struct Str : string {
  bool isEmpty() const { return empty(); }
};
Str currentEtag, lastHeart, pendingHeart, pendingOpened;
struct {
  void println(const string &) {}
  void printf(...) {}
} Serial;
struct {
  void putULong64(...) {}
  void putLong(...) {}
  void putString(const char *, const string &) {}
} settings;
uint64_t unreadPhotos = 0, galleryFavs = 0;
int startX, lastX, startY, lastY, slide = 0, slideCount = 1, options = 0, greetingKind = 0,
                                  nightDismissed = 0, morningDismissed = 0, greetingDay = 0;
uint32_t lastInteraction, wakeUntil, nextGallerySlide, GalleryIntervalMs = 12000;
bool screenOff = false, asleep = false, viewingGallery = false, viewingHome = true, queued = false,
     drawing = false, hasInk = false, touchDown = false, wifiEnabled = true, revealed = true,
     lightUnread = true;
int galleryIndex = 0, galleryCount = 60, renderedDay = 0, full = -1, thumbs = 0;
bool drawPhotoPixels(uint16_t index, int tile) {
  assert(index < galleryCount);
  if (tile < 0)
    full = index;
  else {
    assert(tile < 12);
    thumbs++;
  }
  return true;
}
void drawReunionBanner() {}
void replyButton() {}
void drawGalleryArrows() {}
void drawGalleryHeart() {}
void drawScreenOffButton() {}
void drawBackButton() {}
bool hasActiveReunion() { return true; }
int localDay() { return 1; }
void updateScreenTime() { asleep = screenOff; }
void blankPad() {}
void markLightRead() { lightUnread = false; }
void drawControls() {}
void inkLine(...) {}
void padAction(...) {}
extern bool homeWifiVisible;
void landingScreen(...) { homeWifiVisible = true; }
bool paintSlide(...) {
  homeWifiVisible = viewingHome;
  return true;
}

#include "navigation.inc"

void sample(int x, int y, bool on) {
  display = {x, y, on};
  readTouch();
  updateGallery();
  updateHomeWifi();
}
void tap(int x, int y, int dx = 0) {
  sample(x, y, true);
  sample(x + dx, y, true);
  sample(x + dx, y, false);
}
void load() {
  for (int i = 0; i < 12; i++)
    updateGallery();
}
int main() {
  // Network name comes from the active AP, with automatic and manual dismissal.
  currentEtag.push_back('A');
  homeWifiVisible = true;
  updateHomeWifi();
  tap(300, 20);
  assert(showingNetwork && label == network);
  t += 5999;
  updateHomeWifi();
  assert(showingNetwork);
  t++;
  updateHomeWifi();
  assert(!showingNetwork);
  network = string(32, 'W');
  tap(300, 20);
  assert(showingNetwork && label == network);
  tap(300, 20);
  assert(!showingNetwork);
  online = 0;
  updateHomeWifi();
  tap(300, 20);
  assert(label == "Buscando Wi-Fi...");
  online = 3;
  updateHomeWifi();
  assert(!showingNetwork);
  // A six-second timeout can straddle the 32-bit uptime rollover.
  t = UINT32_MAX - 1000;
  tap(300, 20);
  t += 6000;
  updateHomeWifi();
  assert(!showingNetwork);

  // The first touch on a blank display should only wake it.
  tap(30, 211);
  assert(asleep);
  tap(300, 20);
  assert(!asleep && !showingNetwork);
  // Browsing cannot mark previewed photos read or advance the full-size slide.
  tap(160, 205);
  assert(viewingGallery && full == 0);
  tap(160, 20);
  assert(gridPage == 0);
  load();
  assert(thumbs == 12);
  galleryFavs = 123;
  unreadPhotos = ~1ULL;
  t += 50000;
  load();
  assert(full == 0);
  tap(200, 100, -120);
  assert(gridPage == 1);
  tap(60, 80, 150);
  assert(gridPage == 0);
  tap(35, 207);
  assert(gridPage == 4);
  tap(176, 207);
  assert(gridPage == 0);
  assert(galleryFavs == 123 && unreadPhotos == ~1ULL && lightUnread);
  tap(250, 220);
  assert(gridPage == -1 && full == 0);
  // Include partially filled pages and the 64th bit of the favorite mask.
  for (int n = 1; n <= 64; n++) {
    galleryCount = n;
    galleryIndex = 0;
    full = 0;
    for (int i = 0; i < n; i++) {
      tap(160, 20);
      if (i && i % 12 == 0)
        tap(170, 207);
      load();
      assert(gridPage == i / 12);
      if (i == n - 1 && n % 12) {
        tap(319, 179);
        assert(gridPage == i / 12);
      }
      tap(40 + i % 4 * 80, 30 + i % 12 / 4 * 60);
      assert(gridPage == -1 && galleryIndex == i && full == i && !drawing && lightUnread);
    }
  }
  // Test page wrap in both directions and ignore taps before decode.
  tap(160, 20);
  tap(170, 207);
  assert(gridPage == 0);
  tap(310, 170);
  assert(gridPage == 0 && galleryIndex == 63);
  tap(35, 207);
  assert(gridPage == 5);
  tap(250, 220);
  assert(full == 63 && gridPage == -1);

  // The same locations still invoke the established single-photo controls.
  tap(300, 20);
  assert((galleryFavs >> 63) == 1);
  tap(20, 25);
  assert(drawing);
  drawing = false;
  tap(298, 224);
  assert(viewingHome && !viewingGallery && lightUnread);
  tap(260, 207);
  assert(!viewingHome && !lightUnread);
  tap(160, 20);
  assert(gridPage == -1);
  puts("SSID, 32-byte name, timeout, dismissal, reconnect, sleep, grid, navigation, 2080 tile "
       "selections, partial pages, heart, Reply and message passed");
}
