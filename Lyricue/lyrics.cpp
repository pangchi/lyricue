#include "lyrics.h"
#include "config.h"
#include "util.h"
#include "lrc_parse.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

namespace lyrics {

static const char* BASE = "https://lrclib.net/api";
static const char* UA   = "Lyricue/" APP_VERSION " (ESP32-S3 lyrics display)";
static WiFiClientSecure s_tls;

static void toLines(const std::vector<lrc::Line>& in, std::vector<LyricLine>& out) {
  out.clear();
  out.reserve(in.size());
  for (auto& l : in) out.push_back({l.ms, String(l.text.c_str())});
}

// GET url, stream-parse JSON into doc with filter. Returns HTTP code (<=0 on transport error).
static int getJson(const String& url, JsonDocument& filter, JsonDocument& doc, String& err) {
#if TLS_INSECURE
  s_tls.setInsecure();
#endif
  s_tls.setTimeout(10);
  HTTPClient http;
  if (!http.begin(s_tls, url)) { err = "lrclib: begin failed"; return -1; }
  http.useHTTP10(true);
  http.setTimeout(10000);
  http.setUserAgent(UA);
  int code = http.GET();
  if (code == 200) {
    DeserializationError je = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
    if (je) { err = String("lrclib JSON: ") + je.c_str(); code = -2; }
  } else if (code <= 0) {
    err = "lrclib: " + http.errorToString(code);
  }
  http.end();
  return code;
}

static bool fromRecord(JsonVariantConst rec, Result& r) {
  if (rec["instrumental"] | false) { r.kind = LyricsKind::Instrumental; r.lines.clear(); return true; }
  const char* synced = rec["syncedLyrics"] | (const char*)nullptr;
  if (synced && *synced) {
    auto v = lrc::parse(synced);
    if (!v.empty()) { toLines(v, r.lines); r.kind = LyricsKind::Synced; return true; }
  }
  const char* plain = rec["plainLyrics"] | (const char*)nullptr;
  if (plain && *plain) {
    auto v = lrc::parsePlain(plain);
    if (!v.empty()) { toLines(v, r.lines); r.kind = LyricsKind::Plain; return true; }
  }
  return false;
}

static void recordFilter(JsonVariant f) {
  f["syncedLyrics"] = true;
  f["plainLyrics"] = true;
  f["instrumental"] = true;
  f["duration"] = true;
}

static bool exactGet(const TrackInfo& t, const String& title, Result& r, String& err) {
  String url = String(BASE) + "/get?track_name=" + urlEncode(title) +
               "&artist_name=" + urlEncode(t.primaryArtist) +
               "&album_name=" + urlEncode(t.album) +
               "&duration=" + String((t.durationMs + 500) / 1000);
  JsonDocument filter;
  recordFilter(filter.to<JsonObject>());
  JsonDocument doc(psramAllocator());
  int code = getJson(url, filter, doc, err);
  if (code != 200) return false;   // 404 = not found
  return fromRecord(doc.as<JsonVariantConst>(), r);
}

static bool search(const TrackInfo& t, const String& title, Result& r, String& err) {
  String url = String(BASE) + "/search?track_name=" + urlEncode(title) +
               "&artist_name=" + urlEncode(t.primaryArtist);
  JsonDocument filter;
  recordFilter(filter[0].to<JsonObject>());
  JsonDocument doc(psramAllocator());
  int code = getJson(url, filter, doc, err);
  if (code != 200) return false;

  JsonArrayConst arr = doc.as<JsonArrayConst>();
  const float want = t.durationMs / 1000.0f;
  JsonVariantConst bestSynced, bestPlain;
  float bestSyncedDiff = 1e9f, bestPlainDiff = 1e9f;
  for (JsonVariantConst rec : arr) {
    float d = fabsf((rec["duration"] | 0.0f) - want);
    const char* s = rec["syncedLyrics"] | (const char*)nullptr;
    const char* p = rec["plainLyrics"] | (const char*)nullptr;
    if (s && *s && d < bestSyncedDiff) { bestSynced = rec; bestSyncedDiff = d; }
    if (p && *p && d < bestPlainDiff)  { bestPlain = rec;  bestPlainDiff = d; }
  }
  // Prefer synced lyrics within 5 s of the track length; else closest plain.
  if (!bestSynced.isNull() && bestSyncedDiff <= 5.0f && fromRecord(bestSynced, r)) return true;
  if (!bestPlain.isNull() && bestPlainDiff <= 5.0f) {
    JsonDocument tmp;   // force plain only
    tmp["plainLyrics"] = bestPlain["plainLyrics"];
    return fromRecord(tmp.as<JsonVariantConst>(), r);
  }
  return false;
}

Result fetch(const TrackInfo& t) {
  Result r;
  String err;
  String title = t.title;
  String cleaned = lrc::cleanTitle(std::string(t.title.c_str())).c_str();

  if (exactGet(t, title, r, err)) return r;
  if (cleaned != title && exactGet(t, cleaned, r, err)) return r;
  if (search(t, cleaned, r, err)) return r;

  r.kind = err.length() ? LyricsKind::Error : LyricsKind::NotFound;
  r.error = err;
  r.lines.clear();
  return r;
}

}  // namespace lyrics
