// Browser setup page: Wi-Fi networks, Spotify app + sign-in, setup-page
// password, reboot and factory reset. Also runs the captive-portal DNS while
// the setup access point is up.
#include "portal.h"
#include "config.h"
#include "state.h"
#include "settings.h"
#include "spotify.h"
#include "util.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_random.h>

namespace portal {

static WebServer server(80);
static DNSServer dns;
static bool   s_started = false;
static bool   s_dnsUp = false;
static String s_flash;        // one-shot message shown at the top of the page

static String esc(const String& s) {
  String o;
  o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";
    else o += c;
  }
  return o;
}

static String jsonEsc(const String& s) {
  String o = "\"";
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o + "\"";
}

static String newState() {
  char b[17];
  snprintf(b, sizeof b, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  return b;
}

// ---- auth -------------------------------------------------------------------
static bool authed() {
  String pw = settings::adminPassword();
  if (pw.isEmpty()) return true;
  if (server.authenticate("admin", pw.c_str())) return true;
  server.requestAuthentication();
  return false;
}

static void redirectHome(const String& flash = "") {
  if (flash.length()) s_flash = flash;
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

// ---- page -------------------------------------------------------------------
static const char* HEAD =
    "<!doctype html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Lyricue setup</title><style>"
    "body{font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:560px;margin:auto;padding:16px}"
    "h2{margin:4px 0 12px}h3{margin:0 0 10px;font-size:17px}"
    "a.btn,button{display:inline-block;background:#1DB954;color:#000;border:0;border-radius:22px;"
    "padding:10px 18px;font-weight:600;text-decoration:none;font-size:15px;cursor:pointer}"
    "button.sec{background:#333;color:#eee}button.danger{background:#c0392b;color:#fff}"
    "input,textarea{width:100%;background:#222;color:#eee;border:1px solid #444;border-radius:8px;"
    "padding:9px;box-sizing:border-box;font-size:15px;margin:4px 0 10px}"
    "textarea{height:80px}label{font-size:13px;color:#aaa}"
    "code{background:#222;padding:2px 6px;border-radius:4px;word-break:break-all}"
    ".card{background:#1a1a1a;border-radius:12px;padding:14px;margin:12px 0}.muted{color:#999;font-size:14px}"
    ".row{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid #2a2a2a}"
    ".row form{margin:0}.flash{background:#1f3b2a;border-left:4px solid #1DB954}.ok{color:#1DB954}.bad{color:#e67e22}"
    "</style></head><body><h2>Lyricue</h2>";

static void handleRoot() {
  if (!authed()) return;

  String authState, authMsg, title, artists, ip, staSsid, apSsid;
  bool loggedIn, pending, apActive;
  {
    StateLock l;
    if (g_state.authState.isEmpty()) g_state.authState = newState();
    authState = g_state.authState;
    authMsg = g_state.authMessage;
    loggedIn = g_state.loggedIn;
    pending = g_state.pendingCode.length() > 0;
    title = g_state.track.title;
    artists = g_state.track.artists;
    ip = g_state.ip;
    staSsid = g_state.staSsid;
    apActive = g_state.apActive;
    apSsid = g_state.apSsid;
  }
  const bool online = WiFi.status() == WL_CONNECTED;
  const bool hasApp = settings::hasSpotifyApp();

  String h = HEAD;
  if (pending) h.replace("</head>", "<meta http-equiv=refresh content=3></head>");
  if (s_flash.length()) { h += "<div class='card flash'>" + esc(s_flash) + "</div>"; s_flash = ""; }

  // ---- status ----
  h += "<div class=card><h3>Status</h3>";
  h += online ? "<div>Wi-Fi: <span class=ok>connected to " + esc(staSsid) + "</span> &middot; " + esc(ip) + "</div>"
              : String("<div>Wi-Fi: <span class=bad>not connected</span></div>");
  if (apActive) h += "<div class=muted>Setup access point <b>" + esc(apSsid) + "</b> is on" +
                     (online ? " (turns off shortly)" : "") + ".</div>";
  if (online) h += "<div class=muted>Later, open <b>http://" MDNS_HOSTNAME ".local/</b> from the same network.</div>";
  h += "<div>Spotify: " + String(!hasApp ? "<span class=bad>app not set up</span>"
                                         : loggedIn ? "<span class=ok>signed in</span>" : "<span class=bad>not signed in</span>") + "</div>";
  if (title.length()) h += "<div class=muted>Now playing: " + esc(title) + " &mdash; " + esc(artists) + "</div>";
  h += "</div>";

  // ---- Spotify sign-in ----
  if (hasApp) {
    h += "<div class=card><h3>Spotify sign-in</h3>";
    if (authMsg.length()) h += "<p class=muted>" + esc(authMsg) + "</p>";
    if (pending) {
      h += "<p>Signing in&hellip;</p>";
    } else if (loggedIn) {
      h += "<form method=post action=/logout><button class=sec>Sign out of Spotify</button></form>";
    } else if (!online) {
      h += "<p class=muted>Connect the device to Wi-Fi with internet first.</p>";
    } else {
      h += "<p><b>1.</b> <a class=btn href='" + esc(spotify::authorizeUrl(authState)) + "' target=_blank>Sign in with Spotify</a></p>"
           "<p><b>2.</b> After approving, the browser lands on a page that <i>fails to load</i> "
           "(<code>" SPOTIFY_REDIRECT_URI "?code=&hellip;</code>). That's expected: copy that whole address and paste it here.</p>"
           "<form method=post action=/code><textarea name=url placeholder='http://127.0.0.1:8888/callback?code=...'></textarea>"
           "<button>Finish sign-in</button></form>";
    }
    h += "</div>";
  }

  // ---- Wi-Fi ----
  h += "<div class=card><h3>Wi-Fi networks</h3>";
  auto nets = settings::wifi();
  if (nets.empty()) h += "<p class=muted>No networks saved yet.</p>";
  for (auto& n : nets) {
    h += "<div class=row><span>" + esc(n.ssid) + (n.ssid == staSsid && online ? " <span class=ok>&#10003;</span>" : "") +
         "</span><form method=post action=/wifi/remove><input type=hidden name=ssid value='" + esc(n.ssid) +
         "'><button class=sec>Remove</button></form></div>";
  }
  h += "<form method=post action=/wifi/add style='margin-top:12px'>"
       "<label>Network name (SSID)</label><input name=ssid list=nets required maxlength=32 autocomplete=off>"
       "<datalist id=nets></datalist><div id=scan class=muted style='margin:-4px 0 10px'>Scanning&hellip;</div>"
       "<label>Password (blank for open networks)</label><input name=pass type=password maxlength=63>"
       "<button>Save &amp; connect</button></form>"
       "<p class=muted>Up to " + String(settings::MAX_WIFI) + " networks; the newest is listed first. "
       "Add your home Wi-Fi and phone hotspot.</p></div>";

  // ---- Spotify app ----
  String cid = settings::clientId();
  h += "<div class=card><h3>Spotify app</h3>"
       "<p class=muted>Create an app at <b>developer.spotify.com/dashboard</b> (Web API) and add the Redirect URI "
       "<code>" SPOTIFY_REDIRECT_URI "</code>.</p>"
       "<form method=post action=/spotify/app>"
       "<label>Client ID</label><input name=cid value='" + esc(cid) + "' autocomplete=off>"
       "<label>Client secret</label><input name=csec type=password autocomplete=off placeholder='" +
       String(hasApp ? "saved - leave blank to keep" : "") + "'>"
       "<button>Save</button></form></div>";

  // ---- setup page password ----
  bool hasAdmin = settings::adminPassword().length() > 0;
  h += "<div class=card><h3>Setup page password</h3><p class=muted>" +
       String(hasAdmin ? "This page is password protected (user <b>admin</b>)."
                       : "Anyone on the same network can open this page. Set a password to protect it.") +
       "</p><form method=post action=/admin><label>New password (blank to remove)</label>"
       "<input name=pw type=password maxlength=32><button class=sec>Update</button></form></div>";

  // ---- device ----
  h += "<div class=card><h3>Device</h3>"
       "<form method=post action=/reboot style='margin-bottom:14px'><button class=sec>Reboot</button></form>"
       "<form method=post action=/reset onsubmit=\"return confirm('Erase ALL credentials and restart?')\">"
       "<label>Erase all credentials (Wi-Fi, Spotify app, sign-in, this page's password). Type <b>ERASE</b> to confirm:</label>"
       "<input name=confirm autocomplete=off><button class=danger>Erase everything</button></form>"
       "<p class=muted>Without this page: hold the BOOT button for " + String(RESET_HOLD_MS / 1000) +
       " s, or type <code>factory-reset</code> in the serial monitor.</p></div>";

  h += "<p class=muted>Lyricue v" APP_VERSION "</p>"
       "<script>let t=0;function scan(){fetch('/scan.json').then(r=>r.json()).then(d=>{"
       "if(d.scanning&&t++<12){setTimeout(scan,1500);return}"
       "const dl=document.getElementById('nets');dl.innerHTML='';"
       "d.nets.forEach(n=>{const o=document.createElement('option');o.value=n.ssid;o.label=n.rssi+' dBm'+(n.open?' (open)':'');dl.appendChild(o)});"
       "document.getElementById('scan').textContent=d.nets.length?d.nets.length+' networks found - tap the name field to pick one':'No networks found';"
       "}).catch(()=>{document.getElementById('scan').textContent=''})}scan();</script></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}

// ---- actions ----------------------------------------------------------------
static void handleScan() {
  if (!authed()) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED) { WiFi.scanNetworks(true); n = WIFI_SCAN_RUNNING; }
  if (n == WIFI_SCAN_RUNNING) { server.send(200, "application/json", "{\"scanning\":true,\"nets\":[]}"); return; }
  String j = "{\"scanning\":false,\"nets\":[";
  String seen = "\x1f";
  int count = 0;
  for (int i = 0; i < n; i++) {
    String ss = WiFi.SSID(i);
    if (ss.isEmpty() || seen.indexOf("\x1f" + ss + "\x1f") >= 0) continue;   // hidden / duplicate
    seen += ss + "\x1f";
    if (count++) j += ",";
    j += "{\"ssid\":" + jsonEsc(ss) + ",\"rssi\":" + String(WiFi.RSSI(i)) +
         ",\"open\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  }
  j += "]}";
  WiFi.scanDelete();
  server.send(200, "application/json", j);
}

static void handleWifiAdd() {
  if (!authed()) return;
  String ss = server.arg("ssid"), pw = server.arg("pass");
  ss.trim();
  if (ss.isEmpty()) return redirectHome("Enter a network name.");
  if (pw.length() > 0 && pw.length() < 8) return redirectHome("Wi-Fi passwords are at least 8 characters.");
  if (!settings::addWifi(ss, pw)) return redirectHome("Couldn't save that network.");
  redirectHome("Saved \"" + ss + "\". The device will try it now; if it connects, find it at http://" MDNS_HOSTNAME ".local/");
}

static void handleWifiRemove() {
  if (!authed()) return;
  String ss = server.arg("ssid");
  redirectHome(settings::removeWifi(ss) ? "Removed \"" + ss + "\"." : String("Network not found."));
}

static void handleSpotifyApp() {
  if (!authed()) return;
  String id = server.arg("cid"), sec = server.arg("csec");
  id.trim();
  sec.trim();
  String oldId = settings::clientId();
  if (id.length() && sec.isEmpty() && !settings::hasSpotifyApp()) return redirectHome("Enter the client secret too.");
  settings::setSpotifyApp(id, sec);
  if (id != oldId) {   // tokens belong to the old app
    StateLock l;
    g_state.logoutRequested = true;
  }
  redirectHome(id.isEmpty() ? "Spotify app details removed." : "Spotify app saved.");
}

static void handleCode() {
  if (!authed()) return;
  String in = server.arg("url");
  in.trim();
  String code, state, error;
  if (in.indexOf("code=") >= 0 || in.indexOf("error=") >= 0) {
    code = queryParam(in, "code");
    state = queryParam(in, "state");
    error = queryParam(in, "error");
  } else {
    code = in;   // user pasted only the code
  }
  {
    StateLock l;
    if (error.length()) g_state.authMessage = "Spotify said: " + error;
    else if (code.isEmpty()) g_state.authMessage = "No code found in what you pasted.";
    else if (state.length() && state != g_state.authState) g_state.authMessage = "Sign-in link expired - please try again.";
    else {
      g_state.pendingCode = code;
      g_state.authMessage = "";
    }
    g_state.authState = newState();   // one-time use
  }
  redirectHome();
}

static void handleLogout() {
  if (!authed()) return;
  {
    StateLock l;
    g_state.logoutRequested = true;
  }
  redirectHome("Signed out of Spotify.");
}

static void handleAdmin() {
  if (!authed()) return;
  String pw = server.arg("pw");
  settings::setAdminPassword(pw);
  redirectHome(pw.isEmpty() ? "Setup page password removed." : "Password set. Log in as user \"admin\".");
}

static void handleReboot() {
  if (!authed()) return;
  server.send(200, "text/html; charset=utf-8",
              String(HEAD) + "<div class=card>Restarting&hellip; reopen this page in ~15 s.</div></body></html>");
  StateLock l;
  g_state.rebootRequested = true;
}

static void handleReset() {
  if (!authed()) return;
  if (server.arg("confirm") != "ERASE") return redirectHome("Type ERASE (in capitals) to confirm.");
  {
    StateLock l;
    g_state.resetRequested = true;
  }
  server.send(200, "text/html; charset=utf-8",
              String(HEAD) + "<div class=card><b>All credentials erased.</b> The device restarts and opens the "
                             "setup Wi-Fi <b>" AP_SSID_PREFIX "&hellip;</b>; its password is shown on the screen.</div></body></html>");
}

static void handleNotFound() {
  bool ap;
  {
    StateLock l;
    ap = g_state.apActive;
  }
  // Captive portal: phones probe random URLs/hosts; send them to the setup page.
  if (ap) {
    String host = server.hostHeader();
    String apIp = WiFi.softAPIP().toString();
    if (host != apIp) {
      server.sendHeader("Location", "http://" + apIp + "/");
      server.send(302, "text/plain", "");
      return;
    }
  }
  redirectHome();
}

static void start() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/scan.json", HTTP_GET, handleScan);
  server.on("/wifi/add", HTTP_POST, handleWifiAdd);
  server.on("/wifi/remove", HTTP_POST, handleWifiRemove);
  server.on("/spotify/app", HTTP_POST, handleSpotifyApp);
  server.on("/code", HTTP_POST, handleCode);
  server.on("/logout", HTTP_POST, handleLogout);
  server.on("/admin", HTTP_POST, handleAdmin);
  server.on("/reboot", HTTP_POST, handleReboot);
  server.on("/reset", HTTP_POST, handleReset);
  server.onNotFound(handleNotFound);
  server.begin();
  s_started = true;
}

void begin() {}   // starts once the network is up (lwIP must be running)

void loop() {
  bool netUp, ap;
  {
    StateLock l;
    netUp = g_state.netUp;
    ap = g_state.apActive;
  }
  if (!s_started) {
    if (!netUp) return;
    start();
  }
  if (ap && !s_dnsUp) { dns.start(53, "*", WiFi.softAPIP()); s_dnsUp = true; }
  if (!ap && s_dnsUp) { dns.stop(); s_dnsUp = false; }
  if (s_dnsUp) dns.processNextRequest();
  server.handleClient();
}

}  // namespace portal
