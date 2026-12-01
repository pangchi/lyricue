// ============================================================================
//  Lyricue — synced Spotify lyrics on an ESP32-S3 + LVGL display.
//
//  Core 0: network task (Wi-Fi, Spotify polling, LRCLIB lookups)
//  Core 1: Arduino loop (LVGL rendering + setup web page)
//
//  Settings: config.h     Docs: README.md
// ============================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <ESPmDNS.h>
#include <lvgl.h>

#include "config.h"
#include "state.h"
#include "util.h"
#include "display.h"
#include "ui.h"
#include "portal.h"
#include "spotify.h"
#include "lyrics.h"
#include "settings.h"

SharedState       g_state;
SemaphoreHandle_t g_stateMutex;

static void setStatus(AppStatus s, const String& text = "") {
  StateLock l;
  g_state.status = s;
  g_state.statusText = text;
}

static void clearTrackLocked() {   // caller holds the lock
  if (g_state.track.key.isEmpty()) return;
  g_state.track = TrackInfo();
  g_state.trackVersion++;
  g_state.isPlaying = false;
}

static void loadLyrics(const TrackInfo& t) {
  Serial.printf("[lyrics] %s - %s\n", t.primaryArtist.c_str(), t.title.c_str());
  lyrics::Result r = lyrics::fetch(t);
  Serial.printf("[lyrics] kind=%d lines=%u %s\n", (int)r.kind, (unsigned)r.lines.size(), r.error.c_str());
  StateLock l;
  if (g_state.track.key != t.key) return;   // track changed meanwhile
  g_state.lines = std::move(r.lines);
  g_state.lyricsKind = r.kind;
  g_state.lyricsTrackKey = t.key;
  g_state.lyricsVersion++;
}

// ---- Wi-Fi ------------------------------------------------------------------
static WiFiMulti* s_multi = nullptr;
static int        s_netCount = 0;

static void rebuildNetworks() {
  delete s_multi;                       // WiFiMulti can't remove entries; start over
  s_multi = new WiFiMulti();
  auto nets = settings::wifi();
  for (auto& n : nets) s_multi->addAP(n.ssid.c_str(), n.pass.c_str());
  s_netCount = (int)nets.size();
#ifdef WOKWI_SIM
  s_multi->addAP("Wokwi-GUEST", "");   // Wokwi's simulated open network
  s_netCount++;
#endif
  Serial.printf("[wifi] %d network(s) configured\n", s_netCount);
}

static String apSsid() {
  String mac = WiFi.macAddress();   // "AA:BB:CC:DD:EE:FF"
  mac.replace(":", "");
  return String(AP_SSID_PREFIX) + (mac.length() >= 4 ? mac.substring(mac.length() - 4) : String("0000"));
}

static void startAP() {
  bool already;
  { StateLock l; already = g_state.apActive; }
  if (already) return;
  String ss = apSsid(), pw = settings::apPassword();
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(ss.c_str(), pw.c_str());
  Serial.printf("[wifi] setup AP \"%s\" (password %s) at http://%s/\n", ss.c_str(), pw.c_str(),
                WiFi.softAPIP().toString().c_str());
  StateLock l;
  g_state.apActive = true;
  g_state.apSsid = ss;
  g_state.apPass = pw;
  g_state.apIp = WiFi.softAPIP().toString();
  g_state.netUp = true;
}

static void stopAP() {
  bool active;
  { StateLock l; active = g_state.apActive; }
  if (!active) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  Serial.println("[wifi] setup AP off");
  StateLock l;
  g_state.apActive = false;
}

