#include <Arduino.h>
#include <esp_crc.h>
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
uint8_t *frame, *scratch;
uint32_t startMs, frameMs = 0;
uint32_t refreshes = 0;
bool validFrame = false;
bool updating = false, resumed = false;
uint64_t submittedPhoto = 0;
bool retry = false;

uint32_t expectedFrameMs() {
  return frameMs ? frameMs : 29500;
}

uint32_t targetTime() {
  const time_t now = time(nullptr);
  if (now < 1704067200) return 0;
  // Display the minute expected at the end of this panel's measured update.
  return uint32_t(now) + (expectedFrameMs() + 500) / 1000;
}

void status() {
  Calendar now = currentCalendar(weather, time(nullptr));
  Serial.printf("uptime_ms=%lu reset=%d flash=%u psram_total=%u\n",
                (unsigned long)millis(), int(esp_reset_reason()), ESP.getFlashChipSize(), ESP.getPsramSize());
  Serial.printf("page=%s photo=%d/%d slot=%02d panel=%s fs=%d psram=%u heap=%u\n",
        app.page == Page::Calendar ? "calendar" : app.page == Page::Bars ? "bars" : "photo",
        app.index+1, app.count, photos.slots[app.index],
        panel.failed() ? "fault" : panel.ready() ? "idle" : "busy",
        photos.mounted, ESP.getFreePsram(), ESP.getFreeHeap());
  Serial.printf("busy_pin=%d refresh_busy=%d refresh_ms=%lu\n",
                digitalRead(pins::Busy), panel.sawBusy(), (unsigned long)panel.refreshMs());
  Serial.printf("spi_hz=%lu transfer_ms=%lu\n",
                (unsigned long)pins::SpiHz, (unsigned long)panel.transferMs());
  Serial.printf("frames=%lu calendar_min=%u frame_ms=%lu\n",
                (unsigned long)refreshes, app.calendarMinutes, (unsigned long)frameMs);
  Serial.printf("retained_boot=%d\n", resumed);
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
            if (app.page == Page::Calendar) app.apply(Action::Calendar);
          }
        } else Serial.println("Invalid epoch");
      }
      continue;
    }
    digits = -1;
    switch (ch) {
      case 't': start = millis(); digits = 0; epoch = 0; break;
      case 'p': app.apply(Action::Previous, millis()); break;
      case 'n': app.apply(Action::Next, millis()); break;
      case 'c': app.apply(Action::Calendar); break;
      case 'a': app.apply(Action::Photo); break;
      case 'b': app.apply(Action::Bars); break;
      case 'r': retry = true; app.apply(Action::Reload); break;
      case '?': status(); printAccess(); break;
    }
  }
}

void render(uint32_t target) {
  Renderer renderer(scratch);
  bool loaded = false;
  if (app.page == Page::Bars) renderer.bars();
  else {
    loaded = photos.read(app.index, scratch);
    if (!loaded) renderer.poster(app.index);
    if (app.page == Page::Calendar) renderer.calendar(currentCalendar(weather, target));
  }
  if (config::Rotate180) renderer.rotate180();
  app.dirty = false;
  const uint64_t photo = loaded && app.page == Page::Photo
      ? (uint64_t(photos.slots[app.index]) << 32) | esp_crc32_le(0, scratch, FrameBytes)
      : 0;
  if (!retry && validFrame && !memcmp(frame, scratch, FrameBytes)) {
    photos.remember(photo);
    if (app.page == Page::Calendar) app.calendar.displayedMinute = target / 60;
    return;
  }
  uint8_t *previous = frame;
  frame = scratch;
  scratch = previous;
  if (!retry && !refreshes && !validFrame && photo && photo == photos.retained) {
    validFrame = resumed = true;
    Serial.println("Photo retained on EPD. No refresh needed. Send r to force redraw.");
    return;
  }
  // Invalidate first. A reboot during the waveform must redraw, even if
  // another command changes the selected slot while the panel is busy.
  photos.remember(0);
  submittedPhoto = photo;
  updating = true;
  validFrame = false;
  retry = false;
  if (app.page == Page::Calendar) app.calendar.started(target);
  else app.calendar.pending = false;  // A retry can change page after a fault.
  startMs = millis();
  ++refreshes;
  panel.show(frame);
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
  scratch = static_cast<uint8_t *>(ps_malloc(FrameBytes));
  if (!frame || !scratch) {
    Serial.println("PSRAM allocation failed. Check N16R8 / QIO OPI.");
    for (;;) delay(1000);
  }
  panel.begin();
  beginTouch();
  photos.begin(app);
  startServices(photos, app.calendarMinutes);
  Serial.println("p/n previous/next, c calendar, a album, b bars, r retry, t<epoch> sync, ? status and URL");
}

void loop() {
  panel.tick();
  if (panel.ready() && updating) {
    updating = false;
    validFrame = panel.sawBusy();
    const uint32_t now = millis();
    if (app.calendar.pending) app.calendar.finished(now);
    if (panel.sawBusy()) {
      frameMs = now - startMs;
      photos.remember(submittedPhoto);
      Serial.printf("Frame complete in %lu ms\n", (unsigned long)frameMs);
    }
  }
  commands();
  app.apply(pollTouch(), millis());
  pollServices(app, photos, weather);
  if (panel.ready() || (panel.failed() && retry)) {
    if (app.page == Page::Calendar) {
      const uint32_t target = targetTime();
      if (app.dirty || app.calendar.due(millis(), target, app.calendarMinutes, expectedFrameMs()))
        render(target);
    } else if (app.readyToDraw(millis())) render(0);
  }
  // SPI already paces each 8-column block. Poll inputs between blocks, but
  // only sleep when waiting on the controller or sitting idle.
  if (!panel.transferring()) delay(2);
}
