#pragma once
#include <stdint.h>

// OSPTEK ESP32-S3 reference pins. The EPD's SDA is SPI MOSI.
namespace pins {
constexpr int Busy = 11, Cs = 12, Dc = 13, Reset = 14, Mosi = 15, Clock = 16;
constexpr int TouchSda = 8, TouchScl = 9;
constexpr uint8_t TouchAddress = 0x38;
constexpr bool SwapXY = false, MirrorX = false, MirrorY = false;
constexpr int SwipeDistance = 48;  // touch controller units
constexpr uint32_t SpiHz = 4000000;  // Set 2000000 for long wires or pixel errors.
}

#if __has_include("LocalConfig.h")
#include "LocalConfig.h"
#else
#include "LocalConfig.example.h"
#endif
