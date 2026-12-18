// JD7601 timing adapted from OSPTEK (CC BY 4.0), see doc/WIRING.md.
// Arduino SPI and a polled state machine keep input active during a full refresh.
#include <Arduino.h>
#include <SPI.h>
#include "Panel.h"
#include "User_Setup.h"

namespace album {
namespace {
// OSPTEK HueLeaf EPD037A02 profile. BUSY can stay high briefly after DRF.
constexpr uint32_t RefreshAssertMs = 150;

void write(bool data, uint8_t *bytes, size_t size) {
  SPI.beginTransaction(SPISettings(pins::SpiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(pins::Dc, data ? HIGH : LOW);
  digitalWrite(pins::Cs, LOW);
  if (size == 1) SPI.write(*bytes);
  else SPI.writeBytes(bytes, size);
  digitalWrite(pins::Cs, HIGH);
  SPI.endTransaction();
}

void command(uint8_t cmd, int value = -1) {
  write(false, &cmd, 1);
  if (value >= 0) {
    uint8_t byte = value;
    write(true, &byte, 1);
  }
}
}  // namespace

void Panel::begin() {
  // Arduino-ESP32 2.0.17 maps FSPI MISO=-1 to GPIO13 on S3. Configure
  // the control pins afterwards so DC remains an output on this board.
  SPI.begin(pins::Clock, -1, pins::Mosi, -1);
  pinMode(pins::Busy, INPUT_PULLDOWN);
  for (int pin : {pins::Cs, pins::Dc, pins::Reset}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
}

void Panel::wait(Stage next) {
  stage = next;
  since = millis();
}

void Panel::show(uint8_t *pixels) {
  frame = pixels;
  column = 0;
  transferTime = refreshTime = 0;
  busyObserved = false;
  for (int i = 0; i < 2; ++i) {
    digitalWrite(pins::Reset, LOW);
    delay(20);
    digitalWrite(pins::Reset, HIGH);
    delay(10);
  }
  wait(Reset);
}

// The UI and .e6 files use horizontal pairs. JD7601 consumes 480 columns
// of 360 vertical pairs each, starting at the bottom left of the portrait.
void Panel::sendColumns() {
  constexpr int stride = Width / 2;
  constexpr int pairs = Height / 2;
  for (int row = 0; row < pairs; ++row) {
    const uint8_t *lower = frame + (Height - 1 - 2*row) * stride + column/2;
    const uint8_t *upper = lower - stride;
    for (int i = 0; i < ColumnsPerWrite / 2; ++i) {
      const uint8_t a = lower[i], b = upper[i];
      transfer[(2*i) * pairs + row] = (a & 0xf0) | (b >> 4);
      transfer[(2*i + 1) * pairs + row] = (a << 4) | (b & 0x0f);
    }
  }
  write(true, transfer, sizeof transfer);
  column += ColumnsPerWrite;
}

void Panel::tick() {
  if (stage == Idle || stage == Fault) return;
  if (stage == Transfer) {
    sendColumns();
    if (column == Width) {
      transferTime = millis() - since;
      command(0x04);
      wait(Power);
    }
    return;
  }

  const uint32_t elapsed = millis() - since;
  if (elapsed < 10) return;
  if (digitalRead(pins::Busy) == LOW) {
    if (stage == Refresh) busyObserved = true;
    if (elapsed > 60000) {
      Serial.printf("BUSY timeout stage=%d. Check wiring, send r to retry.\n", int(stage));
      stage = Fault;
    }
    return;
  }
  switch (stage) {
    case Reset:
      delay(10);
      command(0xE9, 0x01);
      command(0x10);
      wait(Data);
      break;
    case Data: wait(Transfer); break;
    case Power: delay(10); command(0x12, 0x00); wait(Refresh); break;
    case Refresh:
      // HIGH is completion only after a LOW. A missing pulse still needs
      // power-off and sleep, but must never mark the frame as displayed.
      if (!busyObserved && elapsed < RefreshAssertMs) return;
      if (busyObserved) refreshTime = elapsed;
      command(0x02, 0x00);
      wait(Off);
      break;
    case Off:
      delay(20);
      command(0x07, 0xA5);
      stage = busyObserved ? Idle : Fault;
      if (busyObserved) Serial.println("EPD idle");
      else Serial.println("No BUSY pulse after DRF. Check wiring, send r to retry.");
      break;
    default: break;
  }
}
}  // namespace album
