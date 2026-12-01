// ============================================================================
//  Lyricue — optional credential defaults
//
//  1. Copy this file to secrets.h (same folder). secrets.h is git-ignored.
//  2. Fill in only what you want pre-loaded; delete or leave "" the rest.
//
//  You normally DON'T need this: the device's browser setup page handles
//  Wi-Fi and Spotify. It's useful for Wokwi (can't reach the setup page),
//  the PC simulator, or flashing several devices.
//
//  Values are copied into the device once, when they change (i.e. when you
//  flash new values). After that the device's own settings win, and a
//  factory reset does NOT bring these back.
// ============================================================================
#pragma once

// Wi-Fi (up to 4). #1 is listed first on the device.
#define WIFI_SSID_1   ""
#define WIFI_PASS_1   ""
#define WIFI_SSID_2   ""
#define WIFI_PASS_2   ""
#define WIFI_SSID_3   ""
#define WIFI_PASS_3   ""
#define WIFI_SSID_4   ""
#define WIFI_PASS_4   ""

// Spotify app from developer.spotify.com/dashboard
// (Redirect URI there: http://127.0.0.1:8888/callback)
#define SPOTIFY_CLIENT_ID      ""
#define SPOTIFY_CLIENT_SECRET  ""

// Optional refresh token from:  python tools/get_token.py
// Skips the browser sign-in.
#define SPOTIFY_REFRESH_TOKEN  ""
