#include <Arduino.h>
#include <memory>
#include <HTTPClient.h>
#include "NetworkWait.h"
#include "Sharing.h"
#include "Inbox.h"
#include "Reunion.h"
#include "Gift.h"
#include "StrokeUndo.h"
Sharing sharing;
uint32_t nextCapture = 0;

#include <LittleFS.h>
#include <LovyanGFX.hpp>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <mbedtls/sha256.h>
#include <HEXBuilder.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include "RelayRoots.h"
#include <esp_timer.h>
#include <time.h>
#include <sys/time.h>

SET_LOOP_TASK_STACK_SIZE(12288);
NetworkWait networkWait;

constexpr int Width = 320;
constexpr int Height = 240;
constexpr int BackButtonWidth = 42;
constexpr int BackButtonHeight = 21;
constexpr int BackButtonX = Width - BackButtonWidth - 4;
constexpr int BackButtonY = Height - BackButtonHeight - 4;
constexpr int FrameSize = 1 + Width * Height * 2;
constexpr int SlideWidth = 280;
constexpr int SlideHeight = 210;
constexpr int SlideSize = SlideWidth * SlideHeight * 2;
constexpr int OptionsSize = 5;
constexpr int TitleWidth = 300;
constexpr int TitleHeight = 44;
constexpr int TitleSize = TitleWidth * TitleHeight * 2;
constexpr int GifWidth = 160;
constexpr int GifHeight = 120;
constexpr int GifFrameSize = GifWidth * GifHeight * 2;
constexpr uint8_t EnvelopeFlag = 1, AnimationFlag = 4, TitleFlag = 8, ImportantFlag = 16;
constexpr int MaxFrameSize = FrameSize + OptionsSize + TitleSize + 2 * SlideSize;
constexpr int Backlight = 21;
constexpr int Speaker = 26;
constexpr uint8_t LightRedPin = 23, LightGreenPin = 22, LightAmberPin = 27;
#if defined(FOR_INES_TEST_GESTURES)
constexpr char CurrentFile[] = "/qa-current.frame";
constexpr char StagedFile[] = "/qa-staged.frame";
#else
constexpr char CurrentFile[] = "/current.frame";
constexpr char StagedFile[] = "/staged.frame";
#endif
constexpr char GalleryFile[] = "/gallery.bin";
constexpr char GalleryStagedFile[] = "/gallery.tmp";
constexpr uint32_t GalleryMagic = 0x50494731; // "PIG1"
constexpr uint32_t GalleryIntervalMs = 12000;
constexpr int MaxGalleryBytes = 524288;
constexpr uint32_t PollInterval = 5000;
constexpr char FirmwareVersion[] = "para-ines/2026-12-24.2";
constexpr uint32_t FirmwarePollInterval = 60000;

class Display : public lgfx::LGFX_Device {
  lgfx::Bus_SPI bus;
  lgfx::Touch_XPT2046 touch;
#if defined(FOR_INES_ILI9341)
  lgfx::Panel_ILI9341 panel;
#else
  lgfx::Panel_ST7789 panel;
#endif

 public:
  Display() {
    auto spi = bus.config();
    spi.spi_host = SPI2_HOST;
    spi.spi_mode = 0;
    spi.spi_3wire = false;
    spi.freq_write = 24000000;
    spi.freq_read = 2000000;
    spi.pin_sclk = 14;
    spi.pin_mosi = 13;
    spi.pin_miso = 12;
    spi.pin_dc = 2;
    bus.config(spi);
    panel.setBus(&bus);

    auto lcd = panel.config();
    lcd.pin_cs = 15;
    lcd.pin_rst = -1;
    lcd.memory_width = lcd.panel_width = 240;
    lcd.memory_height = lcd.panel_height = 320;
    lcd.readable = true;
    lcd.dummy_read_pixel = 8;
    lcd.invert = false;
    panel.config(lcd);
    auto input = touch.config();
    input.x_min = 240;
    input.x_max = 3800;
    input.y_min = 3700;
    input.y_max = 200;
    input.pin_sclk = 25;
    input.pin_mosi = 32;
    input.pin_miso = 39;
    input.pin_cs = 33;
    input.pin_int = 36;
    input.spi_host = SPI3_HOST;
    input.freq = 1000000;
    input.bus_shared = false;
#if !defined(FOR_INES_ILI9341)
    input.offset_rotation = 2;
#endif
    touch.config(input);
    panel.setTouch(&touch);
    setPanel(&panel);
  }

  void reportController() {
    Serial.printf("TFT ID04=%08lx IDD3=%08lx STATUS=%08lx\n",
                  static_cast<unsigned long>(panel.readCommand(0x04, 0, 4)),
                  static_cast<unsigned long>(panel.readCommand(0xd3, 0, 4)),
                  static_cast<unsigned long>(panel.readCommand(0x09, 0, 4)));
  }
};

Display display;
Preferences settings;
String relay, deviceKey, currentEtag;
String pendingOpened, pendingHeart, lastHeart;
String lightMode = "auto";
uint8_t options = 0;
uint32_t targetDay = 0;
int64_t reunionEpoch = 0;
time_t lastCountdownSecond = -1;
uint8_t hourglassFrame = 0;
uint32_t nextHourglassTick = 0;
uint16_t galleryCount = 0;
uint16_t galleryIndex = 0;
uint32_t nextGallerySlide = 0;
uint64_t galleryFavs = 0;
uint64_t unreadPhotos = 0;
LGFX_Sprite hourglassSprite(&display);
LGFX_Sprite countdownSprite(&display);
int slide = 0, slideCount = 1;
uint32_t nextAnimationFrame = 0;
bool revealed = true, asleep = false, touchDown = false;
bool viewingHome = false;
bool viewingGallery = false;
// A negative page means the ordinary full-screen gallery.
int gridPage = -1, nextTile = 0;
constexpr int Tiles = 12;
uint32_t lastInteraction = 0;
bool lightUnread = false;
Inbox inbox;
constexpr char HistoryFile[] = "/history.frame";
bool remoteInput = false, remotePreview = false, remoteGreeting = false;
uint32_t viewGeneration = 1;
String gestureAck, gestureResult;

void restoreLatest() {
  inbox.requested = -1;
  if (inbox.index) {
    options = inbox.latestOptions;
    targetDay = inbox.latestDay;
    slideCount = inbox.latestCount;
    revealed = inbox.latestOpen;
    inbox.index = 0;
    slide = 0;
    LittleFS.remove(HistoryFile);
  }
  if (remotePreview) { revealed = false; remotePreview = false; slide = 0; }
}

int startX, startY, lastX, lastY;
uint32_t wakeUntil = 0;
long renderedDay = -1;
bool filesystemReady = false;
bool pendingAck = false;
uint32_t nextPoll = 0;
uint32_t retryWifiAt = 0;
bool wifiEnabled = false;
uint8_t wifiSlot = 0;

// One NVS entry makes replacing the two fallback profiles atomic. The USB
// primary is independent and remains usable even after a broken download.
String fallbackProfiles;
bool validProfiles(const String &data) {
  const int a = data.indexOf('\n', 33), b = data.indexOf('\n', a + 1);
  return data.length() <= 162 && data.indexOf('\n') == 32 &&
    a >= 34 && a <= 65 && b > a + 1 && b <= a + 33 &&
    data.length() >= b + 9 && data.length() <= b + 64 &&
    data.indexOf('\n', b + 1) == -1;
}
uint32_t nextFirmwarePoll = 0;
String firmwareError;
String rejectedFirmware;
String siteAccess;
String siteOrigin;
bool screenOff = false;
uint8_t greetingKind = 0, previousGreetingPeriod = 0;
long greetingDay = -1, previousGreetingDay = -1;
long morningDismissed = -1, nightDismissed = -1;
String timeZone = "Asia/Dubai", timeZoneRule = "GST-4";
String locationZone;
uint32_t nextLocationPoll = 0;

bool applyTimeZone(const String &name, const String &rule) {
  if (name.isEmpty() || name.length() > 64 || rule.isEmpty() || rule.length() > 96) return false;
  for (char c : name) {
    if (!isalnum(static_cast<unsigned char>(c)) && c != '/' && c != '_' && c != '-' && c != '+') return false;
  }
  for (char c : rule) {
    if (!isalnum(static_cast<unsigned char>(c)) && !strchr("_+-:,./", c)) return false;
  }
  if (name != timeZone || rule != timeZoneRule) {
    if (!settings.putString("tzName", name) || !settings.putString("tzRule", rule)) return false;
    timeZone = name;
    timeZoneRule = rule;
  }
  setenv("TZ", timeZoneRule.c_str(), 1);
  tzset();
  return true;
}

int localHour() {
  const time_t now = time(nullptr);
  struct tm clock;
  return now > 1700000000 && localtime_r(&now, &clock) ? clock.tm_hour : 12;
}

bool setLightMode(const String &mode) {
  if (mode != "auto" && mode != "off" && mode != "amber" && mode != "green" &&
      mode != "red" && mode != "blink") return false;
  if (mode != lightMode) {
    if (!settings.putString("lightMode", mode)) return false;
    lightMode = mode;
  }
  return true;
}

void checkTrafficLight() {
  Serial.printf("LIGHT CHECK mode=%s red=%d green=%d amber=%d\n", lightMode.c_str(),
                digitalRead(LightRedPin), digitalRead(LightGreenPin), digitalRead(LightAmberPin));
}

// The Arduino default accepts a new image before setup() has run.
extern "C" bool verifyRollbackLater() { return true; }
bool verifyingUpdate = false;
bool reportedOverWifi = false;

void confirmFirmware() {
  if (!filesystemReady || display.width() != Width || display.height() != Height ||
      millis() < 30000) return;
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY &&
      esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
    verifyingUpdate = false;
    settings.remove("updateTry");
    Serial.println("UPDATE boot confirmed");
  }
}

void updateTrafficLight() {
  const time_t now = time(nullptr);
  const int hour = localHour();
  const char *state = "off";
  if (now > 1700000000 && hour >= 8 && hour < 22) {
    if (lightMode == "auto") {
      if (lightUnread && currentEtag.startsWith("\"amber-")) state = "amber";
      else if (lightUnread && ((inbox.index ? inbox.latestOptions : options) & ImportantFlag)) state = "blink";
      else if (lightUnread || unreadPhotos) state = "green";
    } else if (lightMode == "amber" || lightMode == "green" || lightMode == "red" || lightMode == "blink") {
      state = lightMode.c_str();
    }
  }

  static char previousState[6] = "";
  static uint32_t stateStarted = 0;
  const uint32_t tick = millis();
  const bool changed = strcmp(state, previousState) != 0;
  if (changed) {
    strcpy(previousState, state);
    stateStarted = tick;
  }
  const bool amber = strcmp(state, "amber") == 0;
  const bool green = strcmp(state, "green") == 0;
  const bool red = strcmp(state, "red") == 0 ||
    (strcmp(state, "blink") == 0 && (tick - stateStarted) % 1000 < 500);
  digitalWrite(LightRedPin, red ? HIGH : LOW);
  digitalWrite(LightGreenPin, green ? HIGH : LOW);
  digitalWrite(LightAmberPin, amber ? HIGH : LOW);
  if (changed) {
#if defined(FOR_INES_TEST_GESTURES)
    Serial.printf("LIGHT STATE %s red=%d green=%d amber=%d\n", state,
                  digitalRead(LightRedPin), digitalRead(LightGreenPin), digitalRead(LightAmberPin));
#endif
  }
}

void markLightRead() {
  if (!lightUnread || inbox.index || remoteInput || remotePreview) return;
  lightUnread = false;
  if (!(options & EnvelopeFlag)) settings.putString("lightRead", currentEtag);
}

bool validEtag(const String &etag) {
  if (etag.length() < 3 || etag.length() > 100 || etag[0] != '"' ||
      etag[etag.length() - 1] != '"') return false;
  for (size_t i = 1; i < etag.length() - 1; ++i) {
    const char c = etag[i];
    if (c < 33 || c > 126 || c == '"' || c == '\\') return false;
  }
  return true;
}

void drawScreenOffButton() {
  display.fillRoundRect(4, BackButtonY, 42, BackButtonHeight, 5, 0x2104);
  display.setTextColor(0xffff);
  display.setTextDatum(middle_center);
  display.setTextSize(1.0f, 1.0f);
  display.setFont(&fonts::Font0);
  display.drawString("Apagar", 25, BackButtonY + BackButtonHeight / 2);
}

long localDay(time_t now = time(nullptr));
bool paintSlide(const char *reason);
void landingScreen(const char *detail, bool showTitle, bool envelope = false, bool home = true);

bool hasActiveReunion() {
  const time_t now = time(nullptr);
  return reunionEpoch > 0 && now > 1700000000 && static_cast<int64_t>(now) < reunionEpoch + 43200;
}

bool isLockScreenVisible() {
  return !asleep && !greetingKind && (viewingHome || viewingGallery || !revealed || currentEtag.isEmpty());
}

bool isGalleryActive() {
  return galleryCount > 0 && !asleep && !greetingKind && viewingGallery;
}

int reunionPillY() {
  if (isGalleryActive()) return 208;
  if (!revealed && !viewingHome && !currentEtag.isEmpty()) return 176;
  return 128;
}

