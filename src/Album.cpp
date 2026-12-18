#include "Album.h"
#include <stdlib.h>

namespace album {
bool validPixels(const uint8_t *data, size_t length) {
  constexpr uint16_t mask = (1 << Black) | (1 << White) | (1 << Yellow) |
                            (1 << Red) | (1 << Blue) | (1 << Green);
  for (size_t i = 0; i < length; ++i)
    if (!(mask & (1 << (data[i] >> 4))) || !(mask & (1 << (data[i] & 15)))) return false;
  return true;
}

void Album::apply(Action action) {
  const Page oldPage = page;
  const int oldIndex = index;
  switch (action) {
    case Action::Next:
    case Action::Previous:
      if (count > 0) index = (index + (action == Action::Next ? 1 : count - 1)) % count;
      page = Page::Photo;
      break;
    case Action::Calendar: page = Page::Calendar; break;
    case Action::Photo: page = Page::Photo; break;
    case Action::Bars: page = Page::Bars; break;
    case Action::Reload: dirty = true; break;
    case Action::None: break;
  }
  if (page != oldPage || index != oldIndex) dirty = true;
}

Action Gesture::sample(int fingers, int x, int y, uint32_t now, int threshold) {
  if (fingers != 0) {
    if (fingers != 1) cancelled = true;
    if (!active) {
      active = true;
      started = now;
      x0 = x;
      y0 = y;
    }
    x1 = x;
    y1 = y;
    return Action::None;
  }
  const bool accept = active && !cancelled && now - started <= 1200;
  active = cancelled = false;
  if (!accept) return Action::None;
  const int dx = x1 - x0, dy = y1 - y0;
  if (abs(dx) >= threshold && abs(dx) > abs(dy) * 3 / 2)
    return dx < 0 ? Action::Next : Action::Previous;
  if (abs(dy) >= threshold && abs(dy) > abs(dx) * 3 / 2)
    return dy < 0 ? Action::Calendar : Action::Photo;
  return Action::None;
}
}  // namespace album
