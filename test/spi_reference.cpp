// Host only. spi_reference.py supplies verified driver sources and empty port headers.
// No Arduino, pin, USB or serial access. Times are injected, never predictions.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>

struct Packet {
  uint8_t cmd;
  std::vector<uint8_t> data;
};
static std::vector<Packet> bus;
static void command(uint8_t c) { bus.push_back({c, {}}); }
static void data(uint8_t b) { assert(!bus.empty()); bus.back().data.push_back(b); }
static size_t findCmd(uint8_t cmd) {
  for (size_t i = 0; i < bus.size(); ++i)
    if (bus[i].cmd == cmd) return i;
  return bus.size();
}
static void dump(const char *name) {
  printf("%s:", name);
  for (const auto &p : bus) {
    printf(" %02X", p.cmd);
    if (p.data.size() == 1) printf("=%02X", p.data[0]);
    else if (!p.data.empty()) printf("[%zu]", p.data.size());
  }
  puts("");
}

// LuatOS port shim. The upstream driver owns state, commands, mode checks and order.
struct tiny_epd_driver_t;
struct tiny_epd_t { void *state; const tiny_epd_driver_t *driver; };
using tiny_epd_sleep_mode_t = int;
using tiny_epd_refresh_mode_t = int;
struct tiny_epd_rect_t {};
enum { TINY_EPD_OK, TINY_EPD_ERR_BAD_STATE, TINY_EPD_ERR_UNSUPPORTED_MODE,
       TINY_EPD_SLEEP_AUTO, TINY_EPD_SLEEP_DEEP, TINY_EPD_REFRESH_AUTO,
       TINY_EPD_REFRESH_FULL, MOCK_PARTIAL, MOCK_TIMEOUT };
enum { TINY_EPD_COLOR_BLACK, TINY_EPD_COLOR_WHITE, TINY_EPD_COLOR_YELLOW,
       TINY_EPD_COLOR_RED, TINY_EPD_COLOR_BLUE, TINY_EPD_COLOR_GREEN };
enum { TINY_EPD_SURFACE_INDEX4, TINY_EPD_CAP_REFRESH_FULL=1,
       TINY_EPD_CAP_SLEEP_DEEP=2, TINY_EPD_CAP_COLOR_7=4 };
struct tiny_epd_reset_step_t { int level, ms; };
struct tiny_epd_reset_sequence_t { const tiny_epd_reset_step_t *steps; size_t count; };
struct tiny_epd_palette_entry_t { int color, code; uint32_t rgb; };
struct tiny_epd_surface_desc_t {
  int format, bits, planes, size, background;
  const tiny_epd_palette_entry_t *palette;
};
struct tiny_epd_driver_t {
  const char *name;
  int width, height, bits, planes, caps;
  size_t stateSize;
  int (*init)(tiny_epd_t *);
  int (*refresh)(tiny_epd_t *, int, const tiny_epd_rect_t *);
  int (*sleep)(tiny_epd_t *, int);
  const tiny_epd_surface_desc_t *surface;
};
static uint8_t pixels[720 * 480 / 2];
static unsigned busyMs, delayMs, waits;
static void *tiny_epd_driver_state(tiny_epd_t *d) { return d->state; }
static const void *tiny_epd_driver_state_const(const tiny_epd_t *d) { return d->state; }
static const uint8_t *tiny_epd_framebuffer_const(tiny_epd_t *) { return pixels; }
static size_t tiny_epd_framebuffer_size(tiny_epd_t *) { return sizeof pixels; }
static int tiny_epd_reset_panel(tiny_epd_t *, const tiny_epd_reset_sequence_t *r) {
  assert(r->count == 4);
  return TINY_EPD_OK;
}
static int tiny_epd_write_cmd(tiny_epd_t *, uint8_t cmd) { command(cmd); return 0; }
static int tiny_epd_write_data_byte(tiny_epd_t *, uint8_t b) { data(b); return 0; }
static int tiny_epd_write_data(tiny_epd_t *, const uint8_t *p, size_t n) {
  assert(bus.back().cmd == 0x10);
  auto &v = bus.back().data;
  v.insert(v.end(), p, p + n);
  return 0;
}
static void tiny_epd_delay_ms(tiny_epd_t *, unsigned ms) { delayMs += ms; }
static int tiny_epd_wait_busy(tiny_epd_t *, int idle, unsigned timeout) {
  assert(idle == 1 && timeout == 60000);
  if (!bus.empty() && bus.back().cmd == 0x12) {
    ++waits;
    if (busyMs > timeout) return MOCK_TIMEOUT;
  }
  return 0;
}
#include "tiny_epd_jd7601.c"