void loadGalleryIndex() {
  galleryCount = 0;
  if (!filesystemReady || !LittleFS.exists(GalleryFile)) return;
  auto file = LittleFS.open(GalleryFile, "r");
  if (!file || file.size() < 16) return;
  uint32_t magic = 0;
  uint16_t count = 0, reserved = 0;
  if (file.read(reinterpret_cast<uint8_t *>(&magic), 4) != 4 ||
      file.read(reinterpret_cast<uint8_t *>(&count), 2) != 2 ||
      file.read(reinterpret_cast<uint8_t *>(&reserved), 2) != 2) return;
  if (magic != GalleryMagic || count == 0 || count > 200 ||
      file.size() < static_cast<size_t>(8 + count * 8)) return;
  galleryCount = count;
  if (galleryIndex >= galleryCount) galleryIndex = 0;
#if defined(FOR_INES_TEST_GESTURES)
  Serial.printf("GALLERY loaded %u photos\n", galleryCount);
#endif
}

void drawHourglass(int x, int y, uint8_t phase) {
  if (!hourglassSprite.getBuffer()) {
    hourglassSprite.setColorDepth(16);
    if (!hourglassSprite.createSprite(18, 18)) return;
  }
  constexpr uint16_t Bg = 0x18c3;
  constexpr uint16_t Cap = 0xd6ba;
  constexpr uint16_t Glass = 0x9c93;
  constexpr uint16_t Sand = 0xfdc4;
  hourglassSprite.fillScreen(Bg);

  if (phase <= 4) {
    // Tiny upright draining sand watch (5 phases)
    const int topLevel = 4 - phase;
    if (topLevel > 0) {
      const int ty = 8 - topLevel;
      const int hw = topLevel;
      hourglassSprite.fillTriangle(9 - hw, ty, 9 + hw, ty, 9, 8, Sand);
    }
    if (phase < 4) {
      for (int sy = 9; sy <= 14; sy += 2) hourglassSprite.drawPixel(9, sy, Sand);
    }
    if (phase > 0) {
      const int by = 14 - phase;
      const int hw = phase;
      hourglassSprite.fillTriangle(9 - hw, 14, 9 + hw, 14, 9, by, Sand);
    }
    hourglassSprite.drawLine(5, 3, 13, 14, Glass);
    hourglassSprite.drawLine(13, 3, 5, 14, Glass);
    hourglassSprite.fillRect(4, 2, 11, 1, Cap);
    hourglassSprite.fillRect(4, 15, 11, 1, Cap);
  } else {
    // Flipping 180 degrees clockwise (phases 5, 6, 7 -> 45, 90, 135 deg)
    const float angle = (phase - 4) * (PI / 4.0f);
    const float c = cosf(angle), s = sinf(angle);
    auto rx = [c, s](float px, float py) { return static_cast<int>(roundf(9.0f + px * c - py * s)); };
    auto ry = [c, s](float px, float py) { return static_cast<int>(roundf(9.0f + px * s + py * c)); };
    hourglassSprite.fillTriangle(
      rx(-3, 5), ry(-3, 5),
      rx(3, 5), ry(3, 5),
      rx(0, 1), ry(0, 1), Sand);
    hourglassSprite.drawLine(rx(-4, -6), ry(-4, -6), rx(4, 5), ry(4, 5), Glass);
    hourglassSprite.drawLine(rx(4, -6), ry(4, -6), rx(-4, 5), ry(-4, 5), Glass);
    hourglassSprite.drawLine(rx(-5, -6), ry(-5, -6), rx(5, -6), ry(5, -6), Cap);
    hourglassSprite.drawLine(rx(-5, 6), ry(-5, 6), rx(5, 6), ry(5, 6), Cap);
  }
  hourglassSprite.pushSprite(x, y);
}

void drawTurkishFlag(int x, int y);

// The LCD font lacks emoji. Draw the snow-capped peaks at native resolution.
void drawMountain(int x, int y) {
  display.fillTriangle(x+8,y+14,x+16,y+3,x+21,y+14,0x7472);
  display.fillTriangle(x+13,y+7,x+16,y+3,x+18,y+7,0xdfff);
  display.fillTriangle(x,y+14,x+9,y,x+18,y+14,0x9d59);
  display.fillTriangle(x+9,y,x+9,y+14,x+18,y+14,0x53b1);
  display.fillTriangle(x+5,y+6,x+9,y,x+13,y+6,0xffff);
  display.fillTriangle(x+7,y+6,x+9,y+9,x+10,y+6,0xffff);
  display.fillTriangle(x,y+14,x+5,y+11,x+12,y+14,0x656c);
  display.fillTriangle(x+7,y+14,x+16,y+11,x+21,y+14,0x454e);
}

void drawReunionTime() {
  if (!hasActiveReunion()) return;
  if (!countdownSprite.getBuffer()) {
    countdownSprite.setColorDepth(16);
    if (!countdownSprite.createSprite(144, 18)) return;
  }
  const time_t now = time(nullptr);
  const auto stage = reunionStage(reunionEpoch, now);
  // A fresh banner and the exact cutover both need the icon painted.
  if (lastCountdownSecond < 0 ||
      stage.mountain != reunionStage(reunionEpoch, lastCountdownSecond).mountain) {
    const int y = reunionPillY() + 6;
    display.fillRect(233, y-1, 23, 17, 0x18c3);
    if (stage.mountain) drawMountain(234, y);
    else drawTurkishFlag(234, y);
  }
  lastCountdownSecond = now;
  const int64_t remaining = stage.target - static_cast<int64_t>(now);
  char label[32];
  if (remaining > 0) {
    const long d = remaining / 86400;
    const long h = (remaining % 86400) / 3600;
    const long m = (remaining % 3600) / 60;
    const long s = remaining % 60;
    if (d > 0) snprintf(label, sizeof(label), "%ldd %02ldh %02ldm %02lds", d, h, m, s);
    else if (h > 0) snprintf(label, sizeof(label), "%ldh %02ldm %02lds", h, m, s);
    else snprintf(label, sizeof(label), "%ldm %02lds", m, s);
  } else {
    snprintf(label, sizeof(label), "Nos vemos hoy!");
  }
  countdownSprite.fillScreen(0x18c3);
  countdownSprite.setTextColor(0xef34);
  countdownSprite.setTextDatum(middle_center);
  countdownSprite.setFont(&fonts::Font2);
  countdownSprite.drawString(label, 72, 9);
  countdownSprite.pushSprite(86, reunionPillY() + 4);
}

void drawTurkishFlag(int x, int y) {
  constexpr uint16_t Red = 0xe042;
  constexpr uint16_t White = 0xffff;
  display.fillRoundRect(x, y, 21, 14, 2, Red);
  // White crescent
  display.fillCircle(x + 8, y + 7, 4, White);
  display.fillCircle(x + 9, y + 7, 3, Red);
  // Miniature 5-point star
  const int sx = x + 15, sy = y + 7;
  display.drawPixel(sx, sy - 2, White);
  display.drawFastHLine(sx - 1, sy - 1, 3, White);
  display.drawFastHLine(sx - 2, sy, 5, White);
  display.drawFastHLine(sx - 1, sy + 1, 3, White);
  display.drawPixel(sx - 1, sy + 2, White);
  display.drawPixel(sx + 1, sy + 2, White);
}

void drawReunionBanner() {
  if (!hasActiveReunion()) return;
  const int py = reunionPillY();
  if (!isGalleryActive()) {
    display.setTextColor(0xb535);
    display.setTextDatum(middle_center);
    display.setTextSize(1.0f, 1.0f);
    display.setFont(&fonts::Font0);
    display.drawString("Nos vemos en", Width / 2, py - 10);
  }
  display.fillRoundRect(59, py, 202, 26, 8, 0x18c3);
  display.drawRoundRect(59, py, 202, 26, 8, 0x5269);
  drawHourglass(65, py + 4, hourglassFrame);
  lastCountdownSecond = -1;
  drawReunionTime();
  nextHourglassTick = millis() + (hourglassFrame < 4 ? 420 : hourglassFrame == 4 ? 350 : 160);
}

void drawBackButton() {
  display.fillRoundRect(BackButtonX, BackButtonY, BackButtonWidth, BackButtonHeight, 5, 0x2104);
  display.setTextColor(0xffff);
  display.setTextDatum(middle_center);
  display.setTextSize(1.0f, 1.0f);
  display.setFont(&fonts::Font0);
  display.drawString("Volver", BackButtonX + BackButtonWidth / 2, BackButtonY + BackButtonHeight / 2);
}

void drawYellowHeart(int cx, int cy) {
  constexpr uint16_t Yellow = 0xffc4;
  constexpr uint16_t Gloss = 0xfff8;
  display.fillCircle(cx - 5, cy - 3, 6, Yellow);
  display.fillCircle(cx + 5, cy - 3, 6, Yellow);
  display.fillTriangle(cx - 11, cy - 1, cx + 11, cy - 1, cx, cy + 11, Yellow);
  display.fillCircle(cx - 6, cy - 5, 2, Gloss);
}

constexpr char ReplyFile[] = "/reply.bin";
constexpr int PadHeight = 192;
uint8_t ink[8 + Width * PadHeight / 8];
bool drawing = false, queued = false, hasInk = false;
StrokeUndo strokeUndo;

void padButton(int x, int y, int w, const char *label) {
  display.fillRoundRect(x, y, w, 34, 8, 0x590b);
  display.setTextColor(0xffff);
  display.setTextDatum(middle_center);
  display.setTextSize(1);
  display.setFont(&fonts::Font2);
  display.drawString(label, x + w / 2, y + 17);
}

void replyButton() {
  padButton(5, 6, 62, queued ? "En cola" : "Reply");
}

void blankPad() {
  memset(ink, 0, sizeof(ink));
  hasInk = false;
  display.fillRect(0, 0, Width, PadHeight, 0xffff);
}

void openPad() {
  drawing = true;
  strokeUndo.begin(ESP.getFreeHeap() > 100000);
  display.fillScreen(0x2104);
  blankPad();
  padButton(4, 199, 70, "Volver");
  padButton(79, 199, 84, "Deshacer");
  padButton(168, 199, 70, "Borrar");
  padButton(243, 199, 73, "Enviar");
}

void undoPad() {
  if (!strokeUndo.restore(ink + 8, hasInk)) return;
  lgfx::rgb565_t row[Width];
  display.startWrite();
  for (int y = 0; y < PadHeight; ++y) {
    for (int x = 0; x < Width; ++x) {
      const bool black = ink[8 + y * (Width / 8) + x / 8] & (128 >> (x % 8));
      row[x] = black ? 0x2104 : 0xffff;
    }
    display.pushImage(0, y, Width, 1, row);
  }
  display.endWrite();
}

void inkLine(int x, int y, int toX, int toY) {
  int steps = max(abs(x - toX), abs(y - toY));
  for (int i = 0; i <= steps; i++) {
    int cx = x + (toX - x) * i / max(1, steps);
    int cy = y + (toY - y) * i / max(1, steps);
    for (int v = max(0, cy - 1); v <= min(PadHeight - 1, cy + 1); v++)
      for (int u = max(0, cx - 1); u <= min(Width - 1, cx + 1); u++)
        ink[8 + v * 40 + u / 8] |= 128 >> (u % 8);
    display.fillRect(cx - 1, cy - 1, 3, 3, 0x2104);
  }
  hasInk = true;
}

void padAction(int x, int y) {
  if (y < PadHeight || abs(x - lastX) > 28 || abs(y - lastY) > 28) return;
  if (x >= 77 && x < 166) { undoPad(); return; }
  if (x >= 166 && x < 241) {
    if (hasInk) {
      strokeUndo.save(ink + 8, hasInk);
      blankPad();
    }
    return;
  }
  if (x >= 241) {
    if (!hasInk) return;
    esp_fill_random(ink, 8);
    auto f = LittleFS.open("/reply.tmp", "w");
    bool ok = f && f.write(ink, sizeof(ink)) == sizeof(ink);
    f.close();
    if (!ok || !LittleFS.rename("/reply.tmp", ReplyFile)) {
      padButton(243, 199, 73, "Reintentar");
      return;
    }
    queued = true;
    nextPoll = 0;
  }
  strokeUndo.clear();
  drawing = false;
  if (!currentEtag.isEmpty() || viewingGallery) paintSlide("pad");
  else landingScreen("", true);
}

void drawHomeButtons() {
  constexpr int BtnY = 194, BtnH = 34, BtnW = 92;
  const int xs[3] = {10, 114, 218};
  const char *labels[3] = {"Apagar", "Fotos", "Mensajes"};
  const bool enabled[3] = {true, galleryCount > 0, !currentEtag.isEmpty()};
  display.setTextDatum(middle_center);
  display.setTextSize(1.0f, 1.0f);
  display.setFont(&fonts::Font2);
  for (int i = 0; i < 3; ++i) {
    display.fillRoundRect(xs[i], BtnY, BtnW, BtnH, 9, enabled[i] ? 0x2104 : 0x18c3);
    display.drawRoundRect(xs[i], BtnY, BtnW, BtnH, 9, enabled[i] ? 0x8a52 : 0x4208);
    display.setTextColor(enabled[i] ? 0xff75 : 0x738e);
    const bool badge = (i == 1 && unreadPhotos) || (i == 2 && lightUnread);
    display.drawString(i == 2 && badge ? "Mensaje" : labels[i], xs[i] + BtnW / 2 - (badge ? 12 : 0), BtnY + BtnH / 2);
    if (badge) {
      display.fillRoundRect(xs[i] + 61, BtnY + 7, 25, 20, 9, i == 2 ? 0xfda0 : 0x5e72);
      display.setTextColor(0x1082);
      display.drawNumber(i == 2 ? 1 : __builtin_popcountll(unreadPhotos), xs[i] + 73, BtnY + 17);
    }
  }
}

