// Pure C++ LRC / title helpers (no Arduino dependencies) so they can be
// unit-tested on a PC: see test/test_lrc.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>

namespace lrc {

struct Line {
  uint32_t    ms;
  std::string text;
};

// Parse "[mm:ss.xx]" at p. On success returns chars consumed, sets ms.
inline int parseTimestamp(const char* p, size_t n, uint32_t& ms) {
  if (n < 6 || p[0] != '[') return 0;
  size_t i = 1;
  uint32_t mm = 0, ss = 0, frac = 0, fracDigits = 0;
  if (!(p[i] >= '0' && p[i] <= '9')) return 0;
  while (i < n && p[i] >= '0' && p[i] <= '9') mm = mm * 10 + (p[i++] - '0');
  if (i >= n || p[i] != ':') return 0;
  i++;
  if (i >= n || !(p[i] >= '0' && p[i] <= '9')) return 0;
  while (i < n && p[i] >= '0' && p[i] <= '9') ss = ss * 10 + (p[i++] - '0');
  if (i < n && (p[i] == '.' || p[i] == ':')) {
    i++;
    while (i < n && p[i] >= '0' && p[i] <= '9') {
      if (fracDigits < 3) { frac = frac * 10 + (p[i] - '0'); fracDigits++; }
      i++;
    }
  }
  if (i >= n || p[i] != ']') return 0;
  while (fracDigits < 3) { frac *= 10; fracDigits++; }
  ms = mm * 60000u + ss * 1000u + frac;
  return (int)(i + 1);
}

inline std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r");
  return s.substr(a, b - a + 1);
}

// Parse a synced-lyrics LRC block. Handles multiple timestamps per line
// ("[00:12.00][01:30.00]text") and skips metadata tags ([ar:...]).
// Empty text lines (instrumental breaks) are kept with emptyMarker.
inline std::vector<Line> parse(const char* src, const char* emptyMarker = "\xE2\x80\xA2 \xE2\x80\xA2 \xE2\x80\xA2") {
  std::vector<Line> out;
  if (!src) return out;
  const char* p = src;
  while (*p) {
    const char* eol = strchr(p, '\n');
    size_t len = eol ? (size_t)(eol - p) : strlen(p);
    std::vector<uint32_t> stamps;
    size_t i = 0;
    while (i < len) {
      uint32_t ms;
      int used = parseTimestamp(p + i, len - i, ms);
      if (!used) break;
      stamps.push_back(ms);
      i += used;
    }
    if (!stamps.empty()) {
      std::string text = trim(std::string(p + i, len - i));
      if (text.empty()) text = emptyMarker;
      for (uint32_t ms : stamps) out.push_back({ms, text});
    }
    if (!eol) break;
    p = eol + 1;
  }
  std::stable_sort(out.begin(), out.end(), [](const Line& a, const Line& b) { return a.ms < b.ms; });
  // collapse consecutive duplicate "break" markers
  std::vector<Line> dedup;
  for (auto& l : out) {
    if (!dedup.empty() && l.text == emptyMarker && dedup.back().text == emptyMarker) continue;
    dedup.push_back(l);
  }
  return dedup;
}

// Plain (unsynced) lyrics -> lines, ms = 0. Blank lines are dropped.
inline std::vector<Line> parsePlain(const char* src) {
  std::vector<Line> out;
  if (!src) return out;
  const char* p = src;
  while (*p) {
    const char* eol = strchr(p, '\n');
    size_t len = eol ? (size_t)(eol - p) : strlen(p);
    std::string t = trim(std::string(p, len));
    if (!t.empty()) out.push_back({0, t});
    if (!eol) break;
    p = eol + 1;
  }
  return out;
}

// Index of the line active at time `ms` (last line with start <= ms), or -1.
inline int activeIndex(const std::vector<Line>& lines, uint32_t ms) {
  auto it = std::upper_bound(lines.begin(), lines.end(), ms,
                             [](uint32_t v, const Line& l) { return v < l.ms; });
  return (int)(it - lines.begin()) - 1;
}

// Strip Spotify-style suffixes that break lyric lookups:
//   "Song - Remastered 2011" -> "Song"
//   "Song (feat. X)"         -> "Song"
//   "Song (with X)"          -> "Song"
inline std::string cleanTitle(const std::string& title) {
  std::string t = title;
  size_t dash = t.find(" - ");
  if (dash != std::string::npos && dash > 0) t = t.substr(0, dash);
  const char* tags[] = {" (feat.", " (Feat.", " (ft.", " (with ", " [feat.", " (From "};
  for (const char* tag : tags) {
    size_t k = t.find(tag);
    if (k != std::string::npos && k > 0) t = t.substr(0, k);
  }
  return trim(t);
}

}  // namespace lrc
