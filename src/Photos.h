#pragma once
#include "Album.h"

namespace album {
struct Photos {
  bool mounted = false;
  uint8_t slots[MaxPhotos] = {};
  void begin(Album &album);
  void scan(Album &album, int select);
  bool read(int index, uint8_t *pixels) const;
  bool save(int slot, const uint8_t *pixels) const;
};
}  // namespace album
