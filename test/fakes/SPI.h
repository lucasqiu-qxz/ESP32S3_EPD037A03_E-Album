#pragma once
#include <stdint.h>
#include <stddef.h>
enum { MSBFIRST, SPI_MODE0 };
struct SPISettings {
  uint32_t hz;
  SPISettings(uint32_t hz, int, int) : hz(hz) {}
};
struct MockSPI {
  void begin(int, int, int, int);
  void write(uint8_t value) { writeBytes(&value, 1); }
  void beginTransaction(SPISettings);
  void endTransaction() {}
  void writeBytes(uint8_t *, size_t);
};
extern MockSPI SPI;
