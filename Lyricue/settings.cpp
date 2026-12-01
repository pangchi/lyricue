#include "settings.h"
#include "config.h"
#include <Preferences.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace settings {

static const char* NS = "lyricue";
static SemaphoreHandle_t s_mx;
static std::vector<WifiNet> s_wifi;
static String s_cid, s_csec, s_apPass, s_admin;
static uint32_t s_ver = 1;

struct Lock {
  Lock()  { xSemaphoreTake(s_mx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(s_mx); }
};

static uint32_t fnv(const String& s, uint32_t h = 2166136261u) {
  for (size_t i = 0; i < s.length(); i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
  return h;
}

static String defaultsHash() {
  String all = String(WIFI_SSID_1) + "\x1f" + WIFI_PASS_1 + "\x1f" + WIFI_SSID_2 + "\x1f" + WIFI_PASS_2 + "\x1f" +
               WIFI_SSID_3 + "\x1f" + WIFI_PASS_3 + "\x1f" + WIFI_SSID_4 + "\x1f" + WIFI_PASS_4 + "\x1f" +
               SPOTIFY_CLIENT_ID + "\x1f" + SPOTIFY_CLIENT_SECRET + "\x1f" + SPOTIFY_REFRESH_TOKEN;
  char b[12];
  snprintf(b, sizeof b, "%08lx", (unsigned long)fnv(all));
  return b;
}

static bool isPlaceholder(const char* v) {
  return !v || !*v || strncmp(v, "your-", 5) == 0;
}

static void save() {   // caller holds lock
  Preferences p;
  p.begin(NS, false);
  p.putString("nwifi", String((int)s_wifi.size()));
  for (int i = 0; i < MAX_WIFI; i++) {
    p.putString((String("ssid") + i).c_str(), i < (int)s_wifi.size() ? s_wifi[i].ssid : String());
    p.putString((String("pass") + i).c_str(), i < (int)s_wifi.size() ? s_wifi[i].pass : String());
  }
  p.putString("cid", s_cid);
  p.putString("csec", s_csec);
  p.putString("appw", s_apPass);
  p.putString("admin", s_admin);
  p.end();
}

static void addWifiLocked(const String& ssid, const String& pass) {
  for (size_t i = 0; i < s_wifi.size(); i++)
    if (s_wifi[i].ssid == ssid) { s_wifi.erase(s_wifi.begin() + i); break; }
  s_wifi.insert(s_wifi.begin(), WifiNet{ssid, pass});
  if ((int)s_wifi.size() > MAX_WIFI) s_wifi.resize(MAX_WIFI);
  s_ver++;
}

static String newApPassword() {
  char b[12];
  snprintf(b, sizeof b, "%08lu", (unsigned long)(esp_random() % 100000000UL));
  return b;
}

void begin() {
  s_mx = xSemaphoreCreateMutex();
  Lock l;
  Preferences p;
  p.begin(NS, true);
  int n = p.getString("nwifi", "0").toInt();
  s_wifi.clear();
  for (int i = 0; i < n && i < MAX_WIFI; i++) {
    String ss = p.getString((String("ssid") + i).c_str(), "");
    if (ss.length()) s_wifi.push_back({ss, p.getString((String("pass") + i).c_str(), "")});
  }
  s_cid = p.getString("cid", "");
  s_csec = p.getString("csec", "");
  s_apPass = p.getString("appw", "");
  s_admin = p.getString("admin", "");
  String seeded = p.getString("seedhash", "");
  p.end();

  bool dirty = false;
  if (s_apPass.length() < 8) { s_apPass = newApPassword(); dirty = true; }

  // Copy secrets.h defaults in when they differ from what was last seeded
  // (i.e. after flashing new defaults). Factory reset records the current
  // hash, so wiped credentials don't come back on their own.
  String h = defaultsHash();
  if (seeded != h) {
    const char* ss[] = {WIFI_SSID_4, WIFI_SSID_3, WIFI_SSID_2, WIFI_SSID_1};   // reverse: #1 ends up first
    const char* pw[] = {WIFI_PASS_4, WIFI_PASS_3, WIFI_PASS_2, WIFI_PASS_1};
    for (int i = 0; i < 4; i++)
      if (ss[i] && *ss[i]) addWifiLocked(ss[i], pw[i]);
    if (!isPlaceholder(SPOTIFY_CLIENT_ID) && !isPlaceholder(SPOTIFY_CLIENT_SECRET)) {
      s_cid = SPOTIFY_CLIENT_ID;
      s_csec = SPOTIFY_CLIENT_SECRET;
    }
    if (strlen(SPOTIFY_REFRESH_TOKEN) > 0) {
      Preferences sp;
      sp.begin("spotify", false);
      sp.putString("refresh", SPOTIFY_REFRESH_TOKEN);
      sp.end();
    }
    Preferences w;
    w.begin(NS, false);
    w.putString("seedhash", h);
    w.end();
    dirty = true;
    Serial.println("[settings] applied defaults from secrets.h");
  }
  if (dirty) save();
}

std::vector<WifiNet> wifi() { Lock l; return s_wifi; }

bool addWifi(const String& ssid, const String& pass) {
  if (ssid.isEmpty() || ssid.length() > 32 || pass.length() > 63) return false;
  if (pass.length() > 0 && pass.length() < 8) return false;   // WPA2 minimum
  Lock l;
  addWifiLocked(ssid, pass);
  save();
  return true;
}

bool removeWifi(const String& ssid) {
  Lock l;
  for (size_t i = 0; i < s_wifi.size(); i++) {
    if (s_wifi[i].ssid == ssid) {
      s_wifi.erase(s_wifi.begin() + i);
      s_ver++;
      save();
      return true;
    }
  }
  return false;
}

String clientId()     { Lock l; return s_cid; }
String clientSecret() { Lock l; return s_csec; }
bool   hasSpotifyApp() { Lock l; return s_cid.length() > 0 && s_csec.length() > 0; }

void setSpotifyApp(const String& id, const String& secret) {
  Lock l;
  s_cid = id;
  if (secret.length()) s_csec = secret;
  if (id.isEmpty()) s_csec = "";
  save();
}

String apPassword()    { Lock l; return s_apPass; }
String adminPassword() { Lock l; return s_admin; }
void setAdminPassword(const String& pw) { Lock l; s_admin = pw; save(); }

uint32_t version() { Lock l; return s_ver; }

void factoryReset() {
  Lock l;
  Preferences p;
  p.begin(NS, false);
  p.clear();
  p.putString("seedhash", defaultsHash());   // don't re-apply secrets.h defaults
  p.end();
  Preferences sp;
  sp.begin("spotify", false);
  sp.clear();
  sp.end();
  s_wifi.clear();
  s_cid = s_csec = s_admin = "";
  s_apPass = newApPassword();
  s_ver++;
  save();
  Serial.println("[settings] factory reset: all credentials erased");
}

}  // namespace settings
