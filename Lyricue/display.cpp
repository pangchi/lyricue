// Panel drivers (LovyanGFX) + LVGL 9 glue.
// To support another board, add a class like the ones below.
#include "display.h"
#include "config.h"
#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <esp_heap_caps.h>

// ===========================================================================
#if defined(BOARD_GENERIC_ST7796_SPI)
// 3.5" 480x320 ST7796 over SPI. Used in landscape (rotation 1).
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 _panel;
  lgfx::Bus_SPI      _bus;
  lgfx::Light_PWM    _light;
 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = TFT_SPI_FREQ;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = TFT_PIN_SCLK;
      cfg.pin_mosi = TFT_PIN_MOSI;
      cfg.pin_miso = TFT_PIN_MISO;
      cfg.pin_dc = TFT_PIN_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = TFT_PIN_CS;
      cfg.pin_rst = TFT_PIN_RST;
      cfg.pin_busy = -1;
      cfg.panel_width = 320;
      cfg.panel_height = 480;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = false;
      cfg.invert = false;      // flip if colours look inverted
      cfg.rgb_order = false;   // flip if red/blue are swapped
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    if (TFT_PIN_BL >= 0) {
      auto cfg = _light.config();
      cfg.pin_bl = TFT_PIN_BL;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};
static const int  ROTATION = 1;
static const bool DRAW_BUF_IN_PSRAM = false;   // internal DMA-capable RAM is faster for SPI
static const int  DRAW_BUF_LINES = 40;

// ===========================================================================
#elif defined(BOARD_WOKWI_ILI9341)
// 2.4" 320x240 ILI9341 over SPI, as wired in diagram.json for the Wokwi simulator.
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel;
  lgfx::Bus_SPI       _bus;
 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = TFT_PIN_SCLK;
      cfg.pin_mosi = TFT_PIN_MOSI;
      cfg.pin_miso = TFT_PIN_MISO;
      cfg.pin_dc = TFT_PIN_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = TFT_PIN_CS;
      cfg.pin_rst = TFT_PIN_RST;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.readable = false;
      cfg.invert = false;
      cfg.rgb_order = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    setPanel(&_panel);   // Wokwi's LED pin is tied to 3V3, no backlight control
  }
};
static const int  ROTATION = 1;
static const bool DRAW_BUF_IN_PSRAM = false;
static const int  DRAW_BUF_LINES = 40;

// ===========================================================================
#elif defined(BOARD_SUNTON_8048S043)
// Sunton ESP32-8048S043 (4.3" 800x480, 16-bit RGB). Pin map / timings are the
// commonly published ones for this board — check against your board's docs.
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
class LGFX : public lgfx::LGFX_Device {
  lgfx::Bus_RGB   _bus;
  lgfx::Panel_RGB _panel;
  lgfx::Light_PWM _light;
 public:
  LGFX() {
    {
      auto cfg = _panel.config();
      cfg.memory_width = 800;
      cfg.memory_height = 480;
      cfg.panel_width = 800;
      cfg.panel_height = 480;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      _panel.config(cfg);
    }
    {
      auto cfg = _panel.config_detail();
      cfg.use_psram = 1;
      _panel.config_detail(cfg);
    }
    {
      auto cfg = _bus.config();
      cfg.panel = &_panel;
      cfg.pin_d0  = GPIO_NUM_8;   // B0
      cfg.pin_d1  = GPIO_NUM_3;   // B1
      cfg.pin_d2  = GPIO_NUM_46;  // B2
      cfg.pin_d3  = GPIO_NUM_9;   // B3
      cfg.pin_d4  = GPIO_NUM_1;   // B4
      cfg.pin_d5  = GPIO_NUM_5;   // G0
      cfg.pin_d6  = GPIO_NUM_6;   // G1
      cfg.pin_d7  = GPIO_NUM_7;   // G2
      cfg.pin_d8  = GPIO_NUM_15;  // G3
      cfg.pin_d9  = GPIO_NUM_16;  // G4
      cfg.pin_d10 = GPIO_NUM_4;   // G5
      cfg.pin_d11 = GPIO_NUM_45;  // R0
      cfg.pin_d12 = GPIO_NUM_48;  // R1
      cfg.pin_d13 = GPIO_NUM_47;  // R2
      cfg.pin_d14 = GPIO_NUM_21;  // R3
      cfg.pin_d15 = GPIO_NUM_14;  // R4
      cfg.pin_henable = GPIO_NUM_40;
      cfg.pin_vsync   = GPIO_NUM_41;
      cfg.pin_hsync   = GPIO_NUM_39;
      cfg.pin_pclk    = GPIO_NUM_42;
      cfg.freq_write  = 14000000;
      cfg.hsync_polarity    = 0;
      cfg.hsync_front_porch = 8;
      cfg.hsync_pulse_width = 4;
      cfg.hsync_back_porch  = 43;
      cfg.vsync_polarity    = 0;
      cfg.vsync_front_porch = 8;
      cfg.vsync_pulse_width = 4;
      cfg.vsync_back_porch  = 12;
      cfg.pclk_active_neg   = 1;
      cfg.de_idle_high      = 0;
      cfg.pclk_idle_high    = 0;
      _bus.config(cfg);
    }
    _panel.setBus(&_bus);
    {
      auto cfg = _light.config();
      cfg.pin_bl = GPIO_NUM_2;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};
static const int  ROTATION = 0;
static const bool DRAW_BUF_IN_PSRAM = true;    // panel framebuffer is in PSRAM anyway
static const int  DRAW_BUF_LINES = 60;

#else
#error "Select a display board in config.h"
#endif
// ===========================================================================

static LGFX tft;

static uint32_t tickCb() { return millis(); }

static void flushCb(lv_display_t* disp, const lv_area_t* area, uint8_t* px) {
  const int32_t w = lv_area_get_width(area);
  const int32_t h = lv_area_get_height(area);
  tft.startWrite();
  tft.pushImage(area->x1, area->y1, w, h, (lgfx::rgb565_t*)px);
  tft.endWrite();
  lv_display_flush_ready(disp);
}

static void* allocDrawBuf(size_t bytes) {
  uint32_t caps = DRAW_BUF_IN_PSRAM ? (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
                                    : (MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  void* p = heap_caps_aligned_alloc(32, bytes, caps);
  if (!p) p = heap_caps_aligned_alloc(32, bytes, MALLOC_CAP_8BIT);  // last resort
  return p;
}

namespace display {

void begin() {
  tft.init();
  tft.setRotation(ROTATION);
  tft.setBrightness(BRIGHTNESS_ACTIVE);
  tft.fillScreen(TFT_BLACK);

  lv_init();
  lv_tick_set_cb(tickCb);

  const int w = tft.width(), h = tft.height();
  lv_display_t* disp = lv_display_create(w, h);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, flushCb);

  const size_t bufBytes = (size_t)w * DRAW_BUF_LINES * 2;
  void* b1 = allocDrawBuf(bufBytes);
  void* b2 = allocDrawBuf(bufBytes);
  lv_display_set_buffers(disp, b1, b2, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
}

void setBrightness(uint8_t b) { tft.setBrightness(b); }
int  width()  { return tft.width(); }
int  height() { return tft.height(); }

}  // namespace display