void drawGalleryHeart() {
  const bool fav = galleryIndex < 64 && ((galleryFavs >> galleryIndex) & 1ULL);
  display.fillRoundRect(284, 6, 30, 28, 8, fav ? 0x590b : 0x2104);
  display.drawRoundRect(284, 6, 30, 28, 8, fav ? 0xf24d : 0x5269);
  const uint16_t color = fav ? 0xf24d : 0xd6ba;
  const int cx = 299, cy = 19;
  display.fillCircle(cx - 3, cy - 2, 4, color);
  display.fillCircle(cx + 3, cy - 2, 4, color);
  display.fillTriangle(cx - 7, cy - 1, cx + 7, cy - 1, cx, cy + 7, color);
}

void drawGalleryArrows() {
  constexpr uint16_t Bg = 0x2104;
  constexpr uint16_t Border = 0x5269;
  constexpr uint16_t Arrow = 0xff75;
  // Left arrow (previous)
  display.fillRoundRect(4, 104, 24, 32, 7, Bg);
  display.drawRoundRect(4, 104, 24, 32, 7, Border);
  display.drawLine(18, 113, 12, 120, Arrow);
  display.drawLine(19, 113, 13, 120, Arrow);
  display.drawLine(12, 120, 18, 127, Arrow);
  display.drawLine(13, 120, 19, 127, Arrow);
  // Right arrow (next)
  display.fillRoundRect(292, 104, 24, 32, 7, Bg);
  display.drawRoundRect(292, 104, 24, 32, 7, Border);
  display.drawLine(302, 113, 308, 120, Arrow);
  display.drawLine(301, 113, 307, 120, Arrow);
  display.drawLine(308, 120, 302, 127, Arrow);
  display.drawLine(307, 120, 301, 127, Arrow);
}

// Only the plain home page owns this patch of the LCD. Other pages
// (including a sealed envelope) may occupy the same pixels.
bool homeWifiVisible = false;
int lastWifiPhase = -1;
bool showingNetwork = false;
uint32_t networkShownAt = 0;

void showNetworkName() {
  // Read the associated AP, never a saved profile or a pending connection.
  wifi_ap_record_t ap{};
  const bool joined = WiFi.status() == WL_CONNECTED && esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
  ap.ssid[32] = 0;
  const char *name = joined ? reinterpret_cast<const char *>(ap.ssid) :
                     wifiEnabled ? "Buscando Wi-Fi..." : "Sin conexion";
  display.fillRoundRect(8, 5, 264, 31, 8, 0x2104);
  display.setTextDatum(middle_center);
  display.setTextSize(1);
  display.setTextColor(0xffff);
  display.setFont(&fonts::Font2);
  if (display.textWidth(name) > 250) display.setFont(&fonts::Font0);
  display.drawString(name, 140, 20);
  showingNetwork = true;
  networkShownAt = millis();
}

void updateHomeWifi() {
  if (!homeWifiVisible || asleep || screenOff || greetingKind || viewingGallery) return;
  const bool online = WiFi.status() == WL_CONNECTED;
  const int phase = online ? 4 : wifiEnabled ? int((millis() / 360) % 4) : 0;
  if (showingNetwork && (millis() - networkShownAt >= 6000 ||
      (lastWifiPhase == 4) != online)) {
    display.fillRect(8, 5, 264, 31, 0x1082);
    showingNetwork = false;
    if (!sharing.id.isEmpty()) { landingScreen("", true); return; }
  }
  if (phase == lastWifiPhase) return;
  lastWifiPhase = phase;
  constexpr int x = Width - 20, y = 21;
  constexpr uint16_t dim = 0x528a;
  const uint16_t lit = online ? 0xffff : 0xff75;
  display.startWrite();
  display.fillCircle(x, y, 2, online || wifiEnabled ? lit : dim);
  for (int ring = 1; ring <= 3; ++ring) {
    const int radius = 2 + ring * 4;
    display.fillArc(x, y, radius, radius - 1, 225, 315, phase >= ring ? lit : dim);
  }
  display.endWrite();
}

bool drawPhotoPixels(uint16_t index, int tile) {
  if (!galleryCount || index >= galleryCount) return false;
  auto file = LittleFS.open(GalleryFile, "r");
  if (!file || !file.seek(8 + static_cast<size_t>(index) * 8)) return false;
  uint32_t offset = 0, size = 0;
  if (file.read(reinterpret_cast<uint8_t *>(&offset), 4) != 4 ||
      file.read(reinterpret_cast<uint8_t *>(&size), 4) != 4) return false;
  if (size < 128 || size > 32768 || offset + size > file.size()) return false;
  uint8_t *buf = static_cast<uint8_t *>(malloc(size));
  if (!buf) return false;
  const bool ok = file.seek(offset) && file.read(buf, size) == size;
  file.close();
  if (!ok) {
    free(buf);
    return false;
  }
  const bool drawn = tile < 0 ? display.drawJpg(buf, size, 0, 0) :
    display.drawJpg(buf, size, tile % 4 * 80, tile / 4 * 60, 80, 60, 0, 0, 0.25f, 0.25f);
  free(buf);
  return drawn;
}

void showGrid(int page) {
  const int pages = (galleryCount + Tiles - 1) / Tiles;
  if (!pages) return;
  gridPage = (page + pages) % pages;
  nextTile = 0;
  renderedDay = localDay();
  homeWifiVisible = false;
  display.fillScreen(0x1082);
  padButton(6, 193, 56, "<");
  padButton(149, 193, 56, ">");
  padButton(220, 193, 94, "Volver");
  char counter[12];
  snprintf(counter, sizeof(counter), "%d / %d", gridPage + 1, pages);
  display.drawString(counter, 105, 210);
}

bool drawGalleryPhoto(uint16_t index) {
  if (!drawPhotoPixels(index, -1)) return false;
  gridPage = -1;
  renderedDay = localDay();
  homeWifiVisible = false;
  display.fillRoundRect(143, 6, 34, 32, 8, 0x2104);
  for (int i = 0; i < 4; i++)
    display.fillRect(151 + (i % 2) * 10, 13 + (i / 2) * 10, 8, 8, 0xff75);
  if (!remoteInput && index < 64 && (unreadPhotos & (1ULL << index)) && !asleep && !greetingKind) {
    unreadPhotos &= ~(1ULL << index);
    settings.putULong64("newPhotos", unreadPhotos);
  }
  if (hasActiveReunion()) drawReunionBanner();
  replyButton();
  if (galleryCount > 1) drawGalleryArrows();
  drawGalleryHeart();
  drawScreenOffButton();
  drawBackButton();
  nextGallerySlide = millis() + GalleryIntervalMs;
#if defined(FOR_INES_TEST_GESTURES)
  Serial.printf("GALLERY photo %u/%u fav=%d\n", index + 1, galleryCount,
                galleryIndex < 64 ? static_cast<int>((galleryFavs >> galleryIndex) & 1ULL) : 0);
#endif
  return true;
}

void updateGallery() {
  if (!isGalleryActive() || touchDown) return;
  if (gridPage >= 0) {
    // Decode at most one thumbnail between touch scans. Previewing a page
    // never advances the slideshow or consumes unread photo notifications.
    const int index = gridPage * Tiles + nextTile;
    if (nextTile < Tiles && index < galleryCount) {
      const int tile = nextTile++;
      drawPhotoPixels(index, tile);
      display.drawRect(tile % 4 * 80, tile / 4 * 60, 80, 60,
                       index == galleryIndex ? 0xff75 : 0x1082);
    }
    return;
  }
  if (galleryCount < 2 || sharing.active) return;
  if (static_cast<int32_t>(millis() - nextGallerySlide) < 0) return;
  galleryIndex = (galleryIndex + 1) % galleryCount;
  if (!drawGalleryPhoto(galleryIndex)) nextGallerySlide = millis() + 3000;
}

void updateHourglass() {
  if (gridPage >= 0 || !isLockScreenVisible() || !hasActiveReunion()) return;
  const time_t now = time(nullptr);
  if (now > 1700000000 && now != lastCountdownSecond) {
    if (static_cast<int64_t>(now) >= reunionEpoch + 43200) {
      if (!currentEtag.isEmpty()) paintSlide("reunion-ended");
      else landingScreen("Esperando tu mensaje", true);
      return;
    }
    drawReunionTime();
  }
  if (static_cast<int32_t>(millis() - nextHourglassTick) < 0) return;
  hourglassFrame = (hourglassFrame + 1) % 8;
  drawHourglass(65, reunionPillY() + 4, hourglassFrame);
  nextHourglassTick = millis() + (hourglassFrame < 4 ? 420 : hourglassFrame == 4 ? 350 : 160);
}

void landingScreen(const char *detail, bool showTitle, bool envelope, bool home) {
  renderedDay = localDay();
  const bool showReunion = hasActiveReunion();
  showingNetwork = false;
  homeWifiVisible = home && !envelope;
  lastWifiPhase = -1;
  display.fillScreen(0x1082);
  display.setTextColor(0xff75);
  display.setTextDatum(middle_center);
  display.setTextSize(1.0f, 1.0f);
  if (envelope) {
    const int envY = showReunion ? 34 : 45;
    display.drawRoundRect(132, envY, 56, 36, 4, 0xff75);
    display.drawLine(133, envY + 1, 160, envY + 20, 0xff75);
    display.drawLine(187, envY + 1, 160, envY + 20, 0xff75);
    if (showTitle) {
      display.setFont(&fonts::lgfxJapanMinchoP_24);
      display.drawString("Para Inés", Width / 2, showReunion ? 100 : 108);
    }
    display.setFont(&fonts::FreeSans9pt7b);
    display.drawString(detail, Width / 2, showReunion ? 140 : 146);
    if (showReunion) drawReunionBanner();
    drawScreenOffButton();
  } else {
    if (showTitle) {
      display.setFont(&fonts::lgfxJapanMinchoP_24);
      const int tw = display.textWidth("Para Inés");
      const int titleY = showReunion ? 62 : 96;
      const int tx = (Width - 28) / 2;
      display.drawString("Para Inés", tx, titleY);
      drawYellowHeart(tx + tw / 2 + 16, titleY - 1);
    }
    if (showReunion) {
      drawReunionBanner();
    } else if (detail && detail[0]) {
      display.setFont(&fonts::FreeSans9pt7b);
      display.drawString(detail, Width / 2, 136);
    }
    drawHomeButtons();

  }
}

bool setReunionEpoch(int64_t epoch) {
  if (epoch < 0 || (epoch > 0 && (epoch < 1700000000 || epoch > 4133980800LL))) return false;
  if (epoch != reunionEpoch) {
    if (!settings.putLong64("reunionAt", epoch)) return false;
    reunionEpoch = epoch;
    lastCountdownSecond = -1;
    if (isLockScreenVisible()) {
      if (!currentEtag.isEmpty()) paintSlide("reunion");
      else landingScreen("Esperando tu mensaje", true);
    }
  }
  return true;
}

void drawGreeting() {
  const bool morning = greetingKind == 1;
  const uint16_t background = morning ? 0xff5b : 0x1082;
  const uint16_t foreground = morning ? 0x790c : 0xff75;
  homeWifiVisible = false;
  display.fillScreen(background);
  display.fillCircle(Width / 2, 51, 16, morning ? 0xfdc4 : 0xff9b);
  if (morning) {
    for (int i = 0; i < 8; ++i) {
      const float angle = i * PI / 4;
      display.drawLine(160 + 22 * cos(angle), 51 + 22 * sin(angle),
                       160 + 28 * cos(angle), 51 + 28 * sin(angle), 0xfdc4);
    }
  } else {
    display.fillCircle(168, 45, 15, background);
    for (int x : {76, 105, 213, 244}) display.fillCircle(x, x % 23 + 35, 2, foreground);
  }
  display.setTextColor(foreground);
  display.setTextDatum(middle_center);
  display.setFont(&fonts::lgfxJapanMinchoP_24);
  display.drawString(morning ? "Buenos días" : "Buenas noches", Width / 2, 108);
  display.drawString(morning ? "Pani" : "Pilupina", Width / 2, 146);
  display.setFont(&fonts::Font2);
  display.drawString("Toca para continuar", Width / 2, 188);
  drawScreenOffButton();
#if defined(FOR_INES_TEST_GESTURES)
  Serial.printf("GREETING %s day=%ld\n", morning ? "morning" : "night", greetingDay);
#endif
}

void playChime() {
  const unsigned frequencies[] = {523, 659, 784};
  for (unsigned frequency : frequencies) {
    const unsigned halfPeriod = 500000 / frequency;
    const int64_t start = esp_timer_get_time();
    while (esp_timer_get_time() - start < 115000) {
      dacWrite(Speaker, 138);
      delayMicroseconds(halfPeriod);
      dacWrite(Speaker, 118);
      delayMicroseconds(halfPeriod);
    }
    dacWrite(Speaker, 128);
    delay(25);
  }
  dacWrite(Speaker, 128);
#if defined(FOR_INES_TEST_GESTURES)
  Serial.println("CHIME DAC26");
#endif
}

bool validFrameSize(int size) {
  return size == FrameSize || (size >= FrameSize + OptionsSize && size <= MaxFrameSize);
}

