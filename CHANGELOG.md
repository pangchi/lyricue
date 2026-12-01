# Changelog

All notable changes to this project are documented here.

## [0.3.3] - 2026-12-01

### Added
- **VS Code + Arduino CLI workflow:**
  - `tools/acli.py`, with the commands `setup`, `build`, `upload`, `uploadfs`, `all`, `monitor`, `erase`, `ports` and `compiledb`.
  - It pins Arduino-ESP32 2.0.17 and the library versions, sets the N16R8 board options, raises the app size limit to match `partitions.csv`, and adds the `lv_conf.h` include path.
  - LittleFS font upload via the core's bundled `mklittlefs` and `esptool`.
  - Serial port auto-detection, `--board`, `--usb-cdc` and `--dry-run`.
- `.vscode/tasks.json` (all helper commands; Build is the default build task), `c_cpp_properties.json` (IntelliSense from `compile_commands.json`), `extensions.json` and `settings.json`.

### Changed
- `.gitignore` keeps the shared `.vscode/` files and ignores `build/`.

## [0.3.2] - 2026-12-01

### Added
- Bundled CJK font `data/lyrics.ttf` (3.8 MB): a subset of Noto Sans CJK SC Regular covering Latin, GB2312 + Big5 Chinese and Japanese kana. It works out of the box on the device (via `uploadfs`), in the PC simulator and in the Wokwi merged image.
- `data/OFL.txt`: the SIL Open Font License 1.1 with the Noto CJK copyright notice.

### Changed
- `tools/make_font.py` keeps the font's copyright and licence records, as the OFL requires.
- `.gitignore` no longer excludes `data/*.ttf`.

## [0.3.1] - 2026-12-01

### Changed
- Credential defaults moved out of `config.h` into **`Lyricue/secrets.h`**, which is git-ignored. Copy the committed template `secrets.example.h` to create it. `config.h` now holds only build settings and is safe to commit.
- `secrets.h` is optional (`__has_include`). Any value it doesn't define defaults to empty, so a build without it relies on browser setup.
- `tools/get_token.py` now tells you to paste the token into `secrets.h`.

## [0.3.0] - 2026-12-01

### Added
- **Browser setup for everything.** Credentials no longer need to be in the firmware.
  - **Setup Wi-Fi network:** with no saved networks, or after 45 s unable to connect, the device starts `Lyricue-XXXX` (WPA2, random 8-digit password shown on screen) with a captive portal, so the setup page opens automatically on most phones. It turns off 90 s after the device joins Wi-Fi.
  - **Wi-Fi networks:** scan list, add/remove up to 4 saved networks, applied immediately.
  - **Spotify app:** client ID/secret entered on the page. The secret is write-only. Changing the ID signs out.
  - **Setup page password:** optional HTTP Basic auth (user `admin`).
  - **Device:** reboot, and "Erase everything" (type `ERASE`).
- **Factory reset** that erases Wi-Fi, Spotify app, sign-in token and page password, and makes a new setup password. Three ways to trigger it: the setup page, holding the BOOT button for 10 s (on-screen countdown, release to cancel), or the serial command `factory-reset`. Serial also has `status` and `reboot`.
- `settings` module: credentials in NVS, guarded for use from both cores.
- New screens: "Set up Wi-Fi" (network name and password), "Set up Spotify", reset countdown, notices.
- Simulator: setup mode with simulated Wi-Fi join and scan, BOOT button on the **B** key, serial commands from the terminal, restart by relaunching, Basic auth, `--fresh` for demo state.
- `docs/setup_screens.png` and `docs/setup_page.png`.

### Changed
- `config.h` credentials are now optional **defaults**, applied once when they change (e.g. new flash) and not re-applied after a factory reset. All default to empty.
- `SPOTIFY_REFRESH_TOKEN` is applied through the same defaults mechanism.
- `WiFi.persistent(false)`: the Wi-Fi driver no longer keeps its own copy of credentials.

### Fixed
- Track title and artist stayed blank after returning from any full-screen message until the next song.
- "Signed out." no longer shows when nothing was signed in.
- Simulator shim: `String + int` now appends a number, as on Arduino, and the web server socket no longer leaks across restarts.

## [0.2.0] - 2026-12-01

### Added
- **PC simulator** (`sim/`, CMake + SDL2 + libcurl). It compiles the firmware's `Lyricue.ino`, UI, Spotify, LRCLIB and setup-page code unchanged against Arduino/ESP32 shims:
  - Window mode with keyboard controls, plus a headless screenshot mode for CI.
  - Screen presets for ST7796, Sunton and Wokwi.
  - `--demo` fake Spotify playback with 7 tracks covering every lyrics state, and `--offline` canned lyrics.
  - Setup page on `localhost:8080` and simulated backlight dimming.
- **Wokwi support:** `BOARD_WOKWI_ILI9341` display (320×240), `[env:wokwi]` PlatformIO target with the `Wokwi-GUEST` network, `diagram.json` (ESP32-S3 with 16 MB flash and 8 MB octal PSRAM, plus ILI9341), `wokwi.toml`, and `tools/wokwi_merge.py` to include the LittleFS font.
- `tools/get_token.py`: one-time Spotify sign-in on a PC that prints a refresh token, using only the Python standard library.
- `SPOTIFY_REFRESH_TOKEN` in `config.h` to pre-seed the token when NVS is empty.
- Small-screen tier (240 px tall) for fonts and spacing, and Montserrat 14 enabled.
- Footer now shows "Instrumental" and "No lyrics found".

### Changed
- The board choice in `config.h` can now be overridden with `-D` (used by the Wokwi env).
- `platformio.ini` sets `default_envs = esp32s3`.

## [0.1.1] - 2026-12-01

### Changed
- Renamed the project from TeslaLyrics to **Lyricue**: the sketch folder, `.ino` file, web page title, serial banner and LRCLIB User-Agent.
- Removed Tesla/car-specific wording. The idle screen now says "Start Spotify on any device", and the docs describe use with any Spotify device.

## [0.1.0] - 2026-11-30

### Added
- ESP32-S3 Arduino firmware showing time-synced lyrics for the track playing on the user's Spotify account.
- Spotify Web API polling of `currently-playing` (3 s while playing, 10 s idle), with access-token refresh, 429 `Retry-After` handling and a refresh token stored in NVS.
- One-time sign-in through a setup web page (`http://lyrics.local/`), using the loopback redirect URI with copy and paste, plus an OAuth `state` check and sign-out.
- LRCLIB lyrics lookup: exact match, then a cleaned title, then a fuzzy search by closest duration. Synced lyrics are preferred, with plain lyrics as a fallback.
- LRC parser supporting multiple timestamps per line, metadata tags and instrumental-break markers, with host unit tests.
- LVGL 9.2 UI: title/artist header, 4-line lyric window with a fade-in current line, progress bar, status footer, message screens and backlight dimming when idle.
- CJK text through LVGL Tiny TTF, with the font loaded from LittleFS into PSRAM; `tools/make_font.py` subsetter (GB2312 + Big5 by default, Hangul optional).
- Display configs for a generic 480×320 ST7796 SPI module and the Sunton ESP32-8048S043 4.3" RGB panel (LovyanGFX).
- Network task on core 0 and UI on core 1, sharing state behind a mutex.
- PlatformIO config, 16 MB partition table, README and screen previews.
