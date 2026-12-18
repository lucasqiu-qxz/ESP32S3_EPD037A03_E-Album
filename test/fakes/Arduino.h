#pragma once
#include <stdint.h>
#include <stddef.h>
#include <initializer_list>

enum { LOW, HIGH, OUTPUT, INPUT_PULLDOWN };
extern bool busyHigh, dataMode, chipSelected;
extern uint32_t ticks;
inline uint32_t millis() { return ticks; }
inline void delay(uint32_t ms) { ticks += ms; }
inline void pinMode(int, int) {}
void digitalWrite(int pin, int level);
int digitalRead(int pin);
template<typename T> T min(T a, T b) { return a < b ? a : b; }

struct Log {
  void println(const char *) {}
  void printf(const char *, int) {}
};
extern Log Serial;