bool readFrameOptions(File &file, size_t offset, int size, uint8_t *meta) {
  if (size == FrameSize) return true;
  if (!file.seek(offset + FrameSize) || file.read(meta, OptionsSize) != OptionsSize) return false;
  const uint8_t flags = meta[0];
  if (flags > 31 || ((flags & TitleFlag) && !(flags & EnvelopeFlag))) return false;
  const int remaining = size - FrameSize - OptionsSize - ((flags & TitleFlag) ? TitleSize : 0);
  if (flags & AnimationFlag) {
    return remaining >= GifFrameSize && remaining <= 5 * GifFrameSize && remaining % GifFrameSize == 0;
  }
  return remaining >= 0 && remaining <= 2 * SlideSize && remaining % SlideSize == 0;
}

bool paintEnvelopeTitle() {
  auto file = LittleFS.open(CurrentFile, "r");
  if (!file || !file.seek(currentEtag.length() + 1 + FrameSize + OptionsSize)) return false;
  const int titleY = hasActiveReunion() ? 80 : 86;
  uint8_t bytes[TitleWidth * 2];
  lgfx::rgb565_t row[TitleWidth];
  display.startWrite();
  for (int y = 0; y < TitleHeight; y++) {
    if (file.read(bytes, sizeof(bytes)) != sizeof(bytes)) {
      display.endWrite();
      return false;
    }
    for (int x = 0; x < TitleWidth; x++) row[x] = (uint16_t(bytes[x * 2]) << 8) | bytes[x * 2 + 1];
    display.pushImage(10, titleY + y, TitleWidth, 1, row);
  }
  display.endWrite();
  return true;
}

long localDay(time_t now) {
  if (now <= 1700000000) return -1;
  struct tm local, utc;
  if (!localtime_r(&now, &local) || !gmtime_r(&now, &utc)) return -1;
  long day = now / 86400;
  if (local.tm_year > utc.tm_year ||
      (local.tm_year == utc.tm_year && local.tm_yday > utc.tm_yday)) ++day;
  if (local.tm_year < utc.tm_year ||
      (local.tm_year == utc.tm_year && local.tm_yday < utc.tm_yday)) --day;
  return day;
}

void messageNavigation() {
  if (!inbox.older) return;
  drawGalleryArrows();
  display.fillRoundRect(127, 215, 66, 21, 5, 0x2104);
  display.setFont(&fonts::Font2);
  display.setTextDatum(middle_center);
  display.setTextColor(0xffff);
  display.drawString(String(inbox.older+1-inbox.index)+"/"+String(inbox.older+1),160,225);
}

void drawControls() {
  if (drawing) return;
  replyButton();
  if (targetDay && renderedDay >= 0) {
    char label[32];
    const long days = static_cast<long>(targetDay) - renderedDay;
    if (days > 1) snprintf(label, sizeof(label), "Faltan %ld dias", days);
    else snprintf(label, sizeof(label), "%s", days == 1 ? "Falta 1 dia" : days == 0 ? "Es hoy" : "Ya paso");
    display.fillRoundRect(71, 12, 123, 28, 8, 0x2104);
    display.setTextColor(0xffff);
    display.setTextDatum(middle_center);
    display.setFont(&fonts::Font2);
    display.drawString(label, 132, 26);
  }
  if (!inbox.index) {
    display.fillRoundRect(260, 10, 48, 42, 12, 0x590b);
    const bool sent = lastHeart == currentEtag;
    const uint16_t heart = sent || pendingHeart == currentEtag ? 0xf24d : 0xff5d;
    display.fillCircle(279, 26, 6, heart);
    display.fillCircle(289, 26, 6, heart);
    display.fillTriangle(273, 28, 295, 28, 284, 40, heart);
  }
  messageNavigation();
  if (slideCount > 1 && !(options & AnimationFlag)) {
    display.fillRoundRect(200, 12, 36, 23, 7, 0x2104);
    display.setTextColor(0xffff);
    display.setTextDatum(middle_center);
    display.setFont(&fonts::Font2);
    display.drawString(String(slide + 1) + "/" + String(slideCount), 218, 24);
  }
  display.fillRoundRect(BackButtonX, BackButtonY, BackButtonWidth, BackButtonHeight, 5, 0x2104);
  display.setTextColor(0xffff);
  display.setTextDatum(middle_center);
  display.setFont(&fonts::Font0);
  display.drawString("Volver", BackButtonX + BackButtonWidth / 2, BackButtonY + BackButtonHeight / 2);
  drawScreenOffButton();
}

void drawChristmasGift() {
  homeWifiVisible = showingNetwork = false;
  constexpr uint16_t Pine=0x01c5, Holly=0x02ea, Red=0xc0e5, Ruby=0x8004;
  constexpr uint16_t Gold=0xfe68, Light=0xff76, Cream=0xffbc, Shadow=0xaa62;
  display.fillScreen(Pine);
  for(int row=0;row<10;row++) for(int x=12+(row%2)*14;x<320;x+=30) {
    int y=12+row*24;
    display.drawFastHLine(x-3,y,7,Holly);
    display.drawFastVLine(x,y-3,7,Holly);
    if ((x/30+row)%3==0) display.drawPixel(x,y,Light);
  }
  display.fillRect(80,0,27,240,Ruby);
  display.fillRect(81,0,23,240,Red);
  display.drawFastVLine(83,0,240,Gold);
  display.drawFastVLine(101,0,240,Gold);
  display.fillRect(0,53,320,27,Ruby);
  display.fillRect(0,54,320,23,Red);
  display.drawFastHLine(0,56,320,Gold);
  display.drawFastHLine(0,74,320,Gold);
  // Satin loops, folded tails and a knotted cord threaded through the tag.
  for(int side : {-1,1}) {
    int a=92+side*36, b=92+side*25;
    display.fillTriangle(92,62,a,111,b,105,Gold);
    display.fillTriangle(92,62,b,105,b-side*12,114,Shadow);
    display.fillTriangle(92,56,a,29,a,72,Shadow);
    display.fillTriangle(92,67,a,29,a,64,Gold);
    display.fillCircle(a,47,18,Gold);
    display.fillCircle(a,48,12,Shadow);
    display.fillTriangle(92,64,a,53,a,65,Light);
    display.fillTriangle(92,60,a,38,a,53,Shadow);
  }
  display.drawLine(92,66,139,98,Light);
  display.drawLine(93,66,140,98,Light);
  display.fillRoundRect(126,81,153,42,6,0x0103);
  display.fillRoundRect(124,78,153,42,6,Cream);
  display.fillCircle(136,99,5,Shadow);
  display.fillCircle(136,99,3,Pine);
  display.drawLine(92,66,136,99,Gold);
  display.fillRoundRect(79,52,27,25,7,Shadow);
  display.fillRoundRect(80,51,24,22,7,Gold);
  display.drawFastHLine(86,54,12,Light);
  display.setTextDatum(middle_center);
  display.setTextSize(1);
  display.setFont(&fonts::lgfxJapanMinchoP_24);
  display.setTextColor(Ruby);
  display.drawString("Para Inés",207,98);
  display.fillRoundRect(48,128,224,28,10,Pine);
  display.setTextColor(Cream);
  display.setFont(&fonts::FreeSans9pt7b);
  display.drawString("Toca para abrir tu regalo",160,142);
  if (hasActiveReunion()) drawReunionBanner();
  drawScreenOffButton();
}

bool paintSlide(const char *reason) {
  if (drawing) return true;
  renderedDay = localDay();
  if (greetingKind) {
    drawGreeting();
    return true;
  }
  if (viewingGallery && galleryCount > 0) {
    if (gridPage >= 0) showGrid(gridPage);
    else drawGalleryPhoto(galleryIndex);
    return true;
  }
  if (viewingHome) {
    landingScreen("", true);
#if defined(FOR_INES_TEST_GESTURES)
    Serial.printf("HOME %s\n", currentEtag.c_str());
#endif
    return true;
  }
  if (!revealed) {
    if (christmasGift(currentEtag, revealed)) drawChristmasGift();
    else {
      landingScreen("Toca para abrir", !(options & TitleFlag), true);
      if ((options & TitleFlag) && !paintEnvelopeTitle()) return false;
    }
    messageNavigation();
#if defined(FOR_INES_TEST_GESTURES)
    Serial.printf("ENVELOPE %s\n", currentEtag.c_str());
#endif
    return true;
  }

  auto file = LittleFS.open(inbox.index ? HistoryFile : CurrentFile, "r");
  const bool extra = slide > 0;
  const bool animated = options & AnimationFlag;
  const int sourceWidth = extra ? (animated ? GifWidth : SlideWidth) : Width;
  const int sourceHeight = extra ? (animated ? GifHeight : SlideHeight) : Height;
  const size_t offset = extra ? FrameSize + OptionsSize + ((options & TitleFlag) ? TitleSize : 0) +
      (slide - 1) * sourceWidth * sourceHeight * 2 : 1;
  if (!file || !file.seek((inbox.index ? 0 : currentEtag.length() + 1) + offset)) return false;

  constexpr int CheckX[] = {5, 105, 245, 314};
  constexpr int CheckY[] = {7, 81, 163, 233};
  uint16_t expected[4] = {};
  lgfx::rgb565_t row[Width];
  uint8_t bytes[Width * 2];
  uint32_t frameHash = 2166136261u;
  int lastSourceY = -1;
#if defined(FOR_INES_TEST_GESTURES)
  const bool verify = true;
#else
  constexpr bool verify = false;
#endif

  homeWifiVisible = false;
  display.startWrite();
  for (int y = 0; y < Height; ++y) {
    const int sourceY = y * sourceHeight / Height;
    if (sourceY != lastSourceY) {
      if (file.read(bytes, sourceWidth * 2) != sourceWidth * 2) {
        display.endWrite();
        return false;
      }
      if (verify) {
        for (int i = 0; i < sourceWidth * 2; i++) frameHash = (frameHash ^ bytes[i]) * 16777619u;
      }
      lastSourceY = sourceY;
    }
    for (int x = 0; x < Width; ++x) {
      const int ix = x * sourceWidth / Width * 2;
      row[x] = (uint16_t(bytes[ix]) << 8) | bytes[ix + 1];
    }
    for (size_t i = 0; i < 4; ++i) {
      if (CheckY[i] == y) expected[i] = row[CheckX[i]].raw;
    }
    display.pushImage(0, y, Width, 1, row);
  }
  display.endWrite();

  if (verify) {
    unsigned matching = 0;
    for (size_t i = 0; i < 4; ++i) {
      if (display.readPixel(CheckX[i], CheckY[i]) == expected[i]) ++matching;
    }
    Serial.printf("FRAME %s FNV1A=%08lx LCD=%u/4 %s slide=%d/%d day=%ld\n", currentEtag.c_str(),
                  static_cast<unsigned long>(frameHash), matching, reason, slide + 1, slideCount, renderedDay);
  }
  drawControls();
  if (animated) nextAnimationFrame = millis() + 450;
  if (verify && targetDay && renderedDay >= 0) {
    Serial.printf("COUNTDOWN %ld days\n", static_cast<long>(targetDay) - renderedDay);
  }
  return true;
}

bool drawSavedFrame(bool chime) {
  restoreLatest();
  ++viewGeneration;
  auto file = LittleFS.open(CurrentFile, "r");
  const String etag = file.readStringUntil('\n');
  const int size = file.size() - file.position();
  if (!validEtag(etag) || !validFrameSize(size)) return false;

  const auto bodyOffset = file.position();
  const int chimeFlag = file.read();
  if (chimeFlag != 0 && chimeFlag != 1) return false;
  uint8_t meta[OptionsSize] = {};
  if (!readFrameOptions(file, bodyOffset, size, meta)) return false;
  file.close();
  options = meta[0];
  targetDay = (uint32_t(meta[1]) << 24) | (uint32_t(meta[2]) << 16) |
    (uint32_t(meta[3]) << 8) | meta[4];
  const int imageBytes = size - FrameSize - OptionsSize - ((options & TitleFlag) ? TitleSize : 0);
  slideCount = size == FrameSize ? 1 : 1 + imageBytes / ((options & AnimationFlag) ? GifFrameSize : SlideSize);
  const bool changed = etag != currentEtag;
  if (changed) {
    slide = 0;
    viewingHome = false;
    viewingGallery = false;
    gridPage = -1;
    lastInteraction = millis();
  }
  currentEtag = etag;
  const bool savedOpen = (options & 1) && settings.getString("revealed") == etag;
  revealed = !(options & 1) || savedOpen;
  lightUnread = !savedOpen &&
    ((options & EnvelopeFlag) || settings.getString("lightRead", "") != etag);
  if (changed && etag.startsWith("\"amber-")) {
    viewingHome = true;
    screenOff = false;
  }
  if (!paintSlide(chime ? "live" : "restored")) return false;
  if (changed && savedOpen) pendingOpened = etag;
  updateScreenTime();
  if (chime && chimeFlag == 1 && !asleep) playChime();
  return true;
}

