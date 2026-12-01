// Host-side tests for the LRC parser. Build & run:
//   g++ -std=c++17 -I../Lyricue test_lrc.cpp -o test_lrc && ./test_lrc
#include "lrc_parse.h"
#include <cassert>
#include <cstdio>

int main() {
  const char* src =
      "[ar:Someone]\n"
      "[ti:Song]\n"
      "[00:01.50] First line\r\n"
      "[00:05.00][01:10.25]Chorus 副歌\n"
      "[00:03.123]Second\n"
      "[00:08.00]\n"
      "[00:09.00]   \n"
      "[00:10.5]Tenth\n"
      "not a lyric line\n"
      "[1:02]Short stamp";
  auto lines = lrc::parse(src);
  for (auto& l : lines) printf("%6u  %s\n", l.ms, l.text.c_str());

  assert(lines.size() == 7);
  assert(lines[0].ms == 1500 && lines[0].text == "First line");
  assert(lines[1].ms == 3123 && lines[1].text == "Second");
  assert(lines[2].ms == 5000 && lines[2].text == "Chorus 副歌");
  assert(lines[3].ms == 8000);                 // break marker (dup at 9.00 collapsed)
  assert(lines[4].ms == 10500 && lines[4].text == "Tenth");
  assert(lines[5].ms == 62000 && lines[5].text == "Short stamp");
  assert(lines[6].ms == 70250 && lines[6].text == "Chorus 副歌");

  assert(lrc::activeIndex(lines, 0) == -1);
  assert(lrc::activeIndex(lines, 1500) == 0);
  assert(lrc::activeIndex(lines, 4999) == 1);
  assert(lrc::activeIndex(lines, 999999) == 6);

  assert(lrc::cleanTitle("Go Your Own Way - 2004 Remaster") == "Go Your Own Way");
  assert(lrc::cleanTitle("Stay (with Justin Bieber)") == "Stay");
  assert(lrc::cleanTitle("Song (feat. X) - Live") == "Song");
  assert(lrc::cleanTitle("- weird") == "- weird");

  auto plain = lrc::parsePlain("a\n\n b \r\nc");
  assert(plain.size() == 3 && plain[1].text == "b");

  assert(lrc::parse(nullptr).empty());
  assert(lrc::parse("").empty());
  puts("All LRC tests passed");
  return 0;
}
