// JD7601 timing adapted from OSPTEK (CC BY 4.0), see doc/WIRING.md.
// Arduino SPI and a polled state machine keep input active during a full refresh.
#include <Arduino.h>
#include <SPI.h>
#include "Panel.h"
#include "User_Setup.h"

namespace album {
namespace {
void write(bool data, uint8_t *bytes, size_t size) {
  SPI.beginTransaction(SPISettings(pins::SpiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(pins::Dc, data ? HIGH : LOW);
  digitalWrite(pins::Cs, LOW);
  SPI.writeBytes(bytes, size);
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
  pinMode(pins::Busy, INPUT_PULLDOWN);
  for (int pin : {pins::Cs, pins::Dc, pins::Reset}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  SPI.begin(pins::Clock, -1, pins::Mosi, -1);
}

void Panel::wait(Stage next) {
  stage = next;
  since = millis();
}

void Panel::show(uint8_t *pixels) {
  frame = pixels;
  offset = 0;
  for (int i = 0; i < 2; ++i) {
    digitalWrite(pins::Reset, LOW);
    delay(20);
    digitalWrite(pins::Reset, HIGH);
    delay(10);
  }
  wait(Reset);
}

void Panel::tick() {
  if (stage == Idle || stage == Fault) return;
  if (stage == Transfer) {
    const size_t n = min(size_t(4096), FrameBytes - offset);
    write(true, frame + offset, n);
    offset += n;
    if (offset == FrameBytes) {
      command(0x04);
      wait(Power);
    }
    return;
  }

  const uint32_t elapsed = millis() - since;
  if (elapsed < 10) return;
  if (digitalRead(pins::Busy) == LOW) {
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
    case Data: stage = Transfer; break;
    case Power: delay(10); command(0x12, 0x00); wait(Refresh); break;
    case Refresh: command(0x02, 0x00); wait(Off); break;
    case Off:
      delay(20);
      command(0x07, 0xA5);
      stage = Idle;
      Serial.println("EPD idle");
      break;
    default: break;
  }
}
}  // namespace album
