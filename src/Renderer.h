#pragma once
#include "Album.h"

namespace album {
class Renderer {
 public:
  explicit Renderer(uint8_t *data) : pixels(data) {}
  void bars();
  void poster(int variant);
  void calendar(const Calendar &model);  // keep the middle of the current frame
  void rotate180();

 private:
  uint8_t *pixels;
  void pixel(int x, int y, Ink color);
  void rect(int x, int y, int w, int h, Ink color);
  void line(int x, int y, int x2, int y2, Ink color, int weight = 1);
  void disc(int x, int y, int r, Ink color);
  void box(int x, int y, int w, int h, int r, Ink color);
  void pine(int x, int base, int h, Ink color);
  void weatherIcon(int x, int y, int code);
  void card(int x, int y, int w, int h, Ink color);
  enum Font { Label, Big, Value };
  void text(int x, int baseline, const char *str, Font font = Label,
            Ink ink = Black, int limit = Width);
};
}  // namespace album