void updateScreenTime() {
  const time_t now = time(nullptr);
  struct tm clock;
  const bool clockReady = now > 1700000000 && localtime_r(&now, &clock);
  const int hour = clockReady ? clock.tm_hour : 12;
  const int minuteOfDay = hour * 60 + (clockReady ? clock.tm_min : 0);
  const long day = clockReady ? localDay(now) : -1;
  constexpr int MorningStart = 5 * 60 + 30;
  uint8_t period = 0;
  long periodDay = day;
  if (day >= 0) {
    if (minuteOfDay >= MorningStart && hour < 11) period = 1;
    else if (hour >= 21 || minuteOfDay < MorningStart) {
      period = 2;
      if (minuteOfDay < MorningStart) periodDay--;
    }
  }
  if (!sharing.active) remoteGreeting = false;
  if (period != previousGreetingPeriod || periodDay != previousGreetingDay) {
    remoteGreeting = false;
    if (period) screenOff = false;
    previousGreetingPeriod = period;
    previousGreetingDay = periodDay;
  }
  const uint8_t nextGreeting = !remoteGreeting && period &&
    (period == 1 ? morningDismissed : nightDismissed) != periodDay ? period : 0;
  const bool greetingChanged = greetingKind != nextGreeting || greetingDay != periodDay;
  if (greetingChanged) ++viewGeneration;
  greetingKind = nextGreeting;
  greetingDay = periodDay;
  const bool wakeOverride = wakeUntil && static_cast<int32_t>(wakeUntil - millis()) > 0;
  if (!wakeOverride) wakeUntil = 0;
  const bool sleep = screenOff ||
    ((options & 2) && (hour >= 22 || hour < 8) && !wakeOverride && !greetingKind);
  if (sleep != asleep) {
    ++viewGeneration;
    asleep = sleep;
    digitalWrite(Backlight, asleep ? LOW : HIGH);
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println(asleep ? "BACKLIGHT off" : "BACKLIGHT on");
#endif
  }
  if (greetingChanged) {
    if (greetingKind) drawGreeting();
    else if (!currentEtag.isEmpty()) paintSlide("greeting-ended");
    else landingScreen("Esperando tu mensaje", true);
  }
  if (!asleep && !greetingKind && renderedDay != localDay()) {
    if ((targetDay || reunionEpoch > 0) && !currentEtag.isEmpty()) paintSlide("countdown");
    else if (reunionEpoch > 0 && currentEtag.isEmpty()) landingScreen("Esperando tu mensaje", true);
  }
}

void updateIdleHome() {
  if (viewingHome || viewingGallery || !revealed || asleep || touchDown || greetingKind || currentEtag.isEmpty() ||
      static_cast<uint32_t>(millis() - lastInteraction) < 300000) return;
  markLightRead();
  restoreLatest();
  ++viewGeneration;
  viewingHome = true;
  paintSlide("idle-home");
}

void refreshSharingBanner() {
  if (!sharing.active && remotePreview) restoreLatest();
  if (drawing || showingNetwork) return;
  if (sharing.active) {
    if (asleep || screenOff) return;
    if (homeWifiVisible) padButton(80, 5, 160, "En vivo - Parar");
    else padButton(74, 5, 56, "En vivo");
  } else if (currentEtag.isEmpty() && !viewingGallery && !greetingKind) {
    landingScreen("Esperando tu mensaje", true);
  } else {
    paintSlide("support-end");
  }
}

void handleGesture(int x, int y, int dx, int dy) {
  lastInteraction = millis();
  if (asleep) {
    screenOff = false;
    wakeUntil = millis() + 60000;
    updateScreenTime();
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("SCREEN wake-only");
#endif
    return;
  }
  const bool onHomeMenu = !greetingKind && !viewingGallery && (viewingHome || currentEtag.isEmpty());
  const bool tap = abs(dx) <= 25 && abs(dy) <= 25;
  if (tap && sharing.active && !showingNetwork && y < 42 &&
      (homeWifiVisible ? (x >= 80 && x < 240) : (x >= 74 && x < 130))) {
    sharing.stop();
    refreshSharingBanner();
    nextCapture = 0;
    return;
  }
  if (inbox.busy) return;
  // A physical interaction supersedes deferred navigation from the dashboard.
  if (!remoteInput) inbox.requested = -1;
  if (onHomeMenu && homeWifiVisible && tap && x >= 274 && y < 48) {
    if (showingNetwork) networkShownAt = millis() - 6000;
    else showNetworkName();
    return;
  }
  if (isGalleryActive() && gridPage >= 0) {
    if (abs(dx) > 45 && abs(dx) > 2 * abs(dy)) showGrid(gridPage + (dx < 0 ? 1 : -1));
    else if (tap && y < 180) {
      int slot = y / 60 * 4 + x / 80;
      int index = gridPage * Tiles + slot;
      if (slot < nextTile && index < galleryCount && drawGalleryPhoto(index)) galleryIndex = index;
    } else if (tap && y >= 184) {
      if (x < 72) showGrid(gridPage - 1);
      else if (x >= 214) drawGalleryPhoto(galleryIndex);
      else if (x >= 140) showGrid(gridPage + 1);
    }
    return;
  }
  if (isGalleryActive() && tap && x >= 132 && x < 188 && y < 48) {
    showGrid(galleryIndex / Tiles);
    return;
  }
  if (!onHomeMenu && !greetingKind && (viewingGallery || revealed) &&
      x < 72 && y < 48 && abs(dx) <= 25 && abs(dy) <= 25) {
    if (queued) return;
    openPad();
    return;
  }
  if (!onHomeMenu && abs(dx) <= 25 && abs(dy) <= 25 && x >= 0 && x <= 51 && y >= BackButtonY - 5) {
    screenOff = true;
    updateScreenTime();
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("SCREEN manual-off");
#endif
    return;
  }
  if (greetingKind) {
    if (abs(dx) > 25 || abs(dy) > 25) return;
    if (remoteInput) { remoteGreeting = true; updateScreenTime(); return; }
    if (greetingKind == 1) {
      morningDismissed = greetingDay;
      settings.putLong("morningRead", greetingDay);
    } else {
      nightDismissed = greetingDay;
      settings.putLong("nightRead", greetingDay);
    }
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("GREETING dismissed");
#endif
    updateScreenTime();
    return;
  }
  const bool edge = tap && y >= 76 && y <= 164 && (x <= 40 || x >= 280);
  const bool swipe = abs(dx) > 45 && abs(dx) > 2 * abs(dy);
  if (!onHomeMenu && !viewingGallery && inbox.older &&
      (edge || (swipe && (!revealed || slideCount == 1 || (options & AnimationFlag))))) {
    inbox.requested = inbox.adjacent(edge ? x <= 40 : dx > 0);
    return;
  }
  if (abs(dx) > 45 && abs(dx) > 2 * abs(dy)) {
    if (isGalleryActive() && galleryCount > 1) {
      galleryIndex = (galleryIndex + (dx < 0 ? 1 : galleryCount - 1)) % galleryCount;
      drawGalleryPhoto(galleryIndex);
      return;
    }
    if (revealed && !viewingHome && !viewingGallery && slideCount > 1 && !(options & AnimationFlag)) {
      slide = (slide + (dx < 0 ? 1 : slideCount - 1)) % slideCount;
      paintSlide("swipe");
    }
    return;
  }
  if (abs(dx) > 25 || abs(dy) > 25) return;
  if (viewingGallery) {
    if (x >= BackButtonX - 5 && x < Width && y >= BackButtonY - 5 && y < Height) {
      viewingGallery = false;
      viewingHome = true;
      if (!currentEtag.isEmpty()) paintSlide("gallery-back");
      else landingScreen("", true);
    } else if (x >= 268 && y <= 50 && galleryIndex < 64) {
      galleryFavs ^= (1ULL << galleryIndex);
      settings.putULong64("galFavs", galleryFavs);
      drawGalleryHeart();
#if defined(FOR_INES_TEST_GESTURES)
      Serial.printf("GALLERY fav %u=%d\n", galleryIndex + 1,
                    static_cast<int>((galleryFavs >> galleryIndex) & 1ULL));
#endif
    } else if (galleryCount > 1 && y >= 76 && y <= 164 && x <= 40) {
      galleryIndex = (galleryIndex + galleryCount - 1) % galleryCount;
      drawGalleryPhoto(galleryIndex);
    } else if (galleryCount > 1 && y >= 76 && y <= 164 && x >= 280) {
      galleryIndex = (galleryIndex + 1) % galleryCount;
      drawGalleryPhoto(galleryIndex);
    }
    return;
  }
  if (onHomeMenu) {
    if (y >= 184) {
      if (x <= 108) {
        screenOff = true;
        updateScreenTime();
#if defined(FOR_INES_TEST_GESTURES)
        Serial.println("SCREEN manual-off");
#endif
      } else if (x <= 211) {
        if (galleryCount > 0) {
          viewingGallery = true;
          if (unreadPhotos) galleryIndex = __builtin_ctzll(unreadPhotos);
          if (!drawGalleryPhoto(galleryIndex)) viewingGallery = false;
        }
      } else if (!currentEtag.isEmpty()) {
        viewingHome = false;
        viewingGallery = false;
        if (!paintSlide("reopen")) viewingHome = true;
        else if (revealed) markLightRead();
      }
    }
    return;
  }
  if (currentEtag.isEmpty()) return;
  if (!revealed) {
    revealed = true;
    if (!paintSlide("reveal")) {
      revealed = false;
      return;
    }
    if (remoteInput) { remotePreview = true; return; }
    settings.putString("revealed", currentEtag);
    markLightRead();
    pendingOpened = currentEtag;
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("QUEUED OPENED " + pendingOpened);
#endif
  } else if (x >= BackButtonX - 5 && x < Width && y >= BackButtonY - 5 && y < Height) {
    markLightRead();
    restoreLatest();
    viewingHome = true;
    paintSlide("back");
  } else if (!inbox.index && x >= 252 && y <= 62 && lastHeart != currentEtag && pendingHeart != currentEtag) {
    markLightRead();
    pendingHeart = currentEtag;
    settings.putString("heart", pendingHeart);
    drawControls();
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("QUEUED HEART " + pendingHeart);
#endif
  }
}

// Only the real touchscreen can send reactions, draw a reply or reveal network details.
bool applyRemote(int x,int y,int dx,int dy) {
  if (!sharing.active || drawing || showingNetwork || touchDown || inbox.busy) return false;
  const bool home = !greetingKind && !viewingGallery && (viewingHome || currentEtag.isEmpty());
  if (!asleep && y < 48 && ((home && x >= 274) ||
      (homeWifiVisible ? (x >= 80 && x < 240) : (x >= 74 && x < 130)))) return false;
  if (!asleep && !home && !greetingKind && gridPage < 0 && (viewingGallery || revealed) &&
      ((x < 72 && y < 48) || (x >= 252 && y <= 62))) return false;
  remoteInput = true;
  handleGesture(x,y,dx,dy);
  remoteInput = false;
  ++viewGeneration;
  return true;
}

void readTouch() {
  uint16_t x, y;
  if (display.getTouch(&x, &y) && x < Width && y < Height) {
    if (drawing && y < PadHeight && (!touchDown || startY < PadHeight)) {
      if (!touchDown) strokeUndo.save(ink + 8, hasInk);
      if (touchDown && lastY < PadHeight) inkLine(lastX, lastY, x, y);
      else inkLine(x, y, x, y);
    }
    if (!touchDown) {
      ++viewGeneration;
      startX = x;
      startY = y;
      touchDown = true;
      lastInteraction = millis();
    }
    lastX = x;
    lastY = y;
  } else if (touchDown) {
    touchDown = false;
    if (remotePreview && !drawing && !asleep) {
      // The stop button must work on the first tap, even during a preview.
      if (startY < 42 && startX >= 74 && startX < 130 && sharing.active) {
        sharing.stop();
        nextCapture = 0;
      }
      restoreLatest();
      paintSlide("local");
      return;
    }
    if (drawing) padAction(startX, startY);
    else handleGesture(startX, startY, lastX - startX, lastY - startY);
  }
}

void finishHeart(String etag, bool accepted) {
  if (pendingHeart != etag || etag.isEmpty()) return;
  if (accepted) {
    lastHeart = etag;
    settings.putString("lastheart", etag);
  }
  pendingHeart = "";
  settings.remove("heart");
  if (currentEtag == etag && revealed && !viewingHome && !viewingGallery && !greetingKind && !inbox.index) drawControls();
}

// Do not run network polling or serial provisioning recursively here.
uint32_t lastTouchScan = 0, maxScanGap = 0, networkScans = 0;

void serviceDisplay() {
  const uint32_t now = millis();
  if (lastTouchScan) maxScanGap = max(maxScanGap, now - lastTouchScan);
  lastTouchScan = now;
  readTouch();
  static uint32_t lastBadge = 0;
  if (sharing.expire(now) || (sharing.active && now - lastBadge >= 250)) {
    lastBadge = now;
    refreshSharingBanner();
  }
  if (drawing) { updateTrafficLight(); return; }
  updateScreenTime();
  updateIdleHome();
  updateGallery();
  updateHourglass();
  updateTrafficLight();
  updateHomeWifi();
  if (!inbox.busy && revealed && !viewingHome && !viewingGallery && !asleep && !greetingKind && (options & AnimationFlag) &&
      static_cast<int32_t>(millis() - nextAnimationFrame) >= 0) {
    slide = (slide + 1) % slideCount;
    if (!paintSlide("gif")) nextAnimationFrame = millis() + 1500;
  }
}

void serviceDuringNetwork() {
  ++networkScans;
  serviceDisplay();
}

int getResponse(HTTPClient &http) {
  int result;
  networkWait.run([&] { result = http.GET(); }, serviceDuringNetwork);
  return result;
}

int sendBody(HTTPClient &http, const String &body) {
  int result;
  networkWait.run([&] { result = http.POST(body); }, serviceDuringNetwork);
  return result;
}