static void netTask(void*) {
  bool mdnsUp = false;
  uint32_t nextPoll = 0;
  uint32_t seenVersion = 0;
  uint32_t offlineSince = millis();
  uint32_t lastTry = 0;
  uint32_t apStopAt = 0;
  bool tryNow = true;

  for (;;) {
    // ---- Wi-Fi ----
    uint32_t ver = settings::version();
    if (ver != seenVersion) {   // networks added/removed in the setup page
      seenVersion = ver;
      rebuildNetworks();
      tryNow = true;
    }

    if (WiFi.status() != WL_CONNECTED) {
      bool ap;
      { StateLock l; ap = g_state.apActive; g_state.staSsid = ""; g_state.ip = ""; }
      if (s_netCount == 0) {                       // nothing to join: setup mode
        startAP();
        setStatus(AppStatus::SetupAP);
        vTaskDelay(pdMS_TO_TICKS(300));
        continue;
      }
      // While the AP is up, retry less often: scans make the AP hop channels.
      if (ap && !tryNow && millis() - lastTry < 30000) { vTaskDelay(pdMS_TO_TICKS(200)); continue; }
      setStatus(ap ? AppStatus::SetupAP : AppStatus::ConnectingWiFi);
      tryNow = false;
      lastTry = millis();
      if (s_multi->run(8000) != WL_CONNECTED) {
        if (!ap && millis() - offlineSince > AP_FALLBACK_MS) startAP();
        vTaskDelay(pdMS_TO_TICKS(500));
        continue;
      }
      Serial.printf("[wifi] connected to %s  %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      {
        StateLock l;
        g_state.ip = WiFi.localIP().toString();
        g_state.staSsid = WiFi.SSID();
        g_state.netUp = true;
      }
      if (!mdnsUp && MDNS.begin(MDNS_HOSTNAME)) { MDNS.addService("http", "tcp", 80); mdnsUp = true; }
      if (ap) apStopAt = millis() + AP_KEEP_AFTER_MS;   // let the phone see the result first
      nextPoll = millis();
    }
    offlineSince = millis();
    if (apStopAt && (int32_t)(millis() - apStopAt) >= 0) { stopAP(); apStopAt = 0; }

    // ---- requests from the setup page ----
    String code;
    bool logout;
    {
      StateLock l;
      code = g_state.pendingCode;
      logout = g_state.logoutRequested;
      g_state.logoutRequested = false;
    }
    if (logout) {
      bool had = spotify::hasRefreshToken();
      spotify::clearTokens();
      StateLock l;
      g_state.authMessage = had ? "Signed out." : "";
      clearTrackLocked();
    }
    if (code.length()) {
      String err;
      bool ok = spotify::exchangeCode(code, err);
      Serial.printf("[auth] exchange %s %s\n", ok ? "ok" : "FAILED", err.c_str());
      StateLock l;
      g_state.pendingCode = "";
      g_state.authMessage = ok ? "Signed in to Spotify." : err;
      nextPoll = millis();
    }

    if (!settings::hasSpotifyApp()) {
      {
        StateLock l;
        g_state.loggedIn = false;
        g_state.status = AppStatus::NeedsApp;
        clearTrackLocked();
      }
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }

    if (!spotify::hasRefreshToken()) {
      {
        StateLock l;
        g_state.loggedIn = false;
        g_state.status = AppStatus::NeedsLogin;
        clearTrackLocked();
      }
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }
    { StateLock l; g_state.loggedIn = true; }

    if (timeBefore(millis(), nextPoll)) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }

    // ---- Spotify ----
    String err;
    bool revoked = false;
    if (!spotify::ensureAccessToken(err, revoked)) {
      Serial.printf("[auth] refresh failed: %s\n", err.c_str());
      if (revoked) {
        StateLock l;
        g_state.authMessage = "Spotify sign-in expired - please sign in again.";
      } else {
        setStatus(AppStatus::Error, err);
      }
      nextPoll = millis() + 10000;
      continue;
    }

    spotify::Playback pb;
    spotify::PollResult r = spotify::poll(pb, err);
    uint32_t interval = POLL_MS_IDLE;

    switch (r) {
      case spotify::PollResult::Playing: {
        bool changed;
        {
          StateLock l;
          changed = g_state.track.key != pb.track.key;
          if (changed) {
            g_state.track = pb.track;
            g_state.trackVersion++;
            g_state.lines.clear();
            g_state.lyricsKind = LyricsKind::Loading;
            g_state.lyricsTrackKey = pb.track.key;
            g_state.lyricsVersion++;
          }
          g_state.isPlaying = pb.isPlaying;
          g_state.progressMs = pb.progressMs;
          g_state.progressAt = pb.readAt;
          g_state.status = pb.isPlaying ? AppStatus::Playing : AppStatus::Paused;
          g_state.statusText = "";
          if (pb.isPlaying) g_state.lastActiveAt = millis();
        }
        if (changed) loadLyrics(pb.track);
        interval = pb.isPlaying ? POLL_MS_PLAYING : POLL_MS_IDLE;
        break;
      }
      case spotify::PollResult::NothingPlaying:
      case spotify::PollResult::NotATrack: {
        StateLock l;
        g_state.status = AppStatus::Idle;
        g_state.statusText = "";
        clearTrackLocked();
        break;
      }
      case spotify::PollResult::AuthExpired:
        interval = 0;            // refresh token on next pass
        break;
      case spotify::PollResult::RateLimited:
        Serial.printf("[spotify] rate limited, retry in %u ms\n", (unsigned)pb.retryAfterMs);
        interval = pb.retryAfterMs;
        break;
      case spotify::PollResult::Error:
        Serial.printf("[spotify] %s\n", err.c_str());
        setStatus(AppStatus::Error, err);
        interval = 5000;
        break;
    }
    nextPoll = millis() + interval;
  }
}

