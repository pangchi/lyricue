// Lyricue PC simulator: shared settings and hooks
#pragma once
#include <stdint.h>
#include <string>

struct SimConfig {
  int  width = 480, height = 320, zoom = 1;
  bool demo = false;          // fake Spotify playback (no account needed)
  bool offline = false;       // demo + canned lyrics only (no network at all)
  bool headless = false;      // no window; write screenshots instead
  int  headlessSeconds = 20;
  int  shotEveryMs = 3000;
  int  startTrack = 0;        // demo: index of the first track
  int  startSeekMs = 0;       // demo: start position
  int  port = 8080;
  bool fresh = false;           // setup page: http://localhost:<port>/
  std::string dataDir;        // project data/ folder (lyrics.ttf)
  std::string shotDir = ".";
};
extern SimConfig g_sim;

// Demo playback controls (keyboard in the SDL window)
namespace demo {
void begin();
void next();
void prev();
void togglePause();
void toggleStop();
void seek(int deltaMs);
std::string describe();
// Returns true if the request was answered by the mock.
bool handle(const std::string& method, const std::string& url, int& code, std::string& body);
}

// Simulated panel
namespace simdisp {
const uint16_t* framebuffer();
uint8_t brightness();
bool takeDirty();
bool saveBmp(const std::string& path);
}

// Firmware entry points (Lyricue.ino)
void setup();
void loop();