int downloadTo(HTTPClient &http, Stream &file) {
  int result;
  networkWait.run([&] { result = http.writeToStream(&file); }, serviceDuringNetwork);
  return result;
}

void locateTimeZone() {
  nextLocationPoll = millis() + 300000;
  NetworkClientSecure client;
  client.setCACert(RelayRoots);
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(4000);
  if (!http.begin(client, "https://ipwho.is/?fields=success,timezone.id")) return;
  if (getResponse(http) != 200 || http.getSize() > 512) return;
  String body;
  networkWait.run([&] { body = http.getString(); }, serviceDuringNetwork);
  if (body.length() > 512) return;
  body.replace(" ", ""); body.replace("\n", ""); body.replace("\r", ""); body.replace("\t", "");
  if (body.indexOf("\"success\":true") < 0) return;
  const int start = body.indexOf("\"id\":\"");
  if (start < 0) return;
  const int end = body.indexOf('"', start + 6);
  if (end < 0) return;
  const String zone = body.substring(start + 6, end);
  if (zone.isEmpty() || zone.length() > 64) return;
  for (char c : zone) {
    if (!isalnum(static_cast<unsigned char>(c)) && !strchr("/_+-", c)) return;
  }
  if (zone != locationZone) {
    locationZone = zone;
    settings.putString("geoZone", zone);
  }
  nextLocationPoll = millis() + 86400000;
#if defined(FOR_INES_TEST_GESTURES)
  Serial.println("LOCATION TIMEZONE " + locationZone);
#endif
}

bool connectRequest(HTTPClient &http, NetworkClientSecure &client, const char *path) {
  client.setCACert(RelayRoots);
  http.setConnectTimeout(4000);
  http.setTimeout(7000);
  if (!http.begin(client, relay + path)) return false;
  http.addHeader("Authorization", "Bearer " + deviceKey);
  if (!siteAccess.isEmpty() && relay == siteOrigin) {
    http.addHeader("OAI-Sites-Authorization", "Bearer " + siteAccess);
  }
  return true;
}

int postReceipt(const char *path, const String &etag) {
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, path)) return -1;
  http.addHeader("Content-Type", "application/json");
  const String tag = etag.substring(1, etag.length() - 1);
  const int result = sendBody(http, "{\"etag\":\"\\\"" + tag + "\\\"\"}");
  return result;
}

bool receiptFinished(int result) {
  return (result >= 200 && result < 300) || result == 409;
}

void sendDrawing() {
  if (!queued || drawing) return;
  auto f = LittleFS.open(ReplyFile, "r");
  if (!f || f.size() != sizeof(ink) || f.read(ink, sizeof(ink)) != sizeof(ink)) return;
  f.close();
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, "/api/drawing")) return;
  http.addHeader("Content-Type", "application/octet-stream");
  int status;
  networkWait.run([&] { status = http.POST(ink, sizeof(ink)); }, serviceDuringNetwork);
  if (status == 204 && LittleFS.remove(ReplyFile)) {
    queued = false;
    if (!asleep && !greetingKind && gridPage < 0 && (viewingGallery || (!viewingHome && revealed && !currentEtag.isEmpty()))) replyButton();
  }
}

void reportDevice() {
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, "/api/device")) return;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Network-Revision", fallbackProfiles.isEmpty() ? "none" : fallbackProfiles.substring(0, 32));
  // Aggregate timing only, never touch coordinates or content.
  http.addHeader("X-Display-Scans", String(networkScans));
  http.addHeader("X-Display-Max-Gap-Ms", String(maxScanGap));
  networkScans = maxScanGap = 0;
  const int result = sendBody(http, String("{\"version\":\"") + FirmwareVersion +
    "\",\"transport\":\"wifi\",\"timezone\":\"" + timeZone +
    "\",\"error\":\"" + firmwareError + "\"}");
  if (result == 200 && http.getSize() > 0 && http.getSize() <= 162) {
    String data;
    networkWait.run([&] { data = http.getString(); }, serviceDuringNetwork);
    if (data.length() == http.getSize() && validProfiles(data) &&
        settings.putString("fallback", data) && settings.getString("fallback") == data) {
      fallbackProfiles = data;
      // Report only the opaque revision after reading back the whole value.
      http.end();
      return;
    }
  }
  if (result == 204) {
    reportedOverWifi = true;
    confirmFirmware();
  } else Serial.printf("RELAY HTTP %d\n", result);
}

void pollFirmware() {
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, "/api/firmware")) return;
  const char *headers[] = {"X-Firmware-Version", "X-Firmware-SHA256"};
  http.collectHeaders(headers, 2);
  http.addHeader("If-None-Match", String("\"") + FirmwareVersion + "\"");
  const int result = getResponse(http);
  if (result == 204 || result == 304) {
    if (rejectedFirmware.isEmpty()) firmwareError = "";
    return;
  }
  const String version = http.header("X-Firmware-Version");
  const String sha256 = http.header("X-Firmware-SHA256");
  const int size = http.getSize();
  if (result != 200 || !version.startsWith("para-ines/") || version.length() > 64 ||
      sha256.length() != 64 || size < 65536 || size > 0x180000) {
    firmwareError = "Invalid update response";
    return;
  }
  if (version == FirmwareVersion) return;
  if (version == rejectedFirmware) return;
  if (drawing) return;
  if (!Update.begin(size) || !Update.setSHA256(sha256.c_str())) {
    Update.abort();
    firmwareError = "Cannot prepare update";
    return;
  }
  landingScreen("Actualizando...", true, false, false);
#if defined(FOR_INES_TEST_GESTURES)
  Serial.println("UPDATE downloading " + version);
#endif
  const size_t received = Update.writeStream(*http.getStreamPtr());
  if (received != static_cast<size_t>(size) || Update.hasError()) {
    Update.abort();
    firmwareError = "Download or checksum failed";
    paintSlide("update-failed");
    Serial.println("UPDATE failed");
    return;
  }
  if (!settings.putString("updateTry", version) || !Update.end()) {
    Update.abort();
    settings.remove("updateTry");
    firmwareError = "Cannot verify or activate update";
    paintSlide("update-failed");
    return;
  }
#if defined(FOR_INES_TEST_GESTURES)
  Serial.println("UPDATE installed " + version);
#endif
  http.end();
  delay(250);
  ESP.restart();
}

bool commitFrame(const String &etag, int received) {
  bool valid = validFrameSize(received);
  if (valid) {
    auto candidate = LittleFS.open(StagedFile, "r");
    if (!candidate || !candidate.seek(etag.length() + 1)) {
      valid = false;
    } else {
      const int flag = candidate.read();
      valid = flag == 0 || flag == 1;
      uint8_t meta[OptionsSize] = {};
      if (valid) valid = readFrameOptions(candidate, etag.length() + 1, received, meta);
    }
  }
  if (!valid || !LittleFS.rename(StagedFile, CurrentFile)) {
    LittleFS.remove(StagedFile);
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("FRAME staging failed");
#endif
    return false;
  }
  return drawSavedFrame(etag != currentEtag);
}

String galleryHash, galleryWanted, galleryConfirmed;
uint32_t nextGallerySync = 0;

// Hash the saved bytes, including the directory and revision nonce.
String galleryDigest(const char *path) {
  auto f = LittleFS.open(path, "r");
  if (!f || f.size() < 24 || f.size() > 320000) return "";
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  uint8_t bytes[512], digest[32];
  bool ok = !mbedtls_sha256_starts(&ctx, 0);
  while (ok && f.position() < f.size()) {
    size_t n = f.read(bytes, sizeof(bytes));
    ok = n && !mbedtls_sha256_update(&ctx, bytes, n);
  }
  ok = ok && !mbedtls_sha256_finish(&ctx, digest);
  mbedtls_sha256_free(&ctx);
  return ok ? HEXBuilder::bytes2hex(digest, 32) : String();
}

bool photoIds(const char *path, uint32_t *ids, uint16_t &count, bool legacy) {
  auto f = LittleFS.open(path, "r");
  uint32_t magic;
  uint16_t format;
  if (!f || f.read((uint8_t*)&magic, 4) != 4 || magic != GalleryMagic ||
      f.read((uint8_t*)&count, 2) != 2 || count > 64 ||
      f.read((uint8_t*)&format, 2) != 2) return false;
  if (legacy && !format) {
    for (int i = 0; i < count; ++i) ids[i] = i + 1;
    return true;
  }
  if (format != 1) return false;
  uint32_t pos = 24 + count * 12;
  for (int i = 0; i < count; ++i) {
    uint32_t entry[2];
    if (f.read((uint8_t*)entry, 8) != 8 || entry[0] != pos ||
        entry[1] < 128 || entry[1] > 32768) return false;
    pos += entry[1];
  }
  return pos == f.size() && (!count || f.read((uint8_t*)ids, count * 4) == count * 4);
}

bool installGallery() {
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, "/api/gallery")) return false;
  if (getResponse(http) != 200) return false;
  const int expected = http.getSize();
  LittleFS.remove(GalleryStagedFile);
  if (expected < 24 || expected > 320000 ||
      LittleFS.totalBytes() - LittleFS.usedBytes() < expected + 16384) {
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("GALLERY insufficient storage");
#endif
    return false;
  }
  auto out = LittleFS.open(GalleryStagedFile, "w");
  if (!out) return false;
  const int received = downloadTo(http, out);
  out.close();
  http.end();
  uint32_t oldIds[64], ids[64];
  uint16_t n, oldCount;
  if (drawing || received != expected || galleryDigest(GalleryStagedFile) != galleryWanted ||
      !photoIds(GalleryStagedFile, ids, n, false)) return false;
  uint64_t favs = 0, pending = 0;
  if (photoIds(GalleryFile, oldIds, oldCount, true)) {
    for (int i = 0; i < n; ++i) {
      bool fresh = true;
      for (int j = 0; j < oldCount; ++j) {
        if (ids[i] != oldIds[j]) continue;
        if (galleryFavs & (1ULL << j)) favs |= 1ULL << i;
        fresh = unreadPhotos & (1ULL << j);
        break;
      }
      if (fresh) pending |= 1ULL << i;
    }
  }
  if (!LittleFS.rename(GalleryStagedFile, GalleryFile)) return false;
  unreadPhotos = pending;
  settings.putULong64("newPhotos", unreadPhotos);
  galleryFavs = favs;
  settings.putULong64("galFavs", favs);
  galleryIndex = 0;
  loadGalleryIndex();
  galleryHash = galleryDigest(GalleryFile);
#if defined(FOR_INES_TEST_GESTURES)
  Serial.printf("GALLERY installed %u photos, %d bytes\n", galleryCount, expected);
#endif
  if (!galleryCount) gridPage = -1;
  if (viewingGallery && !galleryCount) {
    viewingGallery = false;
    viewingHome = true;
    if (!greetingKind) landingScreen("", true);
  } else if (viewingGallery && !greetingKind) {
    if (unreadPhotos) galleryIndex = __builtin_ctzll(unreadPhotos);
    if (gridPage >= 0) showGrid(gridPage);
    else drawGalleryPhoto(galleryIndex);
  }
  else if (homeWifiVisible) drawHomeButtons();
  return galleryCount == n && galleryHash == galleryWanted;
}

void syncGallery() {
  if (galleryWanted.length() != 64 || galleryConfirmed == galleryWanted ||
      verifyingUpdate || (int32_t)(millis() - nextGallerySync) < 0) return;
  nextGallerySync = millis() + 30000;
  if (galleryHash != galleryWanted && !installGallery()) {
    LittleFS.remove(GalleryStagedFile);
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("GALLERY retry");
#endif
    return;
  }
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, "/api/gallery")) return;
  http.addHeader("X-Gallery", galleryHash);
  if (sendBody(http, String("")) == 204) {
    galleryConfirmed = galleryHash;
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("GALLERY confirmed");
#endif
  }
}

// ESP32 has no spare full framebuffer. Read strips on the display core,
// servicing touch between TLS writes. Never complete a private or partial view.
class ScreenUpload : public HTTPClient {
public:
  int sendPanel() {
    constexpr int Rows = 16;
    static_assert(Height % Rows == 0 && sizeof(lgfx::rgb565_t) == 2);
    addHeader("Content-Length", "153600");
    bool ok;
    networkWait.run([&] { ok = connect() && sendHeader("POST"); }, serviceDuringNetwork);
    if (!ok) return -1;
    std::unique_ptr<lgfx::rgb565_t[]> pixels(new (std::nothrow) lgfx::rgb565_t[Width * Rows]);
    if (!pixels) return -1;
    for (int y = 0; y < Height; y += Rows) {
      if (!sharing.active || drawing || showingNetwork || asleep || screenOff || touchDown) return -1;
      if (!y) refreshSharingBanner();
      display.readRect(0, y, Width, Rows, pixels.get());
      networkWait.run([&] {
        constexpr size_t bytes = Width * Rows * 2;
        ok = _client->write(reinterpret_cast<uint8_t *>(pixels.get()), bytes) == bytes;
      }, serviceDuringNetwork);
      if (!ok) return -1;
    }
    int result;
    networkWait.run([&] { result = handleHeaderResponse(); }, serviceDuringNetwork);
    return result;
  }
};

