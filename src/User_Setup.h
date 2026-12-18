#pragma once
#include <stdint.h>

// OSPTEK ESP32-S3 reference pins. The EPD's SDA is SPI MOSI.
namespace pins {
constexpr int Busy = 11, Cs = 12, Dc = 13, Reset = 14, Mosi = 15, Clock = 16;
constexpr int TouchSda = 8, TouchScl = 9;
constexpr uint8_t TouchAddress = 0x38;
constexpr bool SwapXY = false, MirrorX = false, MirrorY = false;
constexpr int SwipeDistance = 48;  // touch controller units
// Short wires on the tested S3. Override with -D ALBUM_SPI_HZ=4000000 if needed.
#ifndef ALBUM_SPI_HZ
#define ALBUM_SPI_HZ 10000000
#endif
constexpr uint32_t SpiHz = ALBUM_SPI_HZ;
static_assert(SpiHz > 0 && SpiHz <= 10000000, "Check EPD SPI clock (Hz)");
}

#if __has_include("LocalConfig.h")
#include "LocalConfig.h"
#else
#include "LocalConfig.example.h"
#endif