// ---- reboot / factory reset (run on the UI core) ----------------------------
static void showNotice(const String& msg, uint32_t ms) {
  { StateLock l; g_state.notice = msg; }
  uint32_t end = millis() + ms;
  while ((int32_t)(millis() - end) < 0) { lv_timer_handler(); delay(10); }
}

static void factoryReset(const char* why) {
  Serial.printf("[reset] factory reset (%s)\n", why);
  settings::factoryReset();
  spotify::clearTokens();
  WiFi.disconnect(true, true);   // also drop anything the Wi-Fi driver cached
  showNotice("All credentials erased\nRestarting...", 2000);
  ESP.restart();
}

static void checkResetButton() {
#if RESET_BUTTON_PIN >= 0
  static uint32_t downSince = 0;
  if (digitalRead(RESET_BUTTON_PIN) == LOW) {
    if (!downSince) downSince = millis();
    uint32_t held = millis() - downSince;
    int left = (int)((RESET_HOLD_MS - held + 999) / 1000);
    if (held >= 1500) { StateLock l; g_state.resetCountdown = left > 0 ? left : 0; }
    if (held >= RESET_HOLD_MS) factoryReset("BOOT button held");
  } else if (downSince) {
    downSince = 0;
    StateLock l;
    g_state.resetCountdown = 0;
  }
#endif
}

static void checkSerial() {
  static String line;
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c != '\n' && c != '\r') { if (line.length() < 64) line += c; continue; }
    line.trim();
    if (line == "factory-reset") factoryReset("serial command");
    else if (line == "reboot") { Serial.println("[serial] rebooting"); ESP.restart(); }
    else if (line == "status") {
      StateLock l;
      Serial.printf("[status] wifi=%s ip=%s ap=%s spotify=%s\n", g_state.staSsid.c_str(), g_state.ip.c_str(),
                    g_state.apActive ? g_state.apSsid.c_str() : "off", g_state.loggedIn ? "signed in" : "no");
    } else if (line.length()) Serial.println("[serial] commands: status, reboot, factory-reset");
    line = "";
  }
}

static void handleRequests() {
  bool reboot, reset;
  {
    StateLock l;
    reboot = g_state.rebootRequested;
    reset = g_state.resetRequested;
    g_state.rebootRequested = g_state.resetRequested = false;
  }
  if (reset) factoryReset("setup page");
  if (reboot) { showNotice("Restarting...", 800); ESP.restart(); }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nLyricue v" APP_VERSION);
  Serial.printf("PSRAM: %u KB free\n", (unsigned)(ESP.getFreePsram() / 1024));

  g_stateMutex = xSemaphoreCreateMutex();
  g_state.lastActiveAt = millis();

#if RESET_BUTTON_PIN >= 0
  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
#endif
  settings::begin();

  WiFi.persistent(false);   // credentials live in our own settings, not the driver's
  WiFi.setHostname(MDNS_HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);   // lower latency for polling

  display::begin();
  ui::begin();
  spotify::begin();
  portal::begin();

  xTaskCreatePinnedToCore(netTask, "net", 16384, nullptr, 1, nullptr, 0);
}

void loop() {
  portal::loop();
  checkResetButton();
  checkSerial();
  handleRequests();
  lv_timer_handler();
  delay(5);
}
