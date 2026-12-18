#pragma once
#include <stdint.h>
#include <stddef.h>

namespace album {
constexpr int Width = 480, Height = 720;
constexpr size_t FrameBytes = Width * Height / 2;
constexpr int MaxPhotos = 50;
enum Ink : uint8_t { Black = 0, White = 1, Yellow = 2, Red = 3, Blue = 5, Green = 6 };
bool validPixels(const uint8_t *data, size_t length);

enum class Page { Photo, Calendar, Bars };
enum class Action { None, Next, Previous, Calendar, Photo, Bars, Reload };

// Clock and weather changes never queue a second frame during an update.
// The hold interval starts when the panel returns to idle, including on wrap.
struct CalendarSchedule {
  static constexpr uint32_t HoldMs = 45000;
  uint32_t displayedMinute = 0, finishedMs = 0;
  bool pending = false;
  void started(uint32_t target);
  void finished(uint32_t now);
  bool due(uint32_t now, uint32_t target, unsigned minutes, uint32_t frameMs) const;
};

struct Album {
  Page page = Page::Photo;
  int index = 0;
  int count = 2;  // Built-in posters until the first photo is imported.
  bool dirty = true;
  uint16_t calendarMinutes = 0;  // Loaded from configuration or NVS at startup.
  CalendarSchedule calendar;
  // Let a quick sequence of left/right gestures settle before starting the
  // irreversible display waveform. A direct selection can start immediately.
  static constexpr uint32_t BrowseMs = 250;
  uint32_t browsedAt = 0;
  bool browsing = false;
  void apply(Action action, uint32_t now = 0);
  bool readyToDraw(uint32_t now) const {
    return dirty && (!browsing || now - browsedAt >= BrowseMs);
  }
};

struct Gesture {
  bool active = false, cancelled = false;
  int x0, y0, x1, y1;
  uint32_t started;
  Action sample(int fingers, int x, int y, uint32_t now, int threshold);
};

struct Weather {
  int temperature = 0;
  int code = -1;
  uint32_t received = 0;
  bool valid(uint32_t now) const {
    return code >= 0 && now - received < 60UL * 60 * 1000;
  }
};

// Widget data is provided by the application. nullptr / -1 means unavailable.
struct Calendar {
  int year = 0, month = 0, day = 0, weekday = 0, hour = 0, minute = 0;
  Weather weather;
  const char *city = "";
  const char *agenda[2] = {nullptr, nullptr};
  int battery = -1;
  int steps = -1;
  const char *air = nullptr;
};
}  // namespace album
