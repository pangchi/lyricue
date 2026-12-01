// Lyricue PC simulator: replaces display.cpp. LVGL renders into an RGB565
// framebuffer that sim_main.cpp shows in an SDL window (or saves as BMP).
#include "../Lyricue/display.h"
#include "sim.h"
#include <Arduino.h>
#include <atomic>
#include <vector>

static std::vector<uint16_t> s_fb;
static std::atomic<bool>     s_dirty{true};
static uint8_t               s_brightness = 255;
static uint16_t*             s_buf = nullptr;

static uint32_t tickCb() { return (uint32_t)millis(); }

static void flushCb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint16_t* p = (const uint16_t*)px;
  const int W = g_sim.width;
  for (int y = a->y1; y <= a->y2; y++) {
    memcpy(&s_fb[y * W + a->x1], p, (a->x2 - a->x1 + 1) * 2);
    p += a->x2 - a->x1 + 1;
  }
  s_dirty = true;
  lv_display_flush_ready(d);
}

namespace display {
void begin() {
  s_fb.assign((size_t)g_sim.width * g_sim.height, 0);
  lv_init();
  lv_tick_set_cb(tickCb);
  lv_display_t* disp = lv_display_create(g_sim.width, g_sim.height);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, flushCb);
  const uint32_t bytes = (uint32_t)g_sim.width * 60 * 2;
  s_buf = (uint16_t*)malloc(bytes);
  lv_display_set_buffers(disp, s_buf, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
}
void setBrightness(uint8_t b) {
  if (b != s_brightness) printf("[display] backlight %u\n", (unsigned)b);
  s_brightness = b;
  s_dirty = true;
}
int width() { return g_sim.width; }
int height() { return g_sim.height; }
}  // namespace display

namespace simdisp {
const uint16_t* framebuffer() { return s_fb.data(); }
uint8_t brightness() { return s_brightness; }
bool takeDirty() { return s_dirty.exchange(false); }

bool saveBmp(const std::string& path) {
  const int W = g_sim.width, H = g_sim.height;
  const int row = (W * 3 + 3) & ~3;
  const uint32_t size = 54 + row * H;
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  uint8_t h[54] = {'B', 'M'};
  auto put32 = [&](int o, uint32_t v) { h[o] = v; h[o + 1] = v >> 8; h[o + 2] = v >> 16; h[o + 3] = v >> 24; };
  put32(2, size); put32(10, 54); put32(14, 40); put32(18, W); put32(22, H);
  h[26] = 1; h[28] = 24; put32(34, row * H);
  fwrite(h, 1, 54, f);
  std::vector<uint8_t> line(row, 0);
  for (int y = H - 1; y >= 0; y--) {
    for (int x = 0; x < W; x++) {
      uint16_t c = s_fb[y * W + x];
      uint32_t r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
      r = r * s_brightness / 255; g = g * s_brightness / 255; b = b * s_brightness / 255;
      line[x * 3] = (uint8_t)b; line[x * 3 + 1] = (uint8_t)g; line[x * 3 + 2] = (uint8_t)r;
    }
    fwrite(line.data(), 1, row, f);
  }
  fclose(f);
  return true;
}
}  // namespace simdisp
