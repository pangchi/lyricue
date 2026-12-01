// Lyricue PC simulator: runs the real firmware (Lyricue.ino, ui, spotify,
// lyrics, portal) against PC shims, showing the screen in an SDL window.
#include "sim.h"
#include <Arduino.h>
#include <curl/curl.h>
#include <string>
#include <cstdlib>
#include <cstdio>
#include <atomic>

#ifdef SIM_HAVE_SDL
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif

SimConfig g_sim;
extern char** g_simArgv;
extern std::atomic<bool> g_simBootPressed;

// Demo mode starts already set up (fake Wi-Fi + Spotify app + token) unless the
// demo prefs file exists - so a factory reset in demo really shows setup mode.
static void seedDemoPrefs(bool fresh) {
  const char* f = "lyricue_sim_prefs_demo.txt";
  if (fresh) std::remove(f);
  if (FILE* e = fopen(f, "r")) { fclose(e); return; }
  if (FILE* o = fopen(f, "w")) {
    fputs("lyricue.nwifi=1\nlyricue.ssid0=Demo Wi-Fi\nlyricue.pass0=demopass123\n"
          "lyricue.cid=demo-client-id\nlyricue.csec=demo-client-secret\n"
          "spotify.refresh=demo-refresh-token\n", o);
    fclose(o);
  }
}

static void usage() {
  puts(
      "Lyricue simulator\n"
      "  --board st7796|sunton|wokwi   screen preset: 480x320 (default) | 800x480 | 320x240\n"
      "  --size WxH                    custom screen size\n"
      "  --zoom N                      window scale (default 1, 2 for small screens)\n"
      "  --demo                        fake Spotify playback, no account needed\n"
      "  --offline                     demo with canned lyrics only (no network)\n"
      "  --track N  --at SECONDS       demo: start at track N (0-6), at a position\n"
      "  --port N                      setup page port (default 8080)\n"
      "  --fresh                       demo: start from the pre-set-up state again\n"
      "  --data DIR                    folder with lyrics.ttf (default: project data/)\n"
      "  --headless [SECONDS]          no window: run, saving screenshots (default 20 s)\n"
      "  --shots DIR  --every MS       where/how often headless screenshots are saved\n"
      "\n"
      "Keys: Space pause/resume  N/P next/prev  Left/Right seek 10 s  X stop/start\n"
      "      (playback keys need --demo)   B hold = BOOT button   S screenshot   Esc quit\n"
      "Terminal: type  status | reboot | factory-reset  (same as the serial monitor)\n"
      "Note: like the device, the display catches up on the next Spotify poll (~3 s).");
}

static bool parseArgs(int argc, char** argv) {
  bool zoomSet = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--board") {
      std::string b = next();
      if (b == "st7796") { g_sim.width = 480; g_sim.height = 320; }
      else if (b == "sunton") { g_sim.width = 800; g_sim.height = 480; }
      else if (b == "wokwi" || b == "ili9341") { g_sim.width = 320; g_sim.height = 240; }
      else { printf("unknown board %s\n", b.c_str()); return false; }
    } else if (a == "--size") {
      if (sscanf(next().c_str(), "%dx%d", &g_sim.width, &g_sim.height) != 2) return false;
    } else if (a == "--zoom") { g_sim.zoom = atoi(next().c_str()); zoomSet = true; }
    else if (a == "--demo") g_sim.demo = true;
    else if (a == "--offline") { g_sim.demo = true; g_sim.offline = true; }
    else if (a == "--track") g_sim.startTrack = atoi(next().c_str());
    else if (a == "--at") g_sim.startSeekMs = atoi(next().c_str()) * 1000;
    else if (a == "--fresh") g_sim.fresh = true;
    else if (a == "--port") g_sim.port = atoi(next().c_str());
    else if (a == "--data") g_sim.dataDir = next();
    else if (a == "--headless") {
      g_sim.headless = true;
      if (i + 1 < argc && argv[i + 1][0] != '-') g_sim.headlessSeconds = atoi(argv[++i]);
    } else if (a == "--shots") g_sim.shotDir = next();
    else if (a == "--every") g_sim.shotEveryMs = atoi(next().c_str());
    else if (a == "-h" || a == "--help") { usage(); exit(0); }
    else { printf("unknown option %s\n\n", a.c_str()); usage(); return false; }
  }
  if (!zoomSet) g_sim.zoom = g_sim.height <= 240 ? 2 : 1;
  if (g_sim.zoom < 1) g_sim.zoom = 1;
  if (g_sim.dataDir.empty()) g_sim.dataDir = SIM_DEFAULT_DATA_DIR;
  return true;
}

