// ============================================================================
//  Lyricue — build configuration (safe to commit: no credentials here)
//
//  Wi-Fi and Spotify details are entered in the browser setup page. Optional
//  credential defaults live in secrets.h (git-ignored): copy
//  secrets.example.h to secrets.h and fill it in. See README.
// ============================================================================
#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Anything secrets.h doesn't define is empty (= set up in the browser).
#ifndef WIFI_SSID_1
#define WIFI_SSID_1 ""
#endif
#ifndef WIFI_PASS_1
#define WIFI_PASS_1 ""
#endif
#ifndef WIFI_SSID_2
#define WIFI_SSID_2 ""
#endif
#ifndef WIFI_PASS_2
#define WIFI_PASS_2 ""
#endif
#ifndef WIFI_SSID_3
#define WIFI_SSID_3 ""
#endif
#ifndef WIFI_PASS_3
#define WIFI_PASS_3 ""
#endif
#ifndef WIFI_SSID_4
#define WIFI_SSID_4 ""
#endif
#ifndef WIFI_PASS_4
#define WIFI_PASS_4 ""
#endif
#ifndef SPOTIFY_CLIENT_ID
#define SPOTIFY_CLIENT_ID ""
#endif
#ifndef SPOTIFY_CLIENT_SECRET
#define SPOTIFY_CLIENT_SECRET ""
#endif
#ifndef SPOTIFY_REFRESH_TOKEN
#define SPOTIFY_REFRESH_TOKEN ""
#endif

// The Spotify app (developer.spotify.com/dashboard) must list this exact
// Redirect URI. Not a secret.
#define SPOTIFY_REDIRECT_URI "http://127.0.0.1:8888/callback"

// ---------------------------------------------------------------------------
// Setup access point + reset
// ---------------------------------------------------------------------------
#define AP_SSID_PREFIX     "Lyricue-"   // + last 4 hex digits of the MAC
#define AP_FALLBACK_MS      45000       // start the setup AP after this long without Wi-Fi
#define AP_KEEP_AFTER_MS    90000       // keep the AP up this long after Wi-Fi connects
#define RESET_BUTTON_PIN    0           // BOOT button; -1 to disable
#define RESET_HOLD_MS       10000       // hold this long to erase all credentials

// ---------------------------------------------------------------------------
// Display board — pick exactly one (pins/timings live in display.cpp)
//   BOARD_GENERIC_ST7796_SPI  : any ESP32-S3 + 3.5" 480x320 ST7796 SPI module
//   BOARD_SUNTON_8048S043     : Sunton ESP32-8048S043 4.3" 800x480 RGB panel
//   BOARD_WOKWI_ILI9341       : 2.4" 320x240 ILI9341 (Wokwi simulator; set by
//                               the [env:wokwi] PlatformIO target)
// A board passed with -D on the command line overrides this default.
// ---------------------------------------------------------------------------
#if !defined(BOARD_GENERIC_ST7796_SPI) && !defined(BOARD_SUNTON_8048S043) && !defined(BOARD_WOKWI_ILI9341)
#define BOARD_GENERIC_ST7796_SPI
// #define BOARD_SUNTON_8048S043
#endif

// SPI pins for BOARD_GENERIC_ST7796_SPI and BOARD_WOKWI_ILI9341
// (Wokwi's diagram.json uses these same pins)
#define TFT_PIN_SCLK  12
#define TFT_PIN_MOSI  11
#define TFT_PIN_MISO  -1    // not needed (display is write-only here)
#define TFT_PIN_DC     9
#define TFT_PIN_CS    10
#define TFT_PIN_RST   14
#define TFT_PIN_BL    13    // backlight, -1 if tied to 3.3V
#define TFT_SPI_FREQ  40000000

// ---------------------------------------------------------------------------
// Behaviour
// ---------------------------------------------------------------------------
#define POLL_MS_PLAYING      3000    // Spotify poll interval while playing
#define POLL_MS_IDLE        10000    // ...while paused / nothing playing
#define LYRICS_OFFSET_MS      250    // +ve shows lines earlier (compensates latency)
#define IDLE_DIM_AFTER_MS  300000    // dim backlight after 5 min of nothing playing (0 = never)
#define BRIGHTNESS_ACTIVE     255
#define BRIGHTNESS_DIM         20
#define MDNS_HOSTNAME   "lyrics"     // setup page at http://lyrics.local/

// CJK-capable font in LittleFS (see tools/make_font.py). If missing,
// falls back to built-in Latin-only fonts.
#define LYRICS_FONT_PATH "/lyrics.ttf"

// TLS: the ESP32 does not verify server certificates by default
// (setInsecure). Fine for a hobby device on your own hotspot; see README.
#define TLS_INSECURE 1

#define APP_VERSION "0.3.3"