void browseMessage() {
  const int wanted = inbox.requested;
  if (wanted < 0) return;
  inbox.requested = -1;
  if (drawing || viewingHome || viewingGallery || asleep || greetingKind) return;
  ++viewGeneration;
  if (wanted == 0) {
    restoreLatest();
    paintSlide("latest");
    return;
  }
  inbox.busy = true;
  padButton(100, 195, 120, "Cargando...");
  LittleFS.remove(HistoryFile);
  NetworkClientSecure client;
  HTTPClient http;
  bool ok = WiFi.status()==WL_CONNECTED && connectRequest(http,client,"/api/history");
  uint8_t meta[OptionsSize]={};
  int size=0;
  if (ok) {
    http.addHeader("If-Match", currentEtag);
    http.addHeader("X-Message", String(wanted));
    const int space = int(LittleFS.totalBytes())-int(LittleFS.usedBytes())-24576;
    http.addHeader("X-Space",String(space));
    ok = getResponse(http)==200;
    size=http.getSize();
    ok = ok && validFrameSize(size) && size<=space;
    if (ok) {
      auto f=LittleFS.open(HistoryFile,"w");
      ok = f && downloadTo(http,f)==size;
      f.close();
      auto check=LittleFS.open(HistoryFile,"r");
      ok = ok && check && int(check.size())==size && readFrameOptions(check,0,size,meta);
    }
  }
  inbox.busy=false;
  if (!ok || greetingKind || asleep || viewingHome) {
    restoreLatest();
    LittleFS.remove(HistoryFile);
    paintSlide("history-error");
    if (!greetingKind && !asleep && !viewingHome) padButton(65,195,190,"Sin acceso al mensaje");
    return;
  }
  if (!inbox.index) {
    inbox.latestOpen = revealed && !remotePreview;
    inbox.latestOptions=options;
    inbox.latestDay=targetDay;
    inbox.latestCount=slideCount;
  }
  remotePreview=false;
  inbox.index=wanted;
  options=(meta[0] & ~2) | (inbox.latestOptions & 2);
  targetDay=(uint32_t(meta[1])<<24)|(uint32_t(meta[2])<<16)|(uint32_t(meta[3])<<8)|meta[4];
  slide=0;
  const int extra=size-FrameSize-OptionsSize-((options&TitleFlag)?TitleSize:0);
  slideCount=size==FrameSize ? 1 : 1+extra/((options&AnimationFlag)?GifFrameSize:SlideSize);
  revealed=true;
  paintSlide("history");
}

void shareScreen() {
  if ((!sharing.active && sharing.stopped.isEmpty()) || drawing || showingNetwork ||
      (nextCapture && int32_t(millis() - nextCapture) < 0)) return;
  nextCapture = millis() + 2000;
  NetworkClientSecure client;
  ScreenUpload http;
  if (!connectRequest(http, client, "/api/screen")) return;
  const String stop = sharing.stopped;
  const String session = stop.isEmpty() ? sharing.id : stop;
  http.addHeader("X-Share", session);
  const char *state = !stop.isEmpty() ? "stopped" : asleep || screenOff ? "off" :
    greetingKind ? "greeting" : viewingGallery ? (gridPage >= 0 ? "grid" : "photo") :
    homeWifiVisible ? "home" : revealed ? "message" : "envelope";
  http.addHeader("X-Screen", state);
  const uint32_t snapshot = viewGeneration;
  http.addHeader("X-View",String(snapshot));
  http.addHeader("X-Ack",gestureAck);
  http.addHeader("X-Result",gestureResult);
  const char *keys[]={"X-Gesture"};
  http.collectHeaders(keys,1);
  const bool capture = stop.isEmpty() && !asleep && !screenOff;
  int result;
  if (capture) result = http.sendPanel();
  else {
    uint8_t empty = 0;
    networkWait.run([&] { result = http.POST(&empty, 1); }, serviceDuringNetwork);
  }
  const String cmd=http.header("X-Gesture");
  if (result==204 && stop.isEmpty() && sharing.id==session && cmd.length()>8 && cmd.substring(0,8)!=gestureAck) {
    int x,y,u,v;
    gestureAck=cmd.substring(0,8);
    const bool valid=snapshot==viewGeneration && sscanf(cmd.c_str()+8,",%d,%d,%d,%d",&x,&y,&u,&v)==4 &&
      x>=0 && x<Width && y>=0 && y<Height && u>=0 && u<Width && v>=0 && v<Height;
    gestureResult=valid && applyRemote(x,y,u-x,v-y) ? "applied":"local";
    nextCapture=0;
  }
  if (!stop.isEmpty() && sharing.stopped == stop && (result == 204 || result == 409)) sharing.stopped = "";
  if (result == 409 && sharing.id == session) {
    sharing.stop();
    sharing.stopped = "";
    refreshSharingBanner();
  }
}

void pollFrame() {
  NetworkClientSecure client;
  HTTPClient http;
  if (!connectRequest(http, client, "/api/frame")) return;
  if (currentEtag.startsWith("\"amber-") && lightUnread && viewingHome &&
      !asleep && !greetingKind && homeWifiVisible && digitalRead(LightAmberPin) == HIGH) {
    http.addHeader("X-Display-State", hasActiveReunion() ? "home-unread-amber-timer" : "home-unread-amber");
  }
  if (!locationZone.isEmpty()) http.addHeader("X-Device-Timezone", locationZone);
  const char *headers[] = {"ETag", "X-Light-Mode", "X-Timezone", "X-Timezone-Rule", "X-Reunion-At", "X-Gallery", "X-Share", "X-History"};
  http.collectHeaders(headers, 8);
  if (!currentEtag.isEmpty()) http.addHeader("If-None-Match", currentEtag);

  const int result = getResponse(http);
  if (result == 200 || result == 204 || result == 304) {
    const int older=constrain(http.header("X-History").toInt(),0L,24L);
    if (result==304 && inbox.older!=older) {
      inbox.older=older;
      if (!viewingHome && !viewingGallery && !greetingKind && !drawing) paintSlide("history-count");
    }
    const String offer = http.header("X-Share");
    if (offer != sharing.id && (offer.isEmpty() || offer != sharing.stopped)) {
      if (remotePreview) restoreLatest();
      remoteGreeting = false;
      gestureAck = "";
      gestureResult = "";
      viewGeneration = esp_random();
      sharing.offer(offer, millis());
      nextCapture = 0;
      sharing.stopped = "";
      refreshSharingBanner();
    }
    galleryWanted = http.header("X-Gallery");
    setLightMode(http.header("X-Light-Mode"));
    applyTimeZone(http.header("X-Timezone"), http.header("X-Timezone-Rule"));
    const String reunionHeader = http.header("X-Reunion-At");
    if (!reunionHeader.isEmpty()) {
      char *end = nullptr;
      const long long parsed = strtoll(reunionHeader.c_str(), &end, 10);
      if (end && *end == '\0') setReunionEpoch(static_cast<int64_t>(parsed));
    }
    if (!drawing) updateScreenTime();
  }
  if (result == 204 || result == 304) return;
  if (drawing || result != 200 || !validFrameSize(http.getSize())) {
#if defined(FOR_INES_TEST_GESTURES)
    Serial.printf("GET HTTP %d, length %d\n", result, http.getSize());
#endif
    return;
  }
  const String etag = http.header("ETag");
  if (!validEtag(etag)) return;

  if (inbox.index) { restoreLatest(); paintSlide("incoming"); }
  const int older=constrain(http.header("X-History").toInt(),0L,24L);
  auto staging = LittleFS.open(StagedFile, "w");
  if (!staging || staging.print(etag + "\n") != etag.length() + 1) return;
  const int expected = http.getSize();
  const int received = downloadTo(http, staging);
  staging.close();
  http.end();
  // A truncated album can itself be a valid one-photo frame.
  if (received != expected) {
    LittleFS.remove(StagedFile);
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("FRAME staging incomplete");
#endif
    return;
  }
  if (!drawing) {
    const int previous=inbox.older;
    inbox.older=older;
    pendingAck=commitFrame(etag,received);
    if(!pendingAck) inbox.older=previous;
  }
  else LittleFS.remove(StagedFile);
}

void receiveUsbFrame(const String &line) {
  const int delimiter = line.indexOf(' ', 6);
  if (delimiter < 0) return;
  const String etag = line.substring(6, delimiter);
  if (!filesystemReady || !validEtag(etag)) return;
  const int lengthDelimiter = line.indexOf(' ', delimiter + 1);
  const String checksum = lengthDelimiter < 0 ? line.substring(delimiter + 1)
    : line.substring(delimiter + 1, lengthDelimiter);
  const int size = lengthDelimiter < 0 ? FrameSize : line.substring(lengthDelimiter + 1).toInt();
  if (checksum.length() != 8 || !validFrameSize(size)) return;
  char *end = nullptr;
  const uint32_t expectedHash = strtoul(checksum.c_str(), &end, 16);
  if (end != checksum.c_str() + 8) return;
  auto staging = LittleFS.open(StagedFile, "w");
  if (!staging || staging.print(etag + "\n") != etag.length() + 1) return;
  Serial.println("SEND " + etag);

  uint8_t buffer[512];
  int received = 0;
  uint32_t hash = 2166136261u;
  while (received < size) {
    const size_t count = min(sizeof(buffer), static_cast<size_t>(size - received));
    if (Serial.readBytes(buffer, count) != count || staging.write(buffer, count) != count) {
      break;
    }
    for (size_t i = 0; i < count; ++i) hash = (hash ^ buffer[i]) * 16777619u;
    received += count;
    if (received < size && received % 2048 == 0) Serial.println("NEXT");
  }
  staging.close();
  if (received != size || hash != expectedHash) {
    LittleFS.remove(StagedFile);
    Serial.println("RETRY");
    return;
  }
  if (commitFrame(etag, received)) {
    pendingAck = false;
    Serial.println("PANEL " + etag);
  } else {
    Serial.println("RETRY");
  }
}

void joinNetwork(const String &ssid, const String &password) {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), password.c_str());
  wifiEnabled = true;
  retryWifiAt = millis() + 15000;
  nextPoll = 0;
}

void receiveUsbGallery(const String &line) {
  const int delimiter = line.indexOf(' ', 8);
  if (delimiter < 0 || !filesystemReady) return;
  const int size = line.substring(8, delimiter).toInt();
  const String checksum = line.substring(delimiter + 1);
  if (size < 16 || size > MaxGalleryBytes || checksum.length() != 8) return;
  char *end = nullptr;
  const uint32_t expectedHash = strtoul(checksum.c_str(), &end, 16);
  if (end != checksum.c_str() + 8) return;
  LittleFS.remove(GalleryStagedFile);
  LittleFS.remove(GalleryFile);
  galleryCount = 0;
  auto staging = LittleFS.open(GalleryStagedFile, "w");
  if (!staging) {
    Serial.println("RETRY");
    return;
  }
  Serial.println("SEND GALLERY");
  uint8_t buffer[512];
  int received = 0;
  uint32_t hash = 2166136261u;
  while (received < size) {
    const size_t count = min(sizeof(buffer), static_cast<size_t>(size - received));
    if (Serial.readBytes(buffer, count) != count || staging.write(buffer, count) != count) break;
    for (size_t i = 0; i < count; ++i) hash = (hash ^ buffer[i]) * 16777619u;
    received += count;
    if (received < size && received % 2048 == 0) Serial.println("NEXT");
  }
  staging.close();
  if (received != size || hash != expectedHash || !LittleFS.rename(GalleryStagedFile, GalleryFile)) {
    LittleFS.remove(GalleryStagedFile);
    Serial.println("RETRY");
    return;
  }
  galleryIndex = 0;
  galleryHash = galleryConfirmed = "";
  loadGalleryIndex();
  if (isGalleryActive()) drawGalleryPhoto(galleryIndex);
  Serial.printf("GALLERY OK %u\n", galleryCount);
}