static int runHeadless() {
  uint32_t end = millis() + g_sim.headlessSeconds * 1000u;
  uint32_t nextShot = millis() + 1500;
  int n = 0;
  while ((int32_t)(millis() - end) < 0) {
    loop();
    if ((int32_t)(millis() - nextShot) >= 0) {
      char name[64];
      snprintf(name, sizeof name, "/shot_%02d.bmp", n++);
      std::string path = g_sim.shotDir + name;
      simdisp::saveBmp(path);
      printf("[sim] saved %s%s\n", path.c_str(), g_sim.demo ? ("  (" + demo::describe() + ")").c_str() : "");
      nextShot += g_sim.shotEveryMs;
    }
  }
  return 0;
}

#ifdef SIM_HAVE_SDL
static int runWindow() {
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO) != 0) { printf("SDL_Init: %s\n", SDL_GetError()); return 1; }
  std::string title = "Lyricue simulator " + std::to_string(g_sim.width) + "x" + std::to_string(g_sim.height) +
                      (g_sim.demo ? (g_sim.offline ? "  [offline demo]" : "  [demo]") : "");
  SDL_Window* win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                     g_sim.width * g_sim.zoom, g_sim.height * g_sim.zoom, 0);
  SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                       g_sim.width, g_sim.height);
  int shots = 0;
  bool running = true;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) running = false;
      if (e.type == SDL_KEYUP && e.key.keysym.sym == SDLK_b) g_simBootPressed = false;
      if (e.type != SDL_KEYDOWN || e.key.repeat) continue;
      switch (e.key.keysym.sym) {
        case SDLK_ESCAPE: running = false; break;
        case SDLK_b: g_simBootPressed = true; break;
        case SDLK_s: {
          std::string p = g_sim.shotDir + "/screenshot_" + std::to_string(shots++) + ".bmp";
          simdisp::saveBmp(p);
          printf("[sim] saved %s\n", p.c_str());
          break;
        }
        default: break;
      }
      if (!g_sim.demo) continue;
      switch (e.key.keysym.sym) {
        case SDLK_SPACE: demo::togglePause(); break;
        case SDLK_n: demo::next(); break;
        case SDLK_p: demo::prev(); break;
        case SDLK_RIGHT: demo::seek(10000); break;
        case SDLK_LEFT: demo::seek(-10000); break;
        case SDLK_x: demo::toggleStop(); break;
        default: break;
      }
    }
    loop();
    if (simdisp::takeDirty()) {
      SDL_UpdateTexture(tex, nullptr, simdisp::framebuffer(), g_sim.width * 2);
      uint8_t b = simdisp::brightness();
      SDL_SetTextureColorMod(tex, b, b, b);   // simulate backlight dimming
      SDL_RenderClear(ren);
      SDL_RenderCopy(ren, tex, nullptr, nullptr);
      SDL_RenderPresent(ren);
    }
  }
  SDL_Quit();
  return 0;
}
#endif

int main(int argc, char** argv) {
  if (!parseArgs(argc, argv)) return 2;
  g_simArgv = argv;
  for (int i = 1; i < argc; i++)   // a restart must not re-seed the demo state
    if (std::string(argv[i]) == "--fresh") argv[i] = (char*)"--demo";
  if (g_sim.demo) seedDemoPrefs(g_sim.fresh);
  curl_global_init(CURL_GLOBAL_DEFAULT);
  if (g_sim.demo) demo::begin();
  setup();   // firmware setup(): display, UI, Spotify, portal, network task

  int rc;
#ifdef SIM_HAVE_SDL
  rc = g_sim.headless ? runHeadless() : runWindow();
#else
  if (!g_sim.headless) puts("[sim] built without SDL2: running headless");
  rc = runHeadless();
#endif
  fflush(stdout);
  std::_Exit(rc);   // network thread may be mid-request; don't wait for it
}
