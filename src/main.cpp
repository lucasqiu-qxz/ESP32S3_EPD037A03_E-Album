#include <Arduino.h>
#include <sys/time.h>
#include "Album.h"
#include "Panel.h"
#include "Renderer.h"
#include "Services.h"
#include "Touch.h"
#include "User_Setup.h"

using namespace album;
namespace {
Album app;
Panel panel;
Photos photos;
Weather weather;
uint8_t *frame;
uint32_t lastBucket = 0;
bool retry = false;

void status() {
  Calendar now = currentCalendar(weather);
  Serial.printf("uptime_ms=%lu reset=%d flash=%u psram_total=%u\n",
                (unsigned long)millis(), int(esp_reset_reason()), ESP.getFlashChipSize(), ESP.getPsramSize());
  Serial.printf("page=%s photo=%d/%d slot=%02d panel=%s fs=%d psram=%u heap=%u\n",
        app.page == Page::Calendar ? "calendar" : app.page == Page::Bars ? "bars" : "photo",
        app.index+1, app.count, photos.slots[app.index],
        panel.failed() ? "fault" : panel.ready() ? "idle" : "busy",
        photos.mounted, ESP.getFreePsram(), ESP.getFreeHeap());
  Serial.printf("busy_pin=%d refresh_busy=%d refresh_ms=%lu\n",
                digitalRead(pins::Busy), panel.sawBusy(), (unsigned long)panel.refreshMs());
  Serial.printf("clock=%04d-%02d-%02d %02d:%02d weather=%d", now.year, now.month,
                now.day, now.hour, now.minute, now.weather.code);
  if (now.weather.code >= 0) Serial.printf(" temp=%dC", now.weather.temperature);
  Serial.println();
}

void commands() {
  // t followed by 10 Unix timestamp digits, no newline or blocking reads required.
  static int digits = -1;
  static uint64_t epoch = 0;
  static uint32_t start = 0;
  while (Serial.available()) {
    const int ch = Serial.read();
    if (digits >= 0 && millis() - start < 3000 && ch >= '0' && ch <= '9') {
      epoch = epoch * 10 + (ch - '0');
      if (++digits == 10) {
        digits = -1;
        if (epoch >= 1704067200 && epoch <= 2147483647) {
          timeval tv{time_t(epoch), 0};
          if (settimeofday(&tv, nullptr) == 0) {
            Serial.println("Clock synced");
            if (app.page == Page::Calendar) app.dirty = true;
          }
        } else Serial.println("Invalid epoch");
      }
      continue;
    }
    digits = -1;
    switch (ch) {
      case 't': start = millis(); digits = 0; epoch = 0; break;
      case 'p': app.apply(Action::Previous); break;
      case 'n': app.apply(Action::Next); break;
      case 'c': app.apply(Action::Calendar); break;
      case 'a': app.apply(Action::Photo); break;
      case 'b': app.apply(Action::Bars); break;
      case 'r': retry = true; app.apply(Action::Reload); break;
      case '?': status(); printAccess(); break;
    }
  }
}

void render() {
  Renderer renderer(frame);
  if (app.page == Page::Bars) renderer.bars();
  else {
    if (!photos.read(app.index, frame)) renderer.poster(app.index);
    if (app.page == Page::Calendar) renderer.calendar(currentCalendar(weather));
  }
  if (config::Rotate180) renderer.rotate180();
  panel.show(frame);
  app.dirty = retry = false;
  status();
}
}  // namespace

void setup() {
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxBufferSize(1536);
#endif
  Serial.begin(115200);
  Serial.printf("E-Album / JD7601 / 480x720. Flash=%u PSRAM=%u\n",
                ESP.getFlashChipSize(), ESP.getPsramSize());
  frame = static_cast<uint8_t *>(ps_malloc(FrameBytes));
  if (!frame) {
    Serial.println("PSRAM allocation failed. Check N16R8 / QIO OPI.");
    for (;;) delay(1000);
  }
  panel.begin();
  beginTouch();
  photos.begin(app);
  startServices(photos);
  Serial.println("p/n previous/next, c calendar, a album, b bars, r retry, t<epoch> sync, ? status and URL");
}

void loop() {
  panel.tick();
  commands();
  app.apply(pollTouch());
  pollServices(app, photos, weather);
  static_assert(config::CalendarMinutes >= 1 && config::CalendarMinutes <= 1440, "Bad interval");
  uint32_t bucket = time(nullptr) / (60 * config::CalendarMinutes);
  if (bucket != lastBucket) {
    lastBucket = bucket;
    if (app.page == Page::Calendar && time(nullptr) >= 1704067200) app.dirty = true;
  }
  // A busy panel owns the only display buffer. Coalesce changes until power-off.
  if (app.dirty && (panel.ready() || (panel.failed() && retry))) render();
  delay(2);
}
