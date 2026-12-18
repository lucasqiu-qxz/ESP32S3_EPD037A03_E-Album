#include "Touch.h"
#include "User_Setup.h"
#ifdef ALBUM_FT62XX
#include <Arduino.h>
#include <Wire.h>
#endif

namespace album {
#ifdef ALBUM_FT62XX
namespace {
Gesture gesture;
bool available = false;
}

void beginTouch() {
  Wire.begin(pins::TouchSda, pins::TouchScl, 100000);
  Wire.beginTransmission(pins::TouchAddress);
  available = Wire.endTransmission() == 0;
  Serial.println(available ? "Touch 0x38 detected" : "Touch 0x38 missing. Use phone or serial.");
}

Action pollTouch() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (!available || now - last < 16) return Action::None;
  last = now;
  // FT62xx: TD_STATUS, P1_XH, P1_XL, P1_YH, P1_YL.
  Wire.beginTransmission(pins::TouchAddress);
  Wire.write(0x02);
  if (Wire.endTransmission(false) || Wire.requestFrom(pins::TouchAddress, size_t(5), true) != 5) {
    gesture = Gesture();
    return Action::None;
  }
  int fingers = Wire.read() & 15;
  int x = (Wire.read() & 15) << 8;
  x |= Wire.read();
  int y = (Wire.read() & 15) << 8;
  y |= Wire.read();
  if (pins::SwapXY) { int t = x; x = y; y = t; }
  if (pins::MirrorX != config::Rotate180) x = -x;
  if (pins::MirrorY != config::Rotate180) y = -y;
  return gesture.sample(fingers, x, y, now, pins::SwipeDistance);
}
#else
void beginTouch() {}
Action pollTouch() { return Action::None; }
#endif
}  // namespace album