static void luat(bool fast, uint8_t drf, unsigned injected) {
  bus.clear();
  busyMs = injected;
  delayMs = waits = 0;
  tiny_epd_jd7601_state_t state{};
  const auto *driver = tiny_epd_driver_jd7601();
  tiny_epd_t dev{&state, driver};
  assert(driver->init(&dev) == 0);
  if (!fast && injected == 28748) dump("LuatOS init");
  assert(bus.at(findCmd(0xe6)).data.at(0) == 42);
  bus.clear();
  const unsigned before = delayMs;
  assert(tiny_epd_jd7601_set_fast(&dev, fast) == 0);
  assert(tiny_epd_jd7601_set_drf(&dev, drf) == 0);
  uint8_t temp = 0, slot = 0;
  assert(tiny_epd_jd7601_get_temp(&dev, &temp) == 0 && temp == (fast ? 48 : 42));
  assert(tiny_epd_jd7601_get_drf(&dev, &slot) == 0 && slot == drf);
  assert(bus.empty() && before == delayMs);  // software state only
  tiny_epd_rect_t rect;
  assert(driver->refresh(&dev, MOCK_PARTIAL, nullptr) == TINY_EPD_ERR_UNSUPPORTED_MODE);
  assert(driver->refresh(&dev, TINY_EPD_REFRESH_FULL, &rect) == TINY_EPD_ERR_UNSUPPORTED_MODE);
  assert(bus.empty());
  int rc = driver->refresh(&dev, TINY_EPD_REFRESH_FULL, nullptr);
  assert(waits == 1);
  if (injected > 60000) {
    assert(rc == MOCK_TIMEOUT && bus.back().cmd == 0x12);
    assert(findCmd(0x02) == bus.size());
    dump("LuatOS timeout");
    return;
  }
  assert(rc == 0 && driver->sleep(&dev, TINY_EPD_SLEEP_AUTO) == 0);
  const uint8_t cmds[] = {0xe0,0xe6,0xa5,0xe9,0x10,0x04,0x12,0x02,0x07};
  assert(bus.size() == sizeof cmds);
  for (size_t i = 0; i < bus.size(); ++i) assert(bus[i].cmd == cmds[i]);
  assert(bus[0].data.at(0) == 2 && bus[1].data.at(0) == temp);
  assert(bus[2].data.empty() && bus[3].data.at(0) == 1);
  assert(bus[4].data.size() == sizeof pixels && bus[6].data.at(0) == drf);
  assert(bus[7].data.at(0) == 0 && bus[8].data.at(0) == 0xa5);
  printf("Injected DRF BUSY %u ms, ", injected);
  dump("LuatOS");
}

// Waveshare port shim. Capture each byte using the actual DC and CS levels.
using UBYTE = uint8_t;
using UWORD = uint16_t;
enum { EPD_RST_PIN, EPD_DC_PIN, EPD_CS_PIN, EPD_BUSY_PIN };
static bool dc, cs;
static void DEV_Digital_Write(int pin, bool high) {
  if (pin == EPD_DC_PIN) dc = high;
  if (pin == EPD_CS_PIN) cs = high;
}
static int DEV_Digital_Read(int pin) { assert(pin == EPD_BUSY_PIN); return 1; }
static void DEV_Delay_ms(unsigned) {}
static void DEV_SPI_WriteByte(UBYTE b) { assert(!cs); if (dc) data(b); else command(b); }
#define Debug(...) ((void)0)
#include "epd/EPD_7in3e.cpp"

static void waveshare() {
  bus.clear();
  EPD_7IN3E_Init();
  dump("7in3e Init");
  assert(findCmd(0x61) != bus.size());
  bus.clear();
  static UBYTE whole[800 * 480 / 2];
  EPD_7IN3E_Display(whole);
  dump("7in3e full");
  const size_t bytes = bus.at(0).data.size();
  assert(bytes == sizeof whole && bus.at(0).cmd == 0x10);
  auto full = bus;
  bus.clear();
  const UBYTE patch[2] = {0x23, 0x56}; // 2 x 2, nonwhite
  EPD_7IN3E_DisplayPart(patch, 10, 20, 2, 2);
  dump("7in3e 2x2");
  assert(full.size() == bus.size());
  for (size_t i = 0; i < bus.size(); ++i) {
    assert(bus[i].cmd == full[i].cmd);
    if (i) assert(bus[i].data == full[i].data);
  }
  assert(bus.size() == 5 && bus[0].cmd == 0x10 && bus[0].data.size() == bytes);
  assert(bus[1].cmd == 4 && bus[2].cmd == 6 && bus[2].data.size() == 4);
  assert(bus[3].cmd == 0x12 && bus[3].data.at(0) == 0 && bus[4].cmd == 2);
  for (size_t n = 0; n < bytes; ++n) {
    UBYTE expected = n == 8005 ? 0x23 : n == 8405 ? 0x56 : 0x11;
    assert(bus[0].data[n] == expected);
  }
}
int main() {
  luat(false, 0, 28748);
  luat(true, 0, 28460);
  luat(true, 1, 28460); // synthetic argument, never issued to hardware
  luat(false, 0, 60001);
  waveshare();
  puts("PASS: cached settings, mode rejection, DRF, timeout, full and partial payloads");
}
