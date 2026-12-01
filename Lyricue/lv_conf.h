/**
 * LVGL 9.2 configuration for Lyricue.
 * Only non-default settings are listed; everything else uses LVGL defaults.
 *
 * PlatformIO: picked up automatically (see build_flags).
 * Arduino IDE: copy this file to your Arduino "libraries" folder, next to
 *              the "lvgl" folder (e.g. ~/Arduino/libraries/lv_conf.h).
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

#define LV_COLOR_DEPTH 16

/* Use the C library allocator: on ESP32-S3 with PSRAM, large allocations
 * (glyph caches, etc.) go to PSRAM automatically. */
#define LV_USE_STDLIB_MALLOC   LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING   LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF  LV_STDLIB_CLIB

#define LV_USE_OS          LV_OS_NONE
#define LV_DEF_REFR_PERIOD 20
#define LV_DPI_DEF         130

#define LV_USE_LOG 0

/* Built-in fonts (Latin + LVGL symbols); used for the footer and as fallback */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_DEFAULT &lv_font_montserrat_16

/* TTF renderer for the CJK-capable lyrics font loaded from LittleFS */
#define LV_USE_TINY_TTF          1
#define LV_TINY_TTF_FILE_SUPPORT 0
#define LV_TINY_TTF_CACHE_GLYPH_CNT 512

#define LV_USE_FLEX 1
#define LV_LABEL_LONG_TXT_HINT 1

#define LV_BUILD_EXAMPLES 0

#endif /* LV_CONF_H */
