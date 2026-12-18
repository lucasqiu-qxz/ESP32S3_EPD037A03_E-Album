#pragma once
#include "Album.h"

namespace album {
class Panel {
 public:
  void begin();
  bool ready() const { return stage == Idle; }
  bool transferring() const { return stage == Transfer; }
  bool failed() const { return stage == Fault; }
  uint32_t transferMs() const { return transferTime; }
  uint32_t refreshMs() const { return refreshTime; }
  bool sawBusy() const { return busyObserved; }
  void show(uint8_t *pixels);
  void tick();

 private:
  enum Stage { Idle, Reset, Data, Transfer, Power, Refresh, Off, Fault };
  Stage stage = Idle;
  uint8_t *frame = nullptr;
  static constexpr int ColumnsPerWrite = 8;
  static_assert(Width % ColumnsPerWrite == 0 && Height % 2 == 0, "Panel packing");
  alignas(4) uint8_t transfer[ColumnsPerWrite * (Height / 2)];
  int column = 0;
  void sendColumns();
  uint32_t since = 0;
  uint32_t transferTime = 0, refreshTime = 0;
  bool busyObserved = false;
  void wait(Stage next);
};
}  // namespace album
