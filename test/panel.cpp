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
    assert(dataMode && small == 3 && n <= 4096 && p == frame + sent);
    sent += n;
  }
}

int main() {
  Panel p;
  p.begin();
  p.show(frame);
  assert(!p.ready() && pulses == 2);
  ticks += 1000;
  p.tick();
  assert(!small && !sent && !p.failed());
  busyHigh = true;
  for (int i = 0; i < 100 && !p.ready(); ++i) {
    ticks += 20;
    p.tick();
  }
  uint8_t expected[] = {0xe9,1,0x10,0x04,0x12,0,0x02,0,0x07,0xa5};
  assert(p.ready() && sent == FrameBytes && small == sizeof expected);
  assert(!memcmp(transfers, expected, sizeof expected));
  busyHigh = false;
  p.show(frame);
  ticks += 60001;
  p.tick();
  assert(p.failed() && !p.ready());
  p.show(frame);
  assert(!p.failed() && !p.ready());
  puts("PASS: JD7601 reset, command/data, frame size, BUSY timeout and restart");
}
