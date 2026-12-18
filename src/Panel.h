#pragma once
#include "Album.h"

namespace album {
class Panel {
 public:
  void begin();
  bool ready() const { return stage == Idle; }
  bool failed() const { return stage == Fault; }
  void show(uint8_t *pixels);
  void tick();

 private:
  enum Stage { Idle, Reset, Data, Transfer, Power, Refresh, Off, Fault };
  Stage stage = Idle;
  uint8_t *frame = nullptr;
  size_t offset = 0;
  uint32_t since = 0;
  void wait(Stage next);
};
}  // namespace album
