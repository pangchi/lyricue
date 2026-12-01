#pragma once
#include <Arduino.h>
#include <vector>
#include "state.h"

namespace lyrics {

struct Result {
  LyricsKind             kind = LyricsKind::NotFound;
  std::vector<LyricLine> lines;
  String                 error;
};

// Look up lyrics on LRCLIB: exact match first, then a fuzzy search.
Result fetch(const TrackInfo& t);

}  // namespace lyrics
