// Shared state between the network task (core 0) and the UI loop (core 1).
#pragma once
#include <Arduino.h>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

struct LyricLine {
  uint32_t ms;     // start time (synced) or 0 (plain)
  String   text;
};

enum class AppStatus : uint8_t {
  Booting,
  ConnectingWiFi,
  SetupAP,     // no usable Wi-Fi: own access point + captive setup page
  NeedsApp,    // Spotify client ID/secret not set
  NeedsLogin,
  Idle,        // nothing playing
  Playing,
  Paused,
  Error,
};

struct TrackInfo {
  String   key;          // Spotify id, or title|artist for local files
  String   title;
  String   artists;      // "A, B"
  String   primaryArtist;
  String   album;
  uint32_t durationMs = 0;
};

enum class LyricsKind : uint8_t { None, Loading, Synced, Plain, Instrumental, NotFound, Error };

struct SharedState {
  // status
  AppStatus status = AppStatus::Booting;
  String    statusText;
  String    ip;

  // playback
  TrackInfo track;
  uint32_t  trackVersion = 0;      // bumped on track change
  bool      isPlaying = false;
  uint32_t  progressMs = 0;        // as reported by Spotify
  uint32_t  progressAt = 0;        // millis() when progressMs was read
  uint32_t  lastActiveAt = 0;      // millis() when something was last playing

  // lyrics
  LyricsKind             lyricsKind = LyricsKind::None;
  std::vector<LyricLine> lines;
  String                 lyricsTrackKey;
  uint32_t               lyricsVersion = 0;   // bumped when lines/kind change

  // setup portal <-> network task
  String authState;          // OAuth "state" for CSRF check
  String pendingCode;        // set by portal, consumed by network task
  bool   logoutRequested = false;
  String authMessage;        // last auth result shown on portal + screen
  bool   loggedIn = false;

  // network / setup
  bool   netUp = false;        // STA connected or AP running (portal may start)
  bool   apActive = false;
  String apSsid, apPass, apIp;
  String staSsid;

  // device actions requested by portal/button/serial, run by the UI loop
  bool   rebootRequested = false;
  bool   resetRequested = false;
  int    resetCountdown = 0;   // >0 while BOOT button is held
  String notice;               // full-screen notice (e.g. "Erasing...")
};

extern SharedState       g_state;
extern SemaphoreHandle_t g_stateMutex;

struct StateLock {
  StateLock()  { xSemaphoreTake(g_stateMutex, portMAX_DELAY); }
  ~StateLock() { xSemaphoreGive(g_stateMutex); }
};
