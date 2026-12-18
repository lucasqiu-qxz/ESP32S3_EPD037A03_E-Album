#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include "Photos.h"

namespace album {
namespace {
Preferences displayState;
bool canRemember = false;

String filename(int slot) {
  char path[12];
  snprintf(path, sizeof path, "/%02d.e6", slot);
  return String(path);
}
}  // namespace

void Photos::begin(Album &album) {
  canRemember = displayState.begin("album-screen", false);
  if (canRemember && displayState.isKey("photo"))
    retained = displayState.getULong64("photo", 0);
  mounted = LittleFS.begin(false);
  if (!mounted) Serial.println("LittleFS unavailable. See doc/FLASH.md (uploadfs).");
  else scan(album, int(retained >> 32));
}

// The loop owns this record. No writes on unchanged boots or calendar ticks.
void Photos::remember(uint64_t value) {
  if (retained == value || !canRemember) return;
  if (displayState.putULong64("photo", value) != sizeof value) {
    Serial.println("Cannot update screen record. Check NVS, send r to force refresh.");
    canRemember = false;
    retained = 0;
    return;
  }
  retained = value;
}

int Photos::list(uint8_t *out) const {
  memset(out, 0, MaxPhotos);
  if (!mounted) return 0;
  // LittleFS.exists() in Arduino-ESP32 2.x logs each unused slot as an error.
  bool present[MaxPhotos + 1] = {};
  File root = LittleFS.open("/");
  if (!root) Serial.println("Photo directory unavailable");
  while (root) {
    File f = root.openNextFile();
    if (!f) break;
    if (f.isDirectory()) continue;
    const char *name = f.name();
    if (strlen(name) != 5 || strcmp(name + 2, ".e6") != 0 ||
        !isDigit(name[0]) || !isDigit(name[1])) continue;
    const int id = (name[0] - '0') * 10 + (name[1] - '0');
    if (id > 0 && id <= MaxPhotos) {
      if (f.size() == FrameBytes) present[id] = true;
      else Serial.printf("Invalid frame size: %s\n", name);
    }
  }
  int count = 0;
  for (int i = 1; i <= MaxPhotos; ++i)
    if (present[i]) out[count++] = i;
  return count;
}

void Photos::scan(Album &album, int select) {
  const int count = list(slots);
  album.index = 0;
  for (int i = 0; i < count; ++i)
    if (slots[i] == select) album.index = i;
  album.count = count ? count : 2;
  album.apply(Action::Photo);
  album.apply(Action::Reload);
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
