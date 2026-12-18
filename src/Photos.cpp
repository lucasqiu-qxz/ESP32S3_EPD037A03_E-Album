#include <Arduino.h>
#include <LittleFS.h>
#include "Photos.h"

namespace album {
namespace {
String filename(int slot) {
  char path[12];
  snprintf(path, sizeof path, "/%02d.e6", slot);
  return String(path);
}
}  // namespace

void Photos::begin(Album &album) {
  mounted = LittleFS.begin(false);
  if (!mounted) Serial.println("LittleFS unavailable. See doc/FLASH.md (uploadfs).");
  else scan(album, 0);
}

void Photos::scan(Album &album, int select) {
  memset(slots, 0, sizeof slots);
  int count = 0;
  album.index = 0;
  for (int i = 1; i <= MaxPhotos; ++i) {
    const String path = filename(i);
    if (!LittleFS.exists(path)) continue;
    File f = LittleFS.open(path, FILE_READ);
    if (!f || f.size() != FrameBytes) {
      Serial.printf("Invalid frame size: %s\n", path.c_str());
      continue;
    }
    if (select == i) album.index = count;
    slots[count++] = i;
  }
  album.count = count ? count : 2;
  album.page = Page::Photo;
  album.dirty = true;
}

bool Photos::read(int index, uint8_t *pixels) const {
  if (!mounted || !slots[index]) return false;
  File f = LittleFS.open(filename(slots[index]), FILE_READ);
  if (f && f.size() == FrameBytes && f.read(pixels, FrameBytes) == FrameBytes &&
      validPixels(pixels, FrameBytes)) return true;
  Serial.printf("Bad photo %d, fallback to poster\n", slots[index]);
  return false;
}

// Only the HTTP server writes. Install a complete, checked frame by rename.
bool Photos::save(int slot, const uint8_t *pixels) const {
  if (!mounted || slot < 1 || slot > MaxPhotos || !validPixels(pixels, FrameBytes)) return false;
  const char *tmp = "/upload.tmp";
  File f = LittleFS.open(tmp, FILE_WRITE);
  if (!f) return false;
  const size_t bytes = f.write(pixels, FrameBytes);
  f.close();
  if (bytes == FrameBytes && LittleFS.rename(tmp, filename(slot).c_str())) return true;
  LittleFS.remove(tmp);
  return false;
}
}  // namespace album