void readProvisioning() {
  if (!Serial.available()) return;
  const String command = Serial.readStringUntil('\n');
  if (command.startsWith("TIMEZONE ")) {
    const int delimiter = command.indexOf(' ', 9);
    if (delimiter > 9 && applyTimeZone(command.substring(9, delimiter), command.substring(delimiter + 1))) {
      updateScreenTime();
      Serial.println("TIMEZONE saved " + timeZone);
    }
    return;
  }
  if (command == "SITE ACCESS") {
    const String token = Serial.readStringUntil('\n');
    const String origin = Serial.readStringUntil('\n');
    if (token.length() < 32 || token.length() > 256 || !origin.startsWith("https://") ||
        !origin.endsWith(".chatgpt.site")) {
      Serial.println("SITE ACCESS invalid");
      return;
    }
    settings.putString("siteAccess", token);
    settings.putString("siteOrigin", origin);
    siteAccess = settings.getString("siteAccess");
    siteOrigin = settings.getString("siteOrigin");
    Serial.println(siteAccess == token && siteOrigin == origin ?
      "SITE ACCESS saved" : "SITE ACCESS storage error");
    return;
  }
  if (command == "DEVICE INFO") {
    Serial.printf("DEVICE INFO wifi_saved=%d wifi_connected=%d ota_slot=%s storage=%u/%u\n",
      !settings.getString("ssid", "").isEmpty(), WiFi.status() == WL_CONNECTED,
      esp_ota_get_running_partition()->label,
      static_cast<unsigned>(LittleFS.usedBytes()), static_cast<unsigned>(LittleFS.totalBytes()));
    return;
  }
  if (command == "RELAY") {
    const String url = Serial.readStringUntil('\n');
    const String key = Serial.readStringUntil('\n');
    if (!url.startsWith("https://") || url.endsWith("/") || url.length() > 180 ||
        key.length() < 32 || key.length() > 100) {
      Serial.println("RELAY invalid");
      return;
    }
    settings.putString("relay", url);
    settings.putString("key", key);
    relay = settings.getString("relay");
    deviceKey = settings.getString("key");
    Serial.println(relay == url && deviceKey == key ? "RELAY saved" : "RELAY storage error");
    return;
  }
  if (command == "GALLERY CLEAR") {
    LittleFS.remove(GalleryFile);
    galleryHash = galleryConfirmed = "";
    galleryCount = 0;
    gridPage = -1;
    viewingGallery = false;
    if (isLockScreenVisible()) {
      if (!currentEtag.isEmpty()) paintSlide("gallery-cleared");
      else landingScreen("", true);
    }
    Serial.println("GALLERY cleared");
    return;
  }
  if (command.startsWith("GALLERY ")) {
    receiveUsbGallery(command);
    return;
  }
  if (command.startsWith("FRAME ")) {
    receiveUsbFrame(command);
    return;
  }
  if (command == "LIGHT CHECK") {
    checkTrafficLight();
    return;
  }
  if (command.startsWith("LIGHT ")) {
    const String mode = command.substring(6);
    if (setLightMode(mode)) Serial.println("LIGHT MODE " + mode);
    return;
  }
  if (command.startsWith("REUNION ")) {
    const String value = command.substring(8);
    char *end = nullptr;
    const long long parsed = strtoll(value.c_str(), &end, 10);
    if (!value.isEmpty() && end && *end == '\0' && setReunionEpoch(static_cast<int64_t>(parsed))) {
      Serial.printf("REUNION saved %lld\n", static_cast<long long>(reunionEpoch));
    }
    return;
  }
  if (command.startsWith("SYNC ")) {
    const time_t epoch = strtoll(command.c_str() + 5, nullptr, 10);
    if (epoch > 1700000000 && llabs(epoch - time(nullptr)) > 2) {
      const timeval clock = {epoch, 0};
      settimeofday(&clock, nullptr);
    }
    updateScreenTime();
    if (!verifyingUpdate || reportedOverWifi) confirmFirmware();
    Serial.println(String("DEVICE VERSION ") + FirmwareVersion);
    Serial.println("DEVICE TIMEZONE " + timeZone);
    if (!pendingOpened.isEmpty()) Serial.println("OPENED " + pendingOpened);
    if (!pendingHeart.isEmpty()) Serial.println("HEART " + pendingHeart);
    Serial.println("SYNC END");
    return;
  }
  if (command.startsWith("HEART OK ") || command.startsWith("HEART OLD ")) {
    const bool accepted = command.startsWith("HEART OK ");
    finishHeart(command.substring(accepted ? 9 : 10), accepted);
    return;
  }
  if (command.startsWith("OPENED DONE ")) {
    if (pendingOpened == command.substring(12)) pendingOpened = "";
    return;
  }
#if defined(FOR_INES_TEST_GESTURES)
  if (command == "UI RESET") {
    settings.remove("morningRead");
    settings.remove("nightRead");
    morningDismissed = nightDismissed = -1;
    screenOff = false;
    wakeUntil = 0;
    updateScreenTime();
    Serial.println("UI RESET END");
    return;
  }
  if (command == "UI CHECK") {
    Serial.printf("UI CHECK asleep=%d manual=%d greeting=%d day=%ld revealed=%d home=%d hour=%d\n",
      asleep, screenOff, greetingKind, greetingDay, revealed, viewingHome, localHour());
    return;
  }
  if (command == "LCD TITLE") {
    uint8_t pixels[220 * 3];
    Serial.println("TITLE RGB");
    for (int y = 86; y < 130; ++y) {
      display.readRectRGB(50, y, 220, 1, pixels);
      Serial.write(pixels, sizeof(pixels));
    }
    return;
  }
  if (command == "LCD SCREEN") {
    uint8_t pixels[Width * 3];
#if defined(FOR_INES_TEST_GESTURES)
    Serial.println("SCREEN RGB");
#endif
    for (int y = 0; y < Height; ++y) {
      display.readRectRGB(0, y, Width, 1, pixels);
      Serial.write(pixels, sizeof(pixels));
    }
    return;
  }
  if (command == "WIFI CHECK") {
    const auto ssid = settings.getString("ssid", "");
    Serial.println(ssid.isEmpty() ? "WIFI EMPTY" :
      ssid == "ParaInes-QA-Absent-9561" ? "WIFI TEST SAVED" : "WIFI CONFIGURED");
    return;
  }
  if (command == "WIFI CLEAR TEST" && settings.getString("ssid", "") == "ParaInes-QA-Absent-9561") {
    for (const auto key : {"ssid", "pass", "relay", "key"}) settings.remove(key);
    wifiEnabled = false;
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(true, true);
    relay.clear();
    deviceKey.clear();
    Serial.println("WIFI TEST CLEARED");
    return;
  }
  if (command.startsWith("GESTURE ")) {
    int x, y, dx, dy;
    if (sscanf(command.c_str() + 8, "%d %d %d %d", &x, &y, &dx, &dy) == 4) {
      handleGesture(x, y, dx, dy);
      Serial.println("GESTURE END");
    }
    return;
  }
#endif
  if (command == "NET OFF") {
    wifiEnabled = false;
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    Serial.println("NET OFF");
    return;
  }
  if (command == "NET ON") {
    const auto ssid = settings.getString("ssid");
    if (!ssid.isEmpty()) joinNetwork(ssid, settings.getString("pass"));
    Serial.println("NET ON");
    return;
  }
  if (command != "PROVISION") return;

  const String ssid = Serial.readStringUntil('\n');
  const String password = Serial.readStringUntil('\n');
  const String url = Serial.readStringUntil('\n');
  const String key = Serial.readStringUntil('\n');
  if (ssid.isEmpty() || ssid.length() > 32 || password.length() > 63 ||
      !url.startsWith("https://") || url.endsWith("/") || url.length() > 180 ||
      key.length() < 32 || key.length() > 100) {
    Serial.println("PROVISION invalid");
    return;
  }
  settings.putString("ssid", ssid);
  settings.putString("pass", password);
  settings.putString("relay", url);
  settings.putString("key", key);
  if (settings.getString("ssid") != ssid || settings.getString("pass") != password ||
      settings.getString("relay") != url || settings.getString("key") != key) {
    Serial.println("PROVISION storage error");
    return;
  }
  relay = url;
  deviceKey = key;
  currentEtag = "";
  pendingAck = false;
  WiFi.disconnect();
  joinNetwork(ssid, password);
  Serial.println("PROVISION saved");
}

void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  Serial.setTimeout(400);
#if defined(FOR_INES_TEST_GESTURES)
  settings.begin("for-ines-qa");
#else
  settings.begin("for-ines");
#endif
  relay = settings.getString("relay");
  deviceKey = settings.getString("key");
  siteAccess = settings.getString("siteAccess", "");
  siteOrigin = settings.getString("siteOrigin", "");
  morningDismissed = settings.getLong("morningRead", -1);
  nightDismissed = settings.getLong("nightRead", -1);
  locationZone = settings.getString("geoZone", "");
  timeZone = settings.getString("tzName", "Asia/Dubai");
  timeZoneRule = settings.getString("tzRule", "GST-4");
  applyTimeZone(timeZone, timeZoneRule);
  esp_ota_img_states_t bootState;
  verifyingUpdate = esp_ota_get_state_partition(esp_ota_get_running_partition(), &bootState) == ESP_OK &&
                    bootState == ESP_OTA_IMG_PENDING_VERIFY;
  const String attemptedFirmware = settings.getString("updateTry", "");
  if (!attemptedFirmware.isEmpty() && attemptedFirmware != FirmwareVersion) {
    rejectedFirmware = attemptedFirmware;
    firmwareError = "Previous update rolled back";
  }
  pendingHeart = settings.getString("heart", "");
  lastHeart = settings.getString("lastheart", "");
  lightMode = settings.getString("lightMode", "auto");
  reunionEpoch = settings.getLong64("reunionAt", 0);
  galleryFavs = settings.getULong64("galFavs", 0);
  unreadPhotos = settings.getULong64("newPhotos", 0);
  pinMode(LightRedPin, OUTPUT);
  pinMode(LightGreenPin, OUTPUT);
  pinMode(LightAmberPin, OUTPUT);
  digitalWrite(LightRedPin, LOW);
  digitalWrite(LightGreenPin, LOW);
  digitalWrite(LightAmberPin, LOW);

  pinMode(Backlight, OUTPUT);
  digitalWrite(Backlight, LOW);
  display.init();
  display.setRotation(3);
#if defined(FOR_INES_TEST_GESTURES)
  display.reportController();
#endif

  // Never format the saved photos during an unconfirmed boot.
  filesystemReady = LittleFS.begin(false);
  if (filesystemReady) {
    LittleFS.remove(HistoryFile);
    LittleFS.remove(GalleryStagedFile);
    LittleFS.remove(StagedFile);
    galleryHash = galleryDigest(GalleryFile);
  }
  loadGalleryIndex();
  if (galleryCount < 64) unreadPhotos &= (1ULL << galleryCount) - 1;
#if !defined(FOR_INES_TEST_GESTURES)
  if (filesystemReady) {
    LittleFS.remove("/qa-current.frame");
    LittleFS.remove("/qa-staged.frame");
  }
#endif
  if (filesystemReady && drawSavedFrame(false)) {
    pendingAck = true;
  } else {
    landingScreen(filesystemReady ? "Esperando tu mensaje" : "Error de memoria", true, false, filesystemReady);
  }
  digitalWrite(Backlight, asleep ? LOW : HIGH);
  dacWrite(Speaker, 128);
  configTzTime(timeZoneRule.c_str(), "time.cloudflare.com", "pool.ntp.org");

  queued = filesystemReady && LittleFS.exists(ReplyFile);
  networkWait.begin();
  fallbackProfiles = settings.getString("fallback", "");
  if (!validProfiles(fallbackProfiles)) fallbackProfiles = "";
  const String ssid = settings.getString("ssid");
  if (!ssid.isEmpty() && !relay.isEmpty() && !deviceKey.isEmpty()) {
    joinNetwork(ssid, settings.getString("pass"));
  }
  Serial.println("READY");
  Serial.println("para-ines-ota-v1");
  Serial.println(String("DEVICE VERSION ") + FirmwareVersion);
}

void loop() {
  if (verifyingUpdate) {
    if (reportedOverWifi) confirmFirmware();
    if (verifyingUpdate && millis() >= 240000 && esp_ota_check_rollback_is_possible()) {
      Serial.println("UPDATE health check timed out");
      esp_ota_mark_app_invalid_rollback_and_reboot();
    }
  }
  readProvisioning();
  serviceDisplay();
  static bool wasConnected = false;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != wasConnected) {
    Serial.println(connected ? "WIFI connected" : "WIFI disconnected");
    wasConnected = connected;
    if (!connected) retryWifiAt = millis() + 15000;
    if (connected) {
      nextLocationPoll = 0;
      nextPoll = nextFirmwarePoll = millis();
    }
  }
  if (wifiEnabled && !connected && static_cast<int32_t>(millis() - retryWifiAt) >= 0) {
    if (fallbackProfiles.isEmpty()) {
      WiFi.reconnect();
      retryWifiAt = millis() + 30000;
    } else {
      WiFi.setAutoReconnect(false);
      WiFi.disconnect();
      wifiSlot = (wifiSlot + 1) % 3;
      if (!wifiSlot) joinNetwork(settings.getString("ssid"), settings.getString("pass"));
      else {
        const int a = fallbackProfiles.indexOf('\n', 33);
        const int b = fallbackProfiles.indexOf('\n', a + 1);
        joinNetwork(wifiSlot == 1 ? fallbackProfiles.substring(33, a) :
                    fallbackProfiles.substring(a + 1, b), fallbackProfiles.substring(b + 1));
      }
    }
  }

  if (!drawing && filesystemReady && !relay.isEmpty() && connected && time(nullptr) > 1700000000 &&
      static_cast<int32_t>(millis() - nextPoll) >= 0) {
    if (static_cast<int32_t>(millis() - nextLocationPoll) >= 0) locateTimeZone();
    // A stale acknowledgment cannot prevent the next fetch.
    sendDrawing();
    if (!drawing) pollFrame();
    if (!drawing) syncGallery();
    if (pendingAck) pendingAck = !receiptFinished(postReceipt("/api/displayed", currentEtag));
    if (!pendingOpened.isEmpty() && receiptFinished(postReceipt("/api/opened", pendingOpened))) {
      pendingOpened = "";
    }
    if (!pendingHeart.isEmpty()) {
      const int result = postReceipt("/api/heart", pendingHeart);
      if (receiptFinished(result)) finishHeart(pendingHeart, result != 409);
    }
    nextPoll = millis() + PollInterval;
  }
  if (!relay.isEmpty() && connected && time(nullptr) > 1700000000 &&
      static_cast<int32_t>(millis() - nextFirmwarePoll) >= 0) {
    if (!verifyingUpdate && !drawing) pollFirmware();
    reportDevice();
    nextFirmwarePoll = millis() + (firmwareError.isEmpty() ? FirmwarePollInterval : 300000);
  }
  if (inbox.requested >= 0 && !touchDown) browseMessage();
  if (connected && !verifyingUpdate) shareScreen();
  delay(8);
}
