#pragma once
#include <lvgl.h>

namespace display {
void begin();                    // init panel + LVGL display driver
void setBrightness(uint8_t b);
int  width();
int  height();
}
