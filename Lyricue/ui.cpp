// LVGL screen: track title/artist, a 4-line lyric window, progress + status.
#include "ui.h"
#include "config.h"
#include "display.h"
#include "state.h"
#include "lrc_parse.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <lvgl.h>

namespace ui {

// ---- colours -------------------------------------------------------------
static const lv_color_t C_BG     = lv_color_hex(0x000000);
static const lv_color_t C_CUR    = lv_color_hex(0xFFFFFF);
static const lv_color_t C_DIM    = lv_color_hex(0x6E6E6E);
static const lv_color_t C_ACCENT = lv_color_hex(0x1DB954);   // Spotify green
static const lv_color_t C_MUTED  = lv_color_hex(0x9A9A9A);

// ---- fonts ---------------------------------------------------------------
static const lv_font_t* f_cur   = &lv_font_montserrat_28;
static const lv_font_t* f_other = &lv_font_montserrat_20;
static const lv_font_t* f_title = &lv_font_montserrat_20;
static const lv_font_t* f_small = &lv_font_montserrat_16;   // footer (Latin + symbols)
static const lv_font_t* f_artist = &lv_font_montserrat_16;
static bool cjkFontLoaded = false;

// ---- widgets -------------------------------------------------------------
static lv_obj_t *lblTitle, *lblArtist, *box, *lblPrev, *lblCur, *lblNext1, *lblNext2;
static lv_obj_t *bar, *lblStatus, *lblTime;

// ---- local copy of shared state -----------------------------------------
static TrackInfo              s_track;
static uint32_t               s_trackVer = UINT32_MAX;
static std::vector<lrc::Line> s_lines;   // copy for binary search
static LyricsKind             s_kind = LyricsKind::None;
static String                 s_lyricsKey;
static uint32_t               s_lyricsVer = UINT32_MAX;

// what's currently drawn (to avoid needless redraws)
static int      d_idx = -2;
static uint32_t d_lyricsVer = UINT32_MAX - 1, d_trackVer = UINT32_MAX - 1;
static int      d_mode = -1;
static int32_t  d_bar = -1;
static String   d_status, d_time, d_msg;
static uint8_t  d_brightness = 0;

static void setText(lv_obj_t* l, const String& s) {
  const char* cur = lv_label_get_text(l);
  if (!cur || strcmp(cur, s.c_str()) != 0) lv_label_set_text(l, s.c_str());
}

static lv_obj_t* mkLabel(lv_obj_t* parent, const lv_font_t* f, lv_color_t c, int w) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(l, w);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_label_set_text(l, "");
  return l;
}

// Size tier from screen height: 0 = small (240), 1 = medium (320), 2 = large (480)
static int tier() {
  const int h = display::height();
  return h >= 460 ? 2 : (h >= 300 ? 1 : 0);
}

static void builtinFonts() {
  if (tier() == 0) {
    f_cur = &lv_font_montserrat_20; f_other = &lv_font_montserrat_16;
    f_title = &lv_font_montserrat_16; f_artist = &lv_font_montserrat_14; f_small = &lv_font_montserrat_14;
  }
}

static void loadFonts() {
  builtinFonts();
  static const int SZ[3][4] = {{22, 16, 16, 14}, {30, 22, 20, 16}, {44, 30, 28, 22}};
  const int* sz = SZ[tier()];
  const int szCur = sz[0], szOther = sz[1], szTitle = sz[2], szArtist = sz[3];

  if (!LittleFS.begin(false)) { Serial.println("[ui] LittleFS not mounted - using built-in fonts"); return; }
  File f = LittleFS.open(LYRICS_FONT_PATH, "r");
  if (!f) { Serial.println("[ui] " LYRICS_FONT_PATH " missing - using built-in fonts"); return; }
  size_t n = f.size();
  size_t freePs = ESP.getFreePsram();
  if (n == 0 || n + 1024 * 1024 > freePs) {
    Serial.printf("[ui] font %u bytes too big for free PSRAM %u\n", (unsigned)n, (unsigned)freePs);
    f.close();
    return;
  }
  uint8_t* buf = (uint8_t*)ps_malloc(n);
  if (!buf) { f.close(); return; }
  size_t got = f.read(buf, n);
  f.close();
  if (got != n) { free(buf); return; }

  lv_font_t* cur   = lv_tiny_ttf_create_data(buf, n, szCur);
  lv_font_t* other = lv_tiny_ttf_create_data(buf, n, szOther);
  lv_font_t* title = lv_tiny_ttf_create_data(buf, n, szTitle);
  lv_font_t* artist = lv_tiny_ttf_create_data(buf, n, szArtist);
  if (!cur || !other || !title || !artist) { Serial.println("[ui] tiny_ttf failed"); return; }
  // glyphs missing from the subset fall back to the built-in font of similar size
  cur->fallback = f_cur;
  other->fallback = f_other;
  title->fallback = f_title;
  artist->fallback = f_artist;
  f_cur = cur; f_other = other; f_title = title; f_artist = artist;
  cjkFontLoaded = true;
  Serial.printf("[ui] loaded %s (%u KB)\n", LYRICS_FONT_PATH, (unsigned)(n / 1024));
}

