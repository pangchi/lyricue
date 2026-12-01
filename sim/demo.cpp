// Lyricue PC simulator: fake Spotify playback + canned LRCLIB answers.
//
// Demo tracks below are fictional, with original lyrics written for testing.
// The two "online" tracks are real songs: only their metadata is here, and
// their lyrics are fetched live from LRCLIB (skipped with --offline).
#include "sim.h"
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

namespace demo {

struct Track {
  const char* id;
  const char* title;
  const char* artist;
  const char* album;
  uint32_t    durationMs;
  const char* synced;        // LRC, or nullptr
  const char* plain;         // plain lyrics, or nullptr
  bool        instrumental;
  bool        online;        // real song: lyrics come from LRCLIB
};

static const Track TRACKS[] = {
  {"demo1", "Paper Lanterns", "The Night Shift Club", "Late Trains", 72000,
   "[00:04.00]Paper lanterns drifting over the bay\n"
   "[00:09.50]Every one a wish we never say\n"
   "[00:15.00]Hold the string a little longer now\n"
   "[00:20.50]Let the night decide where they come down\n"
   "[00:26.00]\n"
   "[00:30.00]Oh, light it up, light it up\n"
   "[00:35.00]We were brighter than we thought\n"
   "[00:40.50]Oh, let it go, let it go\n"
   "[00:46.00]Watch the harbour turning gold\n"
   "[00:52.00]Paper lanterns, we were paper lanterns\n"
   "[00:58.00]Burning soft and never burning out\n"
   "[01:05.00]\n",
   nullptr, false, false},
  {"demo2", "月光小路", "海风乐队", "夜航", 66000,
   "[00:03.00]月光铺满回家的小路\n"
   "[00:08.50]晚风轻轻吹过老树\n"
   "[00:14.00]你说慢一点 不要急\n"
   "[00:19.50]星星会等我们走到底\n"
   "[00:25.00]\n"
   "[00:28.00]走吧 走吧 沿着光\n"
   "[00:33.50]把今天的烦恼都放下\n"
   "[00:39.00]走吧 走吧 别回头\n"
   "[00:44.50]明天还有新的温柔\n"
   "[00:50.00]月光小路 一步一步\n"
   "[00:56.00]陪你走到天亮的路口\n",
   nullptr, false, false},
  {"demo3", "Sketchbook", "Paper Moths", "Margins", 50000, nullptr,
   "Pencil lines on a rainy afternoon\n"
   "Drawing doors to a bigger room\n"
   "Every page a place to start again\n"
   "Every smudge a story, every story a friend\n",
   false, false},
  {"demo4", "Interlude No. 3", "Quiet Rooms", "Rooms", 30000, nullptr, nullptr, true, false},
  {"demo5", "Unreleased Demo", "Nobody Yet", "Tapes", 35000, nullptr, nullptr, false, false},
  {"real1", "Never Gonna Give You Up", "Rick Astley", "Whenever You Need Somebody", 213573,
   nullptr, nullptr, false, true},
  {"real2", "晴天", "周杰倫", "葉惠美", 269000, nullptr, nullptr, false, true},
};
static const int N = sizeof(TRACKS) / sizeof(TRACKS[0]);

static std::mutex s_m;
static int      s_idx = 0;
static int64_t  s_startedAt = 0;   // clock ms when position 0 was
static bool     s_paused = false;
static int64_t  s_pausedPos = 0;
static bool     s_stopped = false;

static int64_t nowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static bool usable(int i) { return !(g_sim.offline && TRACKS[i].online); }

static void startTrack(int i) {
  s_idx = i;
  s_startedAt = nowMs();
  s_pausedPos = 0;
  printf("[demo] now playing: %s - %s\n", TRACKS[i].artist, TRACKS[i].title);
}

static void step(int dir) {
  int i = s_idx;
  for (int k = 0; k < N; k++) {
    i = (i + dir + N) % N;
    if (usable(i)) break;
  }
  startTrack(i);
}

static int64_t position() {   // advances to the next track at the end
  if (s_paused) return s_pausedPos;
  int64_t pos = nowMs() - s_startedAt;
  while (pos >= (int64_t)TRACKS[s_idx].durationMs) {
    s_startedAt += TRACKS[s_idx].durationMs;
    step(+1);
    pos = nowMs() - s_startedAt;
  }
  return pos;
}

void begin() {
  std::lock_guard<std::mutex> l(s_m);
  int i = (g_sim.startTrack >= 0 && g_sim.startTrack < N) ? g_sim.startTrack : 0;
  if (!usable(i)) i = 0;
  startTrack(i);
  s_startedAt -= g_sim.startSeekMs;
}
void next() { std::lock_guard<std::mutex> l(s_m); bool p = s_paused; s_paused = false; step(+1); if (p) { s_paused = true; s_pausedPos = 0; } }
void prev() { std::lock_guard<std::mutex> l(s_m); bool p = s_paused; s_paused = false; step(-1); if (p) { s_paused = true; s_pausedPos = 0; } }
void togglePause() {
  std::lock_guard<std::mutex> l(s_m);
  if (s_paused) { s_startedAt = nowMs() - s_pausedPos; s_paused = false; }
  else { s_pausedPos = position(); s_paused = true; }
  printf("[demo] %s\n", s_paused ? "paused" : "playing");
}
void toggleStop() {
  std::lock_guard<std::mutex> l(s_m);
  s_stopped = !s_stopped;
  printf("[demo] %s\n", s_stopped ? "nothing playing" : "playback back on");
}
void seek(int delta) {
  std::lock_guard<std::mutex> l(s_m);
  int64_t p = position() + delta;
  if (p < 0) p = 0;
  if (p >= (int64_t)TRACKS[s_idx].durationMs) p = TRACKS[s_idx].durationMs - 500;
  if (s_paused) s_pausedPos = p;
  else s_startedAt = nowMs() - p;
  printf("[demo] seek to %lld s\n", (long long)(p / 1000));
}
std::string describe() {
  std::lock_guard<std::mutex> l(s_m);
  return std::string(TRACKS[s_idx].artist) + " - " + TRACKS[s_idx].title;
}

// ---- helpers ----
static std::string jsonStr(const char* s) {
  std::string o = "\"";
  for (const char* p = s; p && *p; p++) {
    switch (*p) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': break;
      default: o += *p;
    }
  }
  return o + "\"";
}

