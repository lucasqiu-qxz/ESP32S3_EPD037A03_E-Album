// Drive the real JD7601 state machine with a simulated clock and SPI sink.
#include <Arduino.h>
#include <SPI.h>
#include "Panel.h"
#include "User_Setup.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace album;
bool busyHigh, dataMode, chipSelected;
uint32_t ticks = 0xfffffff0;
Log Serial;
MockSPI SPI;
static uint8_t frame[FrameBytes], transfers[16];
static size_t sent, small, pulses;
static bool dcOutput;

void pinMode(int pin, int mode) {
  if (pin == pins::Dc) dcOutput = mode == OUTPUT;
}

void MockSPI::begin(int, int miso, int, int) {
  // Simulate the fallback MISO input of Arduino-ESP32 2.0.17 on S3.
  pinMode(miso < 0 ? 13 : miso, 0);
}

void MockSPI::beginTransaction(SPISettings config) {
  assert(config.hz == pins::SpiHz);
}

void digitalWrite(int pin, int level) {
  if (pin == pins::Dc) dataMode = level;
  if (pin == pins::Cs) chipSelected = !level;
  if (pin == pins::Reset && !level) ++pulses;
}
int digitalRead(int pin) { assert(pin == pins::Busy); return busyHigh; }

void MockSPI::writeBytes(uint8_t *p, size_t n) {
  assert(chipSelected && busyHigh);
  if (n == 1) {
    assert(small < sizeof transfers);
    const bool data = small == 1 || small == 5 || small == 7 || small == 9;
    assert(dataMode == data);
    transfers[small++] = *p;
  } else {
    assert(dataMode && small == 3 && n <= 4096 && sent + n <= FrameBytes);
    // Decode SPI independently, including both ends of each vertical column.
    for (size_t i = 0; i < n * 2; ++i) {
      size_t pos = 2 * sent + i;
      int x = pos / Height, y = Height - 1 - pos % Height;
      uint8_t pair = frame[(y * Width + x) / 2];
      int expected = (x & 1) ? (pair & 15) : (pair >> 4);
      assert(((p[i / 2] >> ((i & 1) ? 0 : 4)) & 15) == expected);
    }
    sent += n;
  }
}

// Hold BUSY after the actual DRF write. The clock here is an input to the test.
static void simulateRefresh(uint32_t releaseMs, uint32_t assertMs = 0) {
  small = sent = 0;
  busyHigh = true;
  Panel panel;
  panel.begin();
  panel.show(frame);
  for (int i = 0; i < 70 && small < 6; ++i) {
    ticks += 10;
    panel.tick();
  }
  assert(small == 6 && transfers[4] == 0x12 && transfers[5] == 0);
  assert(sent == FrameBytes && panel.transferMs() == 60 * 10);
  // A missing pulse must not be accepted as an instant refresh.
  const uint32_t start = ticks;
  const uint32_t firstLow = releaseMs ? assertMs : 150;
  for (uint32_t ms = 1; ms < firstLow; ++ms) {
    ticks = start + ms;
    panel.tick();
    assert(!panel.sawBusy() && !panel.failed() && !panel.ready() && small == 6);
  }
  if (releaseMs) {
    busyHigh = false;
    ticks = start + (assertMs < 10 ? 10 : assertMs);
    panel.tick();
    assert(panel.sawBusy() && small == 6 && !panel.failed());
    ticks = start + releaseMs;
    panel.tick();
    assert(small == 6 && !panel.ready());
    assert(panel.failed() == (releaseMs > 60000));
    busyHigh = true;
  } else {
    ticks = start + 150;
  }
  panel.tick();
  if (releaseMs > 60000) {
    assert(panel.failed() && small == 6 && !panel.ready());
    return;
  }
  assert(small == 8 && transfers[6] == 0x02 && transfers[7] == 0);
  assert(panel.refreshMs() == releaseMs && !panel.ready());
  ticks += 10;
  panel.tick();
  assert(small == 10 && transfers[8] == 0x07 && transfers[9] == 0xa5);
  if (releaseMs) {
    assert(panel.ready() && panel.sawBusy() && !panel.failed());
  } else {
    assert(panel.failed() && !panel.sawBusy() && !panel.ready());
    panel.tick();
    assert(small == 10);
    small = sent = 0;
    panel.show(frame);
    assert(!panel.failed() && !panel.ready() && !panel.sawBusy());
    for (int i = 0; i < 70 && !panel.ready(); ++i) {
      busyHigh = small != 6 || panel.sawBusy();
      ticks += 10;
      panel.tick();
    }
    assert(panel.ready() && panel.sawBusy() && panel.refreshMs() == 20);
    assert(small == 10 && sent == FrameBytes);
  }
}

int main() {
  const uint8_t palette[] = {0, 1, 2, 3, 5, 6};
  uint32_t seed = 7;
  for (auto &pair : frame) {
    seed = seed * 1664525u + 1013904223u;
    pair = (palette[(seed >> 8) % 6] << 4) | palette[(seed >> 24) % 6];
  }
  Panel p;
  p.begin();
  assert(dcOutput);
  p.show(frame);
  assert(!p.ready() && pulses == 2);
  ticks += 1000;
  p.tick();
  assert(!small && !sent && !p.failed());
  busyHigh = true;
  for (int i = 0; i < 100 && !p.ready(); ++i) {
    ticks += 20;
    p.tick();
    if (small == 6) {
      assert(sent == FrameBytes && !p.transferring());
      busyHigh = false;
      ticks += 12000;
      p.tick();
      assert(p.sawBusy() && !p.failed() && !p.ready());
      busyHigh = true;
    }
  }
  uint8_t expected[] = {0xe9,1,0x10,0x04,0x12,0,0x02,0,0x07,0xa5};
  assert(p.ready() && sent == FrameBytes && small == sizeof expected);
  assert(p.transferMs() == 60 * 20);
  assert(p.sawBusy() && p.refreshMs() == 12020);
  assert(!memcmp(transfers, expected, sizeof expected));
  busyHigh = false;
  p.show(frame);
  assert(!p.sawBusy() && p.refreshMs() == 0 && p.transferMs() == 0);
  ticks += 60001;
  p.tick();
  assert(p.failed() && !p.ready());
  p.show(frame);
  assert(!p.failed() && !p.ready());
  for (uint32_t ms : {0, 28748, 60000, 60001}) simulateRefresh(ms);
  for (uint32_t ms : {20, 60, 149, 150}) {
    ticks = 0xfffffd00;  // wrap during the DRF assertion window
    simulateRefresh(28748, ms);
  }
  puts("PASS: JD7601 DC, commands, 345600 pixels, delayed/missing BUSY, timeout and restart");
}
