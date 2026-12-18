#include "Renderer.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

namespace album {
namespace {
struct Glyph {
  const char *utf8;
  uint16_t offset;
  int advance, left, top, w, h;
};
#include "Glyphs.inc"

const char *condition(int code) {
  if (code < 0) return "--";
  if (code == 0) return "晴";
  if (code <= 2) return "多云";
  if (code == 3) return "阴";
  if (code <= 48) return "雾";
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "雪";
  return code >= 95 ? "雷雨" : "雨";
}
}  // namespace

void Renderer::pixel(int x, int y, Ink color) {
  if (unsigned(x) >= Width || unsigned(y) >= Height) return;
  uint8_t &pair = pixels[(y * Width + x) / 2];
  pair = x & 1 ? (pair & 0xf0) | color : (pair & 0x0f) | (color << 4);
}

void Renderer::rect(int x, int y, int w, int h, Ink color) {
  for (int j = 0; j < h; ++j)
    for (int i = 0; i < w; ++i) pixel(x + i, y + j, color);
}

void Renderer::line(int x, int y, int x2, int y2, Ink color, int weight) {
  int dx = abs(x2 - x), dy = abs(y2 - y);
  int n = dx > dy ? dx : dy;
  if (!n) n = 1;
  for (int i = 0; i <= n; ++i)
    rect(x + i * (x2 - x) / n, y + i * (y2 - y) / n, weight, weight, color);
}

void Renderer::disc(int x, int y, int r, Ink color) {
  for (int j = -r; j <= r; ++j)
    for (int i = -r; i <= r; ++i)
      if (i * i + j * j <= r * r) pixel(x + i, y + j, color);
}

void Renderer::box(int x, int y, int w, int h, int r, Ink color) {
  rect(x + r, y, w - 2*r, h, color);
  rect(x, y + r, w, h - 2*r, color);
  for (int i = 0; i < 2; ++i)
    for (int j = 0; j < 2; ++j)
      disc(x + r + i*(w - 2*r - 1), y + r + j*(h - 2*r - 1), r, color);
}

void Renderer::text(int x, int baseline, const char *str, Font font, Ink ink, int limit) {
  const Glyph *set = font == Big ? Clock : font == Value ? Values : Labels;
  const uint8_t *bits = font == Big ? ClockBits : font == Value ? ValuesBits : LabelsBits;
  const size_t count = (font == Big ? sizeof Clock : font == Value ? sizeof Values
                                                                   : sizeof Labels) / sizeof(Glyph);
  while (*str) {
    size_t i = 0;
    while (i < count && strncmp(str, set[i].utf8, strlen(set[i].utf8))) ++i;
    if (i == count) {
      do { ++str; } while ((*str & 0xc0) == 0x80);
      if (x + 19 > limit) break;
      rect(x, baseline-16, 16, 16, ink);
      rect(x+2, baseline-14, 12, 12, White);
      x += 19;
      continue;
    }
    const Glyph &g = set[i];
    if (x + g.advance > limit) break;
    for (int row = 0; row < g.h; ++row) {
      const uint8_t *p = bits + g.offset + row*((g.w + 7)/8);
      for (int col = 0; col < g.w; ++col)
        if (p[col/8] & (0x80 >> (col%8)))
          pixel(x + g.left + col, baseline + g.top + row, ink);
    }
    x += g.advance;
    str += strlen(g.utf8);
  }
}

void Renderer::rotate180() {
  for (size_t i = 0; i < FrameBytes / 2; ++i) {
    uint8_t &a = pixels[i], &b = pixels[FrameBytes - 1 - i];
    uint8_t tmp = a;
    a = (b << 4) | (b >> 4);
    b = (tmp << 4) | (tmp >> 4);
  }
}

void Renderer::bars() {
  const Ink colors[] = {Black, White, Yellow, Red, Blue, Green};
  for (int i = 0; i < 6; ++i)
    memset(pixels + i * FrameBytes / 6, colors[i] * 17, FrameBytes / 6);
}

void Renderer::weatherIcon(int x, int y, int code) {
  if (code < 0) { text(x-13, y+8, "--", Label, Blue); return; }
  if (code <= 2) {
    disc(x, y, 21, Red);
    for (int i = -1; i <= 1; ++i)
      for (int j = -1; j <= 1; ++j) {
        if (!i && !j) continue;
        int start = i && j ? 20 : 28;
        int end = i && j ? 26 : 37;
        line(x+i*start-2, y+j*start-2, x+i*end-2, y+j*end-2, Red, 4);
      }
    if (code == 0) return;
    x += 9;
    y += 13;
  }
  disc(x-19, y+1, 14, Blue);
  disc(x, y-6, 20, Blue);
  disc(x+20, y+2, 13, Blue);
  rect(x-20, y, 40, 16, Blue);
  if (code >= 51) {
    for (int i = -1; i <= 1; ++i)
      line(x+16*i, y+22, x+16*i-4, y+30, Blue, 4);
  }
}

void Renderer::card(int x, int y, int w, int h, Ink color) {
  box(x, y, w, h, 16, color);
  box(x+3, y+3, w-6, h-6, 13, White);
  for (int j = 6; j < h-6; j+=2)
    for (int i = 6 + (j&2); i < w-6; i+=4) pixel(x+i, y+j, color);
}

void Renderer::calendar(const Calendar &m) {
  char s[48];
  rect(0, 0, Width, 178, White);
  rect(0, 402, Width, Height-402, White);
  rect(0, 178, 14, 224, White);
  rect(466, 178, 14, 224, White);
  if (m.year) {
    snprintf(s, sizeof s, "%02d:%02d", m.hour, m.minute);
    text(14, 103, s, Big);
    const char *days[] = {"日","一","二","三","四","五","六"};
    snprintf(s, sizeof s, "%04d / %02d / %02d   周%s", m.year, m.month, m.day, days[m.weekday]);
    text(21, 151, s);
  } else {
    text(20, 103, "--:--", Big);
    text(22, 151, "待同步");
  }
  weatherIcon(382, 50, m.weather.code);
  if (m.weather.code >= 0) snprintf(s, sizeof s, "%d°C", m.weather.temperature);
  else strcpy(s, "--°C");
  text(m.weather.temperature < -9 ? 317 : 333, 125, s, Value);
  snprintf(s, sizeof s, "%s  %s", m.city, condition(m.weather.code));
  int glyphs = 0;
  for (const char *p = s; *p; ++p) if ((*p & 0xc0) != 0x80) ++glyphs;
  text(382 - (glyphs - 2)*23/2 - 5, 159, s, Label, Black, 475);

  card(14, 417, 271, 143, Yellow);
  card(297, 417, 169, 143, Red);
  card(14, 572, 220, 132, Blue);
  card(246, 572, 220, 132, Green);

  // Calendar, battery, shoe and leaf symbols.
  box(32, 438, 32, 28, 4, Black);
  rect(35, 447, 26, 16, White);
  for (int i = 0; i < 2; ++i) {
    rect(39+i*14, 433, 4, 9, Black);
    rect(40+i*10, 452, 5, 5, Black);
  }
  text(78, 461, "今日计划");
  for (int i = 0; i < 2; ++i) {
    if (!m.agenda[i] && i) continue;
    disc(41, 494+i*36, 5, Red);
    text(58, 502+i*36, m.agenda[i] ? m.agenda[i] : "--", Label, Black, 273);
  }
  box(316, 444, 33, 20, 3, Black);
  rect(319, 447, 27, 14, White);
  rect(349, 449, 4, 10, Black);
  if (m.battery >= 0 && m.battery <= 100) {
    rect(321, 449, m.battery*23/100, 10, Red);
    snprintf(s, sizeof s, "%d%%", m.battery);
  } else strcpy(s, "--");
  text(367, 463, "电量");
  text(320, 529, s, Value);

  for (int i = 0; i < 2; ++i) {
    box(34+i*15, 593+i*7, 11, 19, 5, Black);
    disc(39+i*15, 619+i*7, 4, Black);
  }
  text(78, 619, "步数");
  if (m.steps >= 0) snprintf(s, sizeof s, "%d", m.steps);
  else strcpy(s, "--");
  text(36, 679, s, Value, Black, 222);

  disc(282, 607, 14, Black);
  rect(282, 593, 14, 14, Black);
  line(265, 624, 285, 604, Black, 3);
  line(274, 615, 289, 600, White, 2);
  text(310, 619, "空气质量");
  text(268, 675, m.air ? m.air : "--", Label, Black, 450);
}
}  // namespace album
