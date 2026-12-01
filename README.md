# Lyricue

Time-synced lyrics for whatever Spotify is playing on any device signed in to your account (phone, desktop, smart speaker, car or TV), shown on an ESP32-S3 + LVGL display.

The board never talks to the playing device. It asks the Spotify Web API what your account is playing and where in the track it is, fetches synced lyrics from [LRCLIB](https://lrclib.net), and counts time forward locally so the highlighted line moves smoothly between polls.

![480x320 preview](docs/preview_480x320.png)

## How it works

| Core | Job |
|---|---|
| 0 (network task) | Wi-Fi (`WiFiMulti`), Spotify token refresh, polls `/me/player/currently-playing` every 3 s (10 s when idle), LRCLIB lookup on track change |
| 1 (Arduino loop) | LVGL rendering (50 ms refresh), setup web page on port 80 |

Lyrics lookup order: LRCLIB `/api/get` (exact title, artist, album and duration) → the same with a cleaned title (`- Remastered`, `(feat. …)` removed) → `/api/search`, choosing the closest duration within 5 s. Synced lyrics are preferred, then plain lyrics, which scroll roughly in proportion to the track position.

## Hardware

- **ESP32-S3 with PSRAM.** N16R8 (16 MB flash, 8 MB octal PSRAM) is the default. PSRAM holds the CJK font and large JSON responses.
- **Display, either of:**
  - `BOARD_GENERIC_ST7796_SPI`: any 3.5" 480×320 ST7796 SPI module. Set the pins in `config.h`.
  - `BOARD_SUNTON_8048S043`: Sunton ESP32-8048S043 4.3" 800×480 all-in-one. Uses the commonly published RGB pin map and timings, so check them against your board.
  - `BOARD_WOKWI_ILI9341`: 2.4" 320×240 ILI9341. Used for the Wokwi simulator, and also works with a real ILI9341 module wired the same way.
- **Network:** any 2.4 GHz Wi-Fi. Use a phone hotspot when you're away from home.

Other panels: add a LovyanGFX class to `display.cpp`.

## Setup

Flash once, then set everything else up from a phone browser. No credentials go in the firmware.

### 1. Spotify app (on a PC, once)

1. Go to <https://developer.spotify.com/dashboard> and create an app. Choose the **Web API**.
2. Add the Redirect URI **`http://127.0.0.1:8888/callback`** exactly.
3. Keep the Client ID and Client secret handy for step 5.

Since February 2026, Spotify's Development Mode needs the app owner to have **Premium**, and each app is limited to **5 authorized users**. That's fine for a personal device. If you sign in with a different Spotify account from the app owner's, add that account under *User Management*.

### 2. CJK font (for Chinese/Japanese song titles and lyrics)

**Already included:** `data/lyrics.ttf` (3.8 MB) is a subset of Noto Sans CJK SC Regular. It covers Latin, punctuation, Simplified (GB2312) and Traditional (Big5) Chinese, and Japanese kana. It's uploaded to the board in step 3 (`uploadfs`). Its licence, the SIL Open Font License 1.1, is in `data/OFL.txt`. Keep that file with the font if you redistribute it.

You only need the steps below to change coverage, for example to add Korean, or to make a smaller Simplified-only font:

```bash
pip install fonttools
# Download Noto Sans SC from Google Fonts and use static/NotoSansSC-Regular.ttf
python tools/make_font.py NotoSansSC-Regular.ttf          # Simplified + Traditional, ~3.8 MB
python tools/make_font.py NotoSansSC-Regular.ttf --simplified-only   # ~1.5 MB
python tools/make_font.py NotoSansSC-Regular.ttf --korean  # + Hangul (bigger)
```

This overwrites `data/lyrics.ttf`. Without any font file the display still works, but CJK characters won't render and the footer shows "(no CJK font)".

### 3. Build & flash

Pick your display board and pins in `config.h`.

**PlatformIO (recommended)**

```bash
pio run -t upload       # firmware
pio run -t uploadfs     # data/lyrics.ttf -> LittleFS
pio device monitor
```

**VS Code + Arduino CLI**

Install [Arduino CLI](https://arduino.github.io/arduino-cli/latest/installation/) (on your PATH) and Python 3, then open the project folder in VS Code. Everything runs through **Terminal → Run Task…** (or `python tools/acli.py <command>` in any terminal):

| Task | Command | What it does |
|---|---|---|
| Setup | `setup` | Installs Arduino-ESP32 **2.0.17** (the same core PlatformIO uses here), lvgl 9.2.2, LovyanGFX 1.2.0 and ArduinoJson 7.2.1. Run once |
| Build | `build` | Compiles (also **Ctrl+Shift+B**) |
| Upload firmware | `upload` | Builds and flashes |
| Upload font (LittleFS) | `uploadfs` | Packs `data/` with `mklittlefs` and writes it at the LittleFS offset from `partitions.csv` |
| Upload all | `all` | Firmware, then font. Use this the first time |
| Serial monitor | `monitor` | 115200 baud. Type `status` or `factory-reset` here |
| IntelliSense database | `compiledb` | Writes `build/arduino/compile_commands.json`, which `.vscode/c_cpp_properties.json` already points to |
| Erase entire flash | `erase` | Full wipe: firmware, font and settings (asks first) |

The tasks ask for a serial port. Leave it blank to auto-detect (works when one board is plugged in), or enter something like `COM5` or `/dev/ttyUSB0`.

The helper takes care of the parts Arduino CLI doesn't handle on its own:
- **Board options:** `esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi` for N16R8 boards.
- **App size limit:** raised to the 4 MB app slot in `partitions.csv`. The sketch's `partitions.csv` is picked up automatically, but the size check would otherwise use the 16 MB default scheme's smaller limit.
- **`lv_conf.h`:** found through an include path, so nothing gets copied into your Arduino libraries folder.
- **Font upload:** done with the `mklittlefs` and `esptool` bundled with the ESP32 core, since Arduino CLI has no `uploadfs` command.

Options:
- `--board sunton|st7796|wokwi` overrides the board choice in `config.h`.
- `--usb-cdc` is for boards whose only USB socket is the ESP32-S3's native USB. With no serial output after flashing, try it.
- `--dry-run` prints the commands without running them.

Don't open the folder with the PlatformIO extension at the same time, because it rewrites `.vscode/c_cpp_properties.json`. Pick one toolchain per checkout.

**Arduino IDE 2.x**

1. Install the *esp32* boards package by Espressif, plus the libraries **lvgl 9.2.x**, **LovyanGFX ≥ 1.2** and **ArduinoJson 7.x**.
2. Copy `Lyricue/lv_conf.h` to your Arduino `libraries/` folder, next to the `lvgl` folder.
3. Board: *ESP32S3 Dev Module*. Flash Size **16MB**, PSRAM **OPI PSRAM**. `partitions.csv` in the sketch folder is used automatically.
4. Upload the sketch, then upload `data/` with the **arduino-littlefs-upload** plugin.

### 4. Connect it to Wi-Fi

![Setup screens](docs/setup_screens.png)

With no saved networks, the device starts its own Wi-Fi network and shows its details on screen:

1. On your phone, join **`Lyricue-XXXX`** with the **8-digit password shown on the screen**. The password is random per device and changes after a factory reset.
2. The setup page usually opens by itself (captive portal). If it doesn't, open the address shown on screen (`http://192.168.4.1`).
3. Under **Wi-Fi networks**, pick a network from the scan list (or type a hidden one), enter its password and tap **Save & connect**. You can save up to 4, such as home Wi-Fi and a phone hotspot.
4. Once it connects, the screen moves on. The setup network stays up for another 90 s so your phone can see the result, then turns off.

If none of the saved networks can be reached for 45 s (for example in a new place), the setup network comes back on its own. The device keeps retrying the saved networks in the background.

### 5. Spotify app + sign-in

From any device on the same network, open **`http://lyrics.local/`** (or the IP shown on screen).

1. **Spotify app:** paste the Client ID and Client secret, then **Save**. The secret is never shown again; leave it blank later to keep it.
2. **Spotify sign-in:** tap **Sign in with Spotify** and approve. The browser then lands on `http://127.0.0.1:8888/callback?code=…`, which **fails to load. That's expected.** Copy that whole address, paste it into the box and tap **Finish sign-in**.

> Why the copy/paste? Spotify only allows HTTPS redirect URIs or loopback `127.0.0.1` ones, so it can't redirect straight to the ESP32's LAN address.

**Alternative: sign in on your PC.** `python tools/get_token.py --client-id … --client-secret …` catches the redirect itself and prints a refresh token. You can then use it as a `config.h` default (see below).

### The setup page

![Setup page](docs/setup_page.png)

| Section | What it does |
|---|---|
| Status | Wi-Fi network and IP, whether the setup network is on, Spotify state, what's playing |
| Spotify sign-in | Sign in, or sign out |
| Wi-Fi networks | Scan, add, or remove saved networks (newest first) |
| Spotify app | Client ID and secret. Changing the ID signs you out, because tokens belong to an app |
| Setup page password | Optional password (user `admin`). Recommended on shared networks |
| Device | Reboot, or **Erase everything** (type `ERASE` to confirm) |

### Clearing all credentials (factory reset)

These all do the same thing: erase the saved Wi-Fi networks, the Spotify client ID and secret, the Spotify sign-in token and the setup page password, generate a new setup-network password, then restart into setup mode.

| Method | How |
|---|---|
| Setup page | **Device → Erase everything**, type `ERASE` |
| BOOT button | Hold it for **10 s**. The screen counts down; release to cancel. Works even if you're locked out of the page |
| Serial monitor | Type `factory-reset` (115200 baud). `status` and `reboot` also work |
| Full flash erase | `pio run -t erase`, then reflash. This also wipes the font |

Defaults from `secrets.h` are **not** re-applied after a reset. See below.

### Optional: credential defaults in `secrets.h`

Credentials never go in `config.h`, which holds only build settings (board, pins, timings) and is safe to commit. Optional defaults live in their own file:

```bash
cp Lyricue/secrets.example.h Lyricue/secrets.h    # secrets.h is git-ignored
```

You can pre-fill `WIFI_SSID_n`/`WIFI_PASS_n`, `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET` and `SPOTIFY_REFRESH_TOKEN`. Anything you leave out is empty, and if there's no `secrets.h` at all, the build still works and you set everything up in the browser.

These values are copied into the device **once, when they change**, which in practice means when you flash new values. After that the device's own settings win, and a factory reset doesn't bring them back. This is mainly useful for Wokwi (which can't reach the setup page), the PC simulator, and flashing several devices.

PC simulator: after creating or deleting `secrets.h`, run `touch Lyricue/config.h` so the build notices.

`secrets.h` is still compiled into the firmware, so anyone with the `.bin` can read it. Don't share builds made with real values.

## Test without hardware

There are two simulators, and they test different things:

| | PC simulator (`sim/`) | Wokwi |
|---|---|---|
| Runs | Real firmware logic (UI, Spotify, LRCLIB, setup page) on PC shims | The actual ESP32-S3 firmware binary on a virtual chip |
| Good for | Fast iteration on layout, fonts, sync, sign-in flow | Checking it boots, LVGL + LovyanGFX on the S3, PSRAM, Wi-Fi/TLS |
| Display | Any size: ST7796, Sunton or Wokwi presets | ILI9341 320×240 |
| Needs | CMake, C++17 compiler, libcurl, SDL2 | VS Code + Wokwi extension + PlatformIO (free licence) |

![Simulator showing each lyrics state](docs/sim_states.png)

### PC simulator

Install the dependencies:

- **Linux:** `sudo apt install cmake g++ libsdl2-dev libcurl4-openssl-dev`
- **macOS:** `brew install cmake sdl2 curl`
- **Windows:** MSYS2 UCRT64, then `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,SDL2,curl}`

Then build and run:

```bash
cmake -S sim -B sim/build && cmake --build sim/build -j
sim/build/lyricue_sim --demo                    # fake Spotify, real LRCLIB lookups
sim/build/lyricue_sim --offline                 # fake Spotify + canned lyrics, no network
sim/build/lyricue_sim                           # your real Spotify (set up at localhost:8080, or via secrets.h)
sim/build/lyricue_sim --board sunton            # 800x480 preset (also: st7796, wokwi)
```

LVGL 9.2.2 and ArduinoJson are downloaded automatically, and the simulator uses the same `lv_conf.h` as the firmware.

- **What it compiles:** `Lyricue.ino`, `ui.cpp`, `spotify.cpp`, `lyrics.cpp`, `portal.cpp` and `util.cpp`, unchanged. Only `display.cpp` and the Arduino/ESP32 APIs are swapped for PC versions in `sim/shim/`: libcurl for HTTP, a file for NVS, `data/` for LittleFS and sockets for the web server.
- **Setup page:** `http://localhost:8080/`, the same page as on the device, including the Wi-Fi setup mode. Joining a network is simulated and always succeeds. Settings and the token are stored in `lyricue_sim_prefs.txt` in the current folder (`lyricue_sim_prefs_demo.txt` for `--demo`).
- **Demo state:** `--demo` starts already set up. After a factory reset it stays in setup mode until you run it with `--fresh`.
- **Reset testing:** hold **B** in the window for the BOOT button, or type `factory-reset`, `status` or `reboot` in the terminal (same as the serial monitor). A restart relaunches the simulator.
- **Demo tracks:** 7 of them, covering synced English, synced Chinese, plain lyrics only, instrumental, no lyrics found, plus two real songs whose lyrics come live from LRCLIB (skipped with `--offline`). The fictional tracks' lyrics were written for testing.
- **Keys:** `Space` pause, `N`/`P` next/previous, `←`/`→` seek 10 s, `X` stop playback (tests the idle screen and dimming), `S` screenshot, `Esc` quit. Like the device, the screen catches up on the next poll (about 3 s).
- **Headless:** `--headless 20 --shots out/` saves a BMP every few seconds with no window, which is handy for CI. `--track N --at SEC` starts a demo track at a given position.
- **CJK font:** uses the bundled `data/lyrics.ttf` automatically, the same file as on the device.

### Wokwi

1. Install the **Wokwi Simulator** extension in VS Code. The free licence is enough.
2. Wokwi can't easily reach the setup page, so put `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET` and `SPOTIFY_REFRESH_TOKEN` (from `tools/get_token.py`) in `secrets.h` as defaults. Wi-Fi needs no setup, since the `wokwi` build adds the simulated `Wokwi-GUEST` network.
3. Build with `pio run -e wokwi`.
4. Press **F1 → Wokwi: Start Simulator**. `diagram.json` wires an ILI9341 to the same pins as `config.h`, on a board with 16 MB flash and 8 MB octal PSRAM.

The display updates more slowly than on real hardware, because SPI is simulated.

To include the CJK font, run these and then point `firmware` in `wokwi.toml` at `merged.bin`:

```bash
pio run -e wokwi -t buildfs
pip install esptool && python tools/wokwi_merge.py
```

To reach the setup page from your browser, uncomment `[[net.forward]]` in `wokwi.toml`. This needs Wokwi's Private IoT Gateway.

## Screen

- **Header:** title (scrolls if long) and artists.
- **Middle:** previous line, **current line**, next two lines. The current line fades in on change.
- **Footer:** play/pause, lyrics source or status, progress bar, time.
- **Message screens:** connecting, sign-in, nothing playing. The backlight dims after `IDLE_DIM_AFTER_MS` with nothing playing.

## Tuning

| Setting | Default | Notes |
|---|---|---|
| `LYRICS_OFFSET_MS` | 250 | Raise it if lines appear late, lower it if they appear early |
| `POLL_MS_PLAYING` | 3000 | Lower means tighter sync after seeks, but more API calls |
| `TFT_SPI_FREQ` | 40 MHz | Drop to 27 MHz if you see glitches on long wires |
| `cfg.invert` / `cfg.rgb_order` in `display.cpp` | false | Flip these if colours look wrong |
| `AP_FALLBACK_MS` | 45 s | No Wi-Fi for this long → setup network turns on |
| `AP_KEEP_AFTER_MS` | 90 s | Setup network stays up this long after Wi-Fi connects |
| `RESET_BUTTON_PIN` / `RESET_HOLD_MS` | 0 / 10 s | Factory-reset button (−1 disables) |

## Security notes

- TLS certificates are **not verified** (`TLS_INSECURE 1`, using `setInsecure()`), to avoid bundling and maintaining root CAs. On your own hotspot the risk is low, but someone able to intercept traffic could read the Spotify token. The token only allows reading what's playing.
- The setup page is open to the local network unless you set a **setup page password** (HTTP Basic, user `admin`). Basic auth over plain HTTP can be sniffed on the same network, so treat it as a lock against casual access. Stored secrets (Wi-Fi passwords, client secret, token) are never shown on the page.
- The setup Wi-Fi network uses WPA2 with a random 8-digit password, readable only on the device's screen.
- Credentials are stored in the ESP32's NVS, which isn't encrypted by default. Anyone with the physical board and a USB cable can read them. Use **Erase everything** before giving the device away.

## Tests

The LRC parser is plain C++ and can be tested on a PC:

```bash
cd test && g++ -std=c++17 -I../Lyricue test_lrc.cpp -o test_lrc && ./test_lrc
```

## Files

```
Lyricue/            sketch folder (also PlatformIO src_dir)
  Lyricue.ino       setup/loop + network task
  config.h          build settings: board, pins, timings (no credentials)
  secrets.example.h template for optional credential defaults -> copy to secrets.h (git-ignored)
  spotify.*         OAuth + currently-playing
  lyrics.*          LRCLIB lookup
  lrc_parse.h       LRC parsing, title cleaning (host-testable)
  ui.*              LVGL screen
  display.*         LovyanGFX panel configs + LVGL glue
  portal.*          setup web page (Wi-Fi, Spotify, password, reset) + captive DNS
  settings.*        credentials in NVS, secrets.h defaults, factory reset
  lv_conf.h         LVGL config
  partitions.csv    16 MB layout with ~11.9 MB LittleFS
data/lyrics.ttf     bundled CJK font (Noto Sans CJK SC subset) -> LittleFS
data/OFL.txt        font licence (SIL OFL 1.1)
tools/acli.py       Arduino CLI helper (setup/build/upload/uploadfs/monitor/erase)
.vscode/            tasks for the helper + IntelliSense config
tools/make_font.py  CJK font subsetter
tools/get_token.py  sign in on your PC, print a refresh token
tools/wokwi_merge.py  merge app + LittleFS into one Wokwi flash image
sim/                PC simulator (CMake): shims, SDL display, demo player
diagram.json        Wokwi wiring (ESP32-S3 + ILI9341)
wokwi.toml          Wokwi firmware paths
test/test_lrc.cpp   parser tests
docs/               screen previews
```

## Limitations

- LRCLIB is community-run, so some tracks have no lyrics or only plain lyrics.
- Sync depends on Spotify's reported position. Expect it to be within a few hundred ms, and right after a seek it can be off by up to one poll interval.
- Podcasts and audiobooks show "Nothing playing".
- Simulators don't prove the real panel: pins, SPI speed, colour order and RGB timings still need checking on the actual board.