static void fadeIn(lv_obj_t* obj) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_values(&a, 60, 255);
  lv_anim_set_duration(&a, 220);
  lv_anim_set_exec_cb(&a, [](void* o, int32_t v) { lv_obj_set_style_opa((lv_obj_t*)o, (lv_opa_t)v, 0); });
  lv_anim_start(&a);
}

static String fmtTime(uint32_t ms) {
  uint32_t s = ms / 1000;
  char b[12];
  snprintf(b, sizeof b, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  return b;
}

static String lineText(int i) {
  if (i < 0 || i >= (int)s_lines.size()) return String();
  return String(s_lines[i].text.c_str());
}

// Show a centred message instead of lyrics.
static void showMessage(const String& big, const String& small) {
  lv_obj_set_style_text_color(lblCur, C_CUR, 0);
  setText(lblPrev, "");
  setText(lblCur, big);
  setText(lblNext1, small);
  setText(lblNext2, "");
}

static void setBrightness(uint8_t b) {
  if (b != d_brightness) { display::setBrightness(b); d_brightness = b; }
}

enum Mode { M_MESSAGE = 0, M_TRACK = 1 };

static void refresh(lv_timer_t*) {
  AppStatus st;
  String statusText, ip, authMsg, apSsid, apPass, apIp, notice;
  bool apActive;
  int resetCountdown;
  bool playing;
  uint32_t progress, progressAt, lastActive;
  {
    StateLock lock;
    st = g_state.status;
    statusText = g_state.statusText;
    ip = g_state.ip;
    authMsg = g_state.authMessage;
    apActive = g_state.apActive;
    apSsid = g_state.apSsid;
    apPass = g_state.apPass;
    apIp = g_state.apIp;
    notice = g_state.notice;
    resetCountdown = g_state.resetCountdown;
    if (g_state.trackVersion != s_trackVer) { s_track = g_state.track; s_trackVer = g_state.trackVersion; }
    if (g_state.lyricsVersion != s_lyricsVer) {
      s_lines.clear();
      s_lines.reserve(g_state.lines.size());
      for (auto& l : g_state.lines) s_lines.push_back({l.ms, std::string(l.text.c_str())});
      s_kind = g_state.lyricsKind;
      s_lyricsKey = g_state.lyricsTrackKey;
      s_lyricsVer = g_state.lyricsVersion;
    }
    playing = g_state.isPlaying;
    progress = g_state.progressMs;
    progressAt = g_state.progressAt;
    lastActive = g_state.lastActiveAt;
  }

  const uint32_t now = millis();
  const bool haveTrack = s_track.key.length() > 0;
  const bool overlay = notice.length() || resetCountdown > 0;   // reset/reboot messages win
  const bool trackView = !overlay && (st == AppStatus::Playing || st == AppStatus::Paused ||
                                      (st == AppStatus::Error && haveTrack));

  // ---- backlight ----
  if (IDLE_DIM_AFTER_MS > 0 && !trackView && !overlay && st == AppStatus::Idle &&
      (now - lastActive) > IDLE_DIM_AFTER_MS)
    setBrightness(BRIGHTNESS_DIM);
  else
    setBrightness(BRIGHTNESS_ACTIVE);

  // ---- message screens ----
  if (!trackView) {
    String big, small;
    String host = String("http://") + MDNS_HOSTNAME + ".local/";
    String where = "On your phone, open\n" + host + (ip.length() ? "\nor  http://" + ip + "/" : "");
    if (notice.length()) {
      int nl = notice.indexOf('\n');
      big = nl >= 0 ? notice.substring(0, nl) : notice;
      small = nl >= 0 ? notice.substring(nl + 1) : String();
    } else if (resetCountdown > 0) {
      big = "Erase all credentials?";
      small = "Keep holding BOOT: " + String(resetCountdown) + " s\nRelease to cancel";
    } else switch (st) {
      case AppStatus::Booting:        big = "Starting..."; break;
      case AppStatus::ConnectingWiFi: big = "Connecting to Wi-Fi..."; small = statusText; break;
      case AppStatus::SetupAP:
        big = "Set up Wi-Fi";
        small = "Join Wi-Fi  " + apSsid + "\nPassword  " + apPass + "\nthen open  http://" + apIp;
        break;
      case AppStatus::NeedsApp:
        big = "Set up Spotify";
        small = where;
        break;
      case AppStatus::NeedsLogin:
        big = "Sign in to Spotify";
        small = where;
        if (authMsg.length()) small += "\n" + authMsg;
        break;
      case AppStatus::Idle:  big = "Nothing playing"; small = "Start Spotify on any device"; break;
      case AppStatus::Error: big = "Spotify error"; small = statusText; break;
      default: break;
    }
    if (d_mode != M_MESSAGE || big != d_msg) {
      setText(lblTitle, "");
      setText(lblArtist, "");
      showMessage(big, small);
      d_msg = big;
      d_mode = M_MESSAGE;
      d_idx = -2;
    } else {
      setText(lblNext1, small);
    }
    (void)apActive;
    lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
    setText(lblTime, "");
    String foot = String("v" APP_VERSION) + (ip.length() ? "  " + ip : "") + (cjkFontLoaded ? "" : "  (no CJK font)");
    if (foot != d_status) { setText(lblStatus, foot); d_status = foot; }
    return;
  }

  // ---- track view ----
  if (d_mode != M_TRACK) {   // coming back from a message screen: redraw everything
    d_mode = M_TRACK;
    d_idx = -2;
    d_msg = "";
    d_trackVer = UINT32_MAX - 1;
  }
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);

  if (d_trackVer != s_trackVer) {
    setText(lblTitle, s_track.title);
    setText(lblArtist, s_track.artists);
    d_trackVer = s_trackVer;
    d_idx = -2;
  }

  uint32_t pos = progress + (playing ? (now - progressAt) : 0);
  if (s_track.durationMs && pos > s_track.durationMs) pos = s_track.durationMs;
  const uint32_t lyricPos = pos + LYRICS_OFFSET_MS;

  // progress bar + time
  int32_t barVal = s_track.durationMs ? (int32_t)((uint64_t)pos * 1000 / s_track.durationMs) : 0;
  if (barVal != d_bar) { lv_bar_set_value(bar, barVal, LV_ANIM_OFF); d_bar = barVal; }
  String t = fmtTime(pos) + " / " + fmtTime(s_track.durationMs);
  if (t != d_time) { setText(lblTime, t); d_time = t; }

  // status line
  String foot = playing ? String(LV_SYMBOL_PLAY "  ") : String(LV_SYMBOL_PAUSE "  Paused  ");
  const bool lyricsForThis = (s_lyricsKey == s_track.key);
  if (st == AppStatus::Error) foot += statusText;
  else if (!lyricsForThis || s_kind == LyricsKind::Loading) foot += "Looking up lyrics...";
  else if (s_kind == LyricsKind::Synced) foot += "Synced lyrics - LRCLIB";
  else if (s_kind == LyricsKind::Plain) foot += "Lyrics not time-synced";
  else if (s_kind == LyricsKind::Error) foot += "Lyrics lookup failed";
  else if (s_kind == LyricsKind::Instrumental) foot += "Instrumental";
  else if (s_kind == LyricsKind::NotFound) foot += "No lyrics found";
  if (foot != d_status) { setText(lblStatus, foot); d_status = foot; }

  // lyrics window
  int idx;
  if (!lyricsForThis || s_kind == LyricsKind::Loading) idx = -100;
  else if (s_kind == LyricsKind::Synced) idx = lrc::activeIndex(s_lines, lyricPos);
  else if (s_kind == LyricsKind::Plain && s_track.durationMs && !s_lines.empty())
    idx = (int)((uint64_t)pos * s_lines.size() / s_track.durationMs);   // rough position
  else idx = -200 - (int)s_kind;

  if (idx == d_idx && d_lyricsVer == s_lyricsVer) return;
  const bool advanced = (idx > d_idx && d_idx >= -1);
  d_idx = idx;
  d_lyricsVer = s_lyricsVer;

  if (idx == -100) { showMessage("", "Looking up lyrics..."); return; }
  if (idx <= -200) {
    switch (s_kind) {
      case LyricsKind::Instrumental: showMessage("Instrumental", ""); break;
      case LyricsKind::Error:        showMessage("Couldn't load lyrics", "Check the connection"); break;
      default:                       showMessage("No lyrics found", "for this track on LRCLIB"); break;
    }
    return;
  }

  const bool synced = (s_kind == LyricsKind::Synced);
  lv_obj_set_style_text_color(lblCur, synced ? C_CUR : C_MUTED, 0);
  if (idx < 0) {                     // before the first line (intro)
    setText(lblPrev, "");
    setText(lblCur, "\xE2\x80\xA2 \xE2\x80\xA2 \xE2\x80\xA2");
    setText(lblNext1, lineText(0));
    setText(lblNext2, lineText(1));
  } else {
    setText(lblPrev, lineText(idx - 1));
    setText(lblCur, lineText(idx));
    setText(lblNext1, lineText(idx + 1));
    setText(lblNext2, lineText(idx + 2));
  }
  if (advanced && synced) fadeIn(lblCur);
}

