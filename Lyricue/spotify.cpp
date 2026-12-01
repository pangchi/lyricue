#include "spotify.h"
#include "config.h"
#include "util.h"
#include "settings.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <base64.h>

namespace spotify {

static const char* TOKEN_URL   = "https://accounts.spotify.com/api/token";
static const char* PLAYING_URL = "https://api.spotify.com/v1/me/player/currently-playing";
static const char* SCOPES      = "user-read-currently-playing user-read-playback-state";

static String   s_refreshToken;
static String   s_accessToken;
static uint32_t s_accessExpiresAt = 0;   // millis()
static WiFiClientSecure s_tls;

static void prepTls() {
#if TLS_INSECURE
  s_tls.setInsecure();
#endif
  s_tls.setTimeout(10);  // seconds
}

void begin() {
  prepTls();
  Preferences p;
  p.begin("spotify", true);
  s_refreshToken = p.getString("refresh", "");
  p.end();
}

bool hasRefreshToken() { return s_refreshToken.length() > 0; }

static void saveRefreshToken(const String& t) {
  s_refreshToken = t;
  Preferences p;
  p.begin("spotify", false);
  p.putString("refresh", t);
  p.end();
}

void clearTokens() {
  s_accessToken = "";
  s_accessExpiresAt = 0;
  saveRefreshToken("");
}

String authorizeUrl(const String& state) {
  String u = "https://accounts.spotify.com/authorize?response_type=code";
  u += "&client_id=" + urlEncode(settings::clientId());
  u += "&scope=" + urlEncode(SCOPES);
  u += "&redirect_uri=" + urlEncode(SPOTIFY_REDIRECT_URI);
  u += "&state=" + urlEncode(state);
  return u;
}

// POST to the token endpoint. Returns HTTP code; fills access/refresh/expires.
static int tokenRequest(const String& body, String& err) {
  HTTPClient http;
  if (!http.begin(s_tls, TOKEN_URL)) { err = "token: begin failed"; return -1; }
  http.useHTTP10(true);
  http.setTimeout(10000);
  String basic = base64::encode(settings::clientId() + ":" + settings::clientSecret());
  http.addHeader("Authorization", "Basic " + basic);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int code = http.POST(body);
  if (code <= 0) {
    err = "token: " + http.errorToString(code);
    http.end();
    return code;
  }
  JsonDocument doc(psramAllocator());
  DeserializationError je = deserializeJson(doc, http.getStream());
  http.end();
  if (je) { err = String("token: bad JSON (") + je.c_str() + ")"; return code; }

  if (code != 200) {
    err = String("token: HTTP ") + code + " " + (doc["error"].is<const char*>() ? doc["error"].as<const char*>() : "")
          + " " + (doc["error_description"] | "");
    return code;
  }
  s_accessToken = doc["access_token"] | "";
  uint32_t expiresIn = doc["expires_in"] | 3600;
  s_accessExpiresAt = millis() + (expiresIn > 120 ? expiresIn - 60 : expiresIn) * 1000UL;
  const char* newRefresh = doc["refresh_token"] | (const char*)nullptr;
  if (newRefresh && *newRefresh) saveRefreshToken(newRefresh);   // Spotify may rotate it
  return code;
}

bool exchangeCode(const String& code, String& err) {
  String body = "grant_type=authorization_code&code=" + urlEncode(code) +
                "&redirect_uri=" + urlEncode(SPOTIFY_REDIRECT_URI);
  int rc = tokenRequest(body, err);
  if (rc == 200 && hasRefreshToken()) return true;
  if (rc == 200) err = "token: no refresh_token returned";
  return false;
}

bool ensureAccessToken(String& err, bool& revoked) {
  revoked = false;
  if (s_accessToken.length() && timeBefore(millis(), s_accessExpiresAt)) return true;
  if (!hasRefreshToken()) { err = "not logged in"; revoked = true; return false; }
  String body = "grant_type=refresh_token&refresh_token=" + urlEncode(s_refreshToken);
  int rc = tokenRequest(body, err);
  if (rc == 200 && s_accessToken.length()) return true;
  if (rc == 400 || rc == 401) {   // invalid_grant: token revoked/expired
    clearTokens();
    revoked = true;
  }
  return false;
}

PollResult poll(Playback& out, String& err) {
  HTTPClient http;
  if (!http.begin(s_tls, PLAYING_URL)) { err = "poll: begin failed"; return PollResult::Error; }
  http.useHTTP10(true);   // avoid chunked encoding so we can stream-parse
  http.setTimeout(8000);
  http.addHeader("Authorization", "Bearer " + s_accessToken);
  const char* hdrs[] = {"Retry-After"};
  http.collectHeaders(hdrs, 1);

  int code = http.GET();
  out.readAt = millis();

  if (code == 204) { http.end(); return PollResult::NothingPlaying; }
  if (code == 401) { http.end(); s_accessToken = ""; return PollResult::AuthExpired; }
  if (code == 429) {
    uint32_t ra = http.header("Retry-After").toInt();
    out.retryAfterMs = (ra ? ra : 5) * 1000UL;
    http.end();
    return PollResult::RateLimited;
  }
  if (code != 200) {
    err = code > 0 ? String("Spotify HTTP ") + code : "Spotify: " + http.errorToString(code);
    http.end();
    return PollResult::Error;
  }

  JsonDocument filter;
  filter["is_playing"] = true;
  filter["progress_ms"] = true;
  filter["currently_playing_type"] = true;
  filter["item"]["id"] = true;
  filter["item"]["name"] = true;
  filter["item"]["duration_ms"] = true;
  filter["item"]["album"]["name"] = true;
  filter["item"]["artists"][0]["name"] = true;   // [0] = applies to all elements

  JsonDocument doc(psramAllocator());
  DeserializationError je = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (je) { err = String("Spotify JSON: ") + je.c_str(); return PollResult::Error; }

  const char* type = doc["currently_playing_type"] | "";
  JsonVariant item = doc["item"];
  if (strcmp(type, "track") != 0 || item.isNull()) return PollResult::NotATrack;

  TrackInfo& t = out.track;
  t.title = item["name"] | "";
  t.album = item["album"]["name"] | "";
  t.durationMs = item["duration_ms"] | 0;
  t.artists = "";
  t.primaryArtist = "";
  for (JsonVariant a : item["artists"].as<JsonArray>()) {
    const char* n = a["name"] | "";
    if (!*n) continue;
    if (t.artists.length()) t.artists += ", ";
    else t.primaryArtist = n;
    t.artists += n;
  }
  const char* id = item["id"] | (const char*)nullptr;
  t.key = (id && *id) ? String(id) : t.title + "|" + t.primaryArtist;   // local files have no id

  out.isPlaying = doc["is_playing"] | false;
  out.progressMs = doc["progress_ms"] | 0;
  return PollResult::Playing;
}

}  // namespace spotify
