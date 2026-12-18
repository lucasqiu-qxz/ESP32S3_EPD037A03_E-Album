#pragma once
#include "Album.h"

namespace album {
struct Photos {
  bool mounted = false;
  uint64_t retained = 0;  // Successful photo only: slot in high 32 bits, frame CRC32 in low 32 bits.
  uint8_t slots[MaxPhotos] = {};
  void begin(Album &album);
  void remember(uint64_t value);
  int list(uint8_t *out) const;  // Caller owns MaxPhotos bytes.
  void scan(Album &album, int select);
  bool read(int index, uint8_t *pixels) const;
  bool save(int slot, const uint8_t *pixels) const;
};
}  // namespace album
