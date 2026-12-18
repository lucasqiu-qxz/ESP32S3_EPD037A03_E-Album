#pragma once
#include <stdint.h>
#include <stddef.h>
enum { MSBFIRST, SPI_MODE0 };
struct SPISettings {
  SPISettings(int, int, int) {}
};
struct MockSPI {
  void begin(int, int, int, int) {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}
  void writeBytes(uint8_t *, size_t);
};
extern MockSPI SPI;