static int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static std::string param(const std::string& url, const std::string& name) {
  size_t q = url.find('?');
  if (q == std::string::npos) return "";
  std::string qs = url.substr(q + 1);
  std::string key = name + "=";
  size_t pos = 0;
  while (pos < qs.size()) {
    size_t amp = qs.find('&', pos);
    if (amp == std::string::npos) amp = qs.size();
    std::string part = qs.substr(pos, amp - pos);
    if (part.compare(0, key.size(), key) == 0) {
      std::string v = part.substr(key.size()), o;
      for (size_t i = 0; i < v.size(); i++) {
        if (v[i] == '+') o += ' ';
        else if (v[i] == '%' && i + 2 < v.size() && hexv(v[i + 1]) >= 0) { o += (char)(hexv(v[i + 1]) * 16 + hexv(v[i + 2])); i += 2; }
        else o += v[i];
      }
      return o;
    }
    pos = amp + 1;
  }
  return "";
}

static std::string record(const Track& t) {
  std::string r = "{\"id\":1,\"trackName\":" + jsonStr(t.title) + ",\"artistName\":" + jsonStr(t.artist) +
                  ",\"albumName\":" + jsonStr(t.album) + ",\"duration\":" + std::to_string(t.durationMs / 1000) +
                  ",\"instrumental\":" + (t.instrumental ? "true" : "false") +
                  ",\"plainLyrics\":" + (t.plain ? jsonStr(t.plain) : "null") +
                  ",\"syncedLyrics\":" + (t.synced ? jsonStr(t.synced) : "null") + "}";
  return r;
}

static const Track* findCanned(const std::string& title) {
  for (auto& t : TRACKS)
    if (!t.online && title == t.title) return &t;
  return nullptr;
}

bool handle(const std::string& method, const std::string& url, int& code, std::string& body) {
  // ---- Spotify accounts ----
  if (url.find("accounts.spotify.com/api/token") != std::string::npos) {
    code = 200;
    body = "{\"access_token\":\"demo-access-token\",\"token_type\":\"Bearer\",\"expires_in\":3600}";
    return true;
  }
  // ---- Spotify currently-playing ----
  if (url.find("api.spotify.com/v1/me/player/currently-playing") != std::string::npos) {
    std::lock_guard<std::mutex> l(s_m);
    if (s_stopped) { code = 204; body.clear(); return true; }
    int64_t pos = position();
    const Track& t = TRACKS[s_idx];
    code = 200;
    body = std::string("{\"timestamp\":0,\"progress_ms\":") + std::to_string(pos) +
           ",\"is_playing\":" + (s_paused ? "false" : "true") +
           ",\"currently_playing_type\":\"track\",\"item\":{\"id\":" + jsonStr(t.id) +
           ",\"name\":" + jsonStr(t.title) + ",\"duration_ms\":" + std::to_string(t.durationMs) +
           ",\"album\":{\"name\":" + jsonStr(t.album) + "},\"artists\":[{\"name\":" + jsonStr(t.artist) + "}]}}";
    return true;
  }
  // ---- LRCLIB ----
  if (url.find("lrclib.net/api/") != std::string::npos) {
    std::string title = param(url, "track_name");
    const Track* t = findCanned(title);
    bool isSearch = url.find("/api/search") != std::string::npos;
    if (!t) {
      if (!g_sim.offline) return false;          // real song: go to the real LRCLIB
      code = isSearch ? 200 : 404;
      body = isSearch ? "[]" : "{\"code\":404,\"name\":\"TrackNotFound\"}";
      return true;
    }
    bool has = t->synced || t->plain || t->instrumental;
    if (isSearch) { code = 200; body = has ? "[" + record(*t) + "]" : "[]"; }
    else if (has) { code = 200; body = record(*t); }
    else { code = 404; body = "{\"code\":404,\"name\":\"TrackNotFound\"}"; }
    return true;
  }
  (void)method;
  return false;
}

}  // namespace demo
