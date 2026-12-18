#include "Renderer.h"
#include <stdlib.h>
#include <string.h>

namespace album {
void Renderer::pine(int x, int base, int h, Ink ink) {
  rect(x-h/40, base-h, 1+h/20, h, ink);
  for (int i = 0; i < h*9/10; ++i) {
    int radius = i/7 + (i*5 % h)/12;
    line(x-radius, base-h+i, x+radius, base-h+i, ink);
  }
}

// Two original six-ink landscapes. The horizon also fits the calendar crop.
void Renderer::poster(int variant) {
  bool night = variant & 1;
  uint32_t seed = 803;
  auto random = [&seed](int range) {
    seed = seed*1664525u + 1013904223u;
    return int((seed >> 8) % range);
  };
  memset(pixels, (night ? Blue : White)*17, FrameBytes);
  for (int y = 0; y < 365; ++y)
    for (int x = 0; x < Width; ++x) {
      if (!night && ((x*11+y*7)&15) < (340-y)/28) pixel(x, y, Blue);
      if (night && random(480) == 0) pixel(x, y, White);
    }

  const int sun = night ? 133 : 338;
  disc(sun, 241, 62, night ? Yellow : Red);
  if (night) disc(sun-20, 222, 53, Blue);
  for (int k = 0; k < 9; ++k) {
    int x = random(530)-40, y = 40+random(236);
    if (abs(x-sun) < 110 && y > 155) continue;
    for (int i = 0; i < 6; ++i) {
      int r = 6+random(21);
      disc(x+i*12, y-r/2, r, White);
    }
    rect(x-26, y, 125, 3, White);
  }
  for (int i = 0; i < 5; ++i) {
    int x = night ? 260+i*26 : 87+i*25;
    int y = 227 + abs(i-2)*12 + random(11);
    line(x-9, y-5, x, y, Black, 2);
    line(x, y, x+9, y-6, Black, 2);
  }

  for (int layer = 0; layer < 3; ++layer) {
    int peak = (night ? 325 : 117) + 57*layer;
    for (int x = 0; x < Width; ++x) {
      int d = abs(x-peak);
      if (d > 210) d = abs(d-420);
      int y0 = 245+layer*33+d*(7-layer)/12 + abs((x+58*layer)%55-28)/3 + random(4);
      for (int y = y0; y < 385; ++y) {
        Ink c = layer == 0 ? Blue : layer == 1 ? Green : Black;
        if (layer == 0 && y < 283 + random(16) && y-y0 < 37) c = White;
        else if (layer == 0 && (x < peak || night) && random(7) < 3) c = Black;
        else if (layer == 1 && ((x+y*2)&3) == 0) c = night ? Black : Yellow;
        else if (layer == 2 && random(8) < 3) c = Green;
        pixel(x,y,c);
      }
    }
  }
  for (int i = 0; i < 48; ++i) {
    int x = random(480);
    if (abs(x-sun)>84) pine(x, 387, 12+random(57), Black);
  }
  rect(0, 381, Width, 339, Blue);
  for (int i = 0; i < 1750; ++i) {
    int x = random(490)-10, y = 381+random(339);
    Ink ink = random(4) == 0 ? Black : White;
    if (abs(x-sun) < (y-381)/6+random(36)) ink = night ? Yellow : (random(2) ? Red : Yellow);
    if (night && ink == White && random(4)) ink = Black;
    rect(x, y, 2+random(34), 1+random(2), ink);
  }
  const int mast = night ? 300 : 192;
  for (int i = 0; i < 92; ++i) {
    rect(mast-i*5/8, 413+i, 1+i*5/8, 1, White);
    if (i > 18) rect(mast+5, 413+i, (i-18)/2, 1, Red);
  }
  rect(mast, 409, 3, 102, Black);
  for (int i = 0; i < 16; ++i) rect(mast-65+i, 509+i, 120-i*2, 1, Black);
  for (int j = 0; j < 18; ++j)
    rect(mast-46+random(55), 528+random(25), random(43), 2, Black);

  for (int x = 0; x < Width; ++x) {
    int coast = 704-abs(x-213)*2/5 + random(12);
    rect(x, coast, 1, Height-coast, Green);
    rect(x, coast+19+random(21), 1, Height-coast, Black);
  }
  for (int j = 0; j < 17; ++j) {
    int x = random(122);
    pine(x, 690, 81+random(210-x), Black);
    pine(475-x/2, 660, 80+random(183-x), Black);
  }
}
}  // namespace album
