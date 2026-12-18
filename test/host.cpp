// Standalone regression tests. Run from the project root, see doc/FLASH.md.
#include "Album.h"
#include "Renderer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace album;
static uint8_t frame[FrameBytes], original[FrameBytes];

void capture(const char *name) {
  assert(validPixels(frame, FrameBytes));
  FILE *f = fopen(name, "wb");
  assert(f);
  assert(fwrite(frame, 1, FrameBytes, f) == FrameBytes);
  fclose(f);
}

int main() {
  static_assert(FrameBytes == 172800, "panel geometry");
  CalendarSchedule schedule;
  const uint32_t noon = 1800000000, frameMs = 30000;
  schedule.started(noon - 1);
  assert(!schedule.due(200000, noon + 60, 1, frameMs));
  uint32_t end = 0xffffff00;
  schedule.finished(end);
  // A minute boundary during BUSY must not steal the minimum reading time.
  assert(!schedule.due(end + 44999, noon + 74, 1, frameMs));
  assert(schedule.due(end + 45000, noon + 74, 1, frameMs));
  // Roll over millis() and cross a five-minute boundary just after completion.
  assert(!schedule.due(end + 45000, noon + 74, 5, frameMs));
  assert(!schedule.due(end + 269999, noon + 298, 5, frameMs));
  assert(schedule.due(end + 270000, noon + 299, 5, frameMs));
  assert(!schedule.due(end + 270000, noon + 299, 5, 28000));
  assert(schedule.due(end + 300000, noon + 329, 5, frameMs));
  assert(!schedule.due(end + 300000, noon + 329, 0, frameMs));
  schedule.started(0);
  schedule.finished(end);
  assert(!schedule.due(end + 90000, 0, 5, frameMs));
  assert(schedule.due(end + 90000, noon, 5, frameMs));
  assert(!schedule.due(end + 90000, noon, 0, frameMs));
  schedule.started(noon + 60);
  schedule.finished(end);
  assert(!schedule.due(end + 50000, noon + 115, 1, frameMs));
  Album app;
  app.count = 5;
  app.dirty = false;
  const uint32_t firstSwipe = 0xffffff80u;
  app.apply(Action::Next, firstSwipe);
  app.apply(Action::Next, firstSwipe + 220);
  app.apply(Action::None, firstSwipe + 225);
  assert(app.index == 2 && !app.readyToDraw(firstSwipe + 469));
  assert(app.readyToDraw(firstSwipe + 470));
  app.apply(Action::Previous, firstSwipe + 480);
  app.apply(Action::Photo, firstSwipe + 481);
  assert(app.index == 1 && app.readyToDraw(firstSwipe + 481));
  app = Album();
  app.apply(Action::Previous);
  assert(app.index == 1);
  app.apply(Action::Next);
  assert(app.index == 0);
  app.apply(Action::Calendar);
  assert(app.page == Page::Calendar);
  app.dirty = false;
  app.calendar.started(noon);
  app.apply(Action::Calendar);
  assert(!app.dirty);  // repeated tap while busy
  app.calendar.finished(end);
  app.apply(Action::Calendar);
  assert(app.dirty);  // explicit update also works in manual mode
  app.apply(Action::Photo);
  assert(app.page == Page::Photo && app.index == 0);
  app.dirty = false;
  app.count = 1;
  app.apply(Action::Next);
  assert(!app.dirty && app.index == 0);
  Gesture g;
  auto swipe = [&g](int x, int y, int ms, int fingers = 1) {
    uint32_t start = 0xffffffc0u;
    assert(g.sample(1, 120, 120, start, 48) == Action::None);
    g.sample(fingers, 120+x, 120+y, start+20, 48);
    return g.sample(0, 0, 0, start+ms, 48);
  };
  assert(swipe(-80, 4, 300) == Action::Next);
  assert(swipe(80, -9, 300) == Action::Previous);
  assert(swipe(0, -90, 300) == Action::Calendar);
  assert(swipe(0, 90, 300) == Action::Photo);
  assert(swipe(45, 0, 300) == Action::None);
  assert(swipe(-90, 90, 300) == Action::None);
  assert(swipe(-90, 0, 1300) == Action::None);
  assert(swipe(90, 0, 300, 2) == Action::None);

  for (int i = 0; i < 256; ++i) {
    uint8_t pair = i;
    auto valid = [](int v) { return v <= 6 && v != 4; };
    assert(validPixels(&pair, 1) == (valid(i >> 4) && valid(i & 15)));
  }
  Renderer renderer(frame);
  renderer.bars();
  const uint8_t bars[] = {0x00,0x11,0x22,0x33,0x55,0x66};
  for (size_t i = 0; i < FrameBytes; ++i) assert(frame[i] == bars[i/(FrameBytes/6)]);
  renderer.poster(1);
  capture(".pio/night.e6");
  renderer.poster(0);
  capture(".pio/poster.e6");
  memcpy(original, frame, FrameBytes);
  renderer.rotate180();
  assert(memcmp(frame, original, FrameBytes) != 0);
  renderer.rotate180();
  assert(memcmp(frame, original, FrameBytes) == 0);
  Calendar m;
  m.city = "深圳";
  renderer.calendar(m);
  capture(".pio/offline.e6");
  m.year = 2026; m.month = 12; m.day = 18; m.weekday = 5;
  m.hour = 10; m.minute = 28;
  m.weather.temperature = 25; m.weather.code = 0;
  assert(m.weather.valid(100) && !m.weather.valid(3600000));
  m.agenda[0] = "会议 10:00"; m.agenda[1] = "出发 14:00";
  m.battery = 85; m.steps = 2368; m.air = "良好";
  renderer.calendar(m);
  capture(".pio/calendar.e6");
  for (int y = 178; y < 402; ++y)
    assert(memcmp(frame + y*240+7, original + y*240+7, 226) == 0);
  puts("PASS: refresh policy, navigation, gestures, palette, rotation, weather, calendar and posters");
}