void begin() {
  loadFonts();

  const int W = display::width(), H = display::height();
  const int pad = H >= 460 ? 24 : (H >= 300 ? 14 : 8);
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, C_BG, 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // header
  lblTitle = mkLabel(scr, f_title, C_CUR, W - 2 * pad);
  lv_label_set_long_mode(lblTitle, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_style_text_align(lblTitle, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(lblTitle, LV_ALIGN_TOP_LEFT, pad, pad / 2);
  lblArtist = mkLabel(scr, f_artist, C_MUTED, W - 2 * pad);
  lv_label_set_long_mode(lblArtist, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(lblArtist, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align_to(lblArtist, lblTitle, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 2);

  // footer
  lblStatus = mkLabel(scr, f_small, C_MUTED, W * 2 / 3);
  lv_label_set_long_mode(lblStatus, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(lblStatus, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(lblStatus, LV_ALIGN_BOTTOM_LEFT, pad, -pad / 2);
  lblTime = mkLabel(scr, f_small, C_MUTED, W / 3 - pad);
  lv_obj_set_style_text_align(lblTime, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(lblTime, LV_ALIGN_BOTTOM_RIGHT, -pad, -pad / 2);

  bar = lv_bar_create(scr);
  lv_obj_set_size(bar, W - 2 * pad, 4);
  lv_bar_set_range(bar, 0, 1000);
  lv_obj_set_style_bg_color(bar, lv_color_hex(0x303030), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, C_ACCENT, LV_PART_INDICATOR);
  lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -pad / 2 - lv_font_get_line_height(f_small) - 6);

  // lyric window
  const int top = pad / 2 + lv_font_get_line_height(f_title) + lv_font_get_line_height(f_artist) + 10;
  const int bottom = pad / 2 + lv_font_get_line_height(f_small) + 16;
  box = lv_obj_create(scr);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, W, H - top - bottom);
  lv_obj_align(box, LV_ALIGN_TOP_MID, 0, top);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(box, H >= 460 ? 18 : (H >= 300 ? 10 : 4), 0);

  const int lw = W - 2 * pad;
  lblPrev  = mkLabel(box, f_other, C_DIM, lw);
  lblCur   = mkLabel(box, f_cur, C_CUR, lw);
  lblNext1 = mkLabel(box, f_other, C_DIM, lw);
  lblNext2 = mkLabel(box, f_other, C_DIM, lw);
  lv_obj_set_style_opa(lblNext2, LV_OPA_60, 0);
  lv_obj_set_style_opa(lblPrev, LV_OPA_70, 0);

  lv_timer_create(refresh, 50, nullptr);
}

}  // namespace ui
