// Lyricue PC simulator: Arduino/ESP32/FreeRTOS shims
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <base64.h>
#include <LittleFS.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../sim.h"

#include <atomic>
#include <chrono>
#include <iostream>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <thread>

SimSerial Serial;
SimEsp    ESP;
SimWiFi   WiFi;
SimMDNS   MDNS;
SimLittleFS LittleFS;

static const auto t0 = std::chrono::steady_clock::now();

unsigned long millis() {
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  return (unsigned long)(uint32_t)(ms + 1000);   // wraps like the ESP32's 32-bit millis
}
void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void* ps_malloc(size_t n) { return malloc(n); }

uint32_t esp_random() {
  static std::random_device rd;
  static std::mutex m;
  std::lock_guard<std::mutex> l(m);
  return rd();
}

// ---- FreeRTOS ----
void vTaskDelay(TickType_t t) { std::this_thread::sleep_for(std::chrono::milliseconds(t)); }
int xTaskCreatePinnedToCore(void (*fn)(void*), const char*, uint32_t, void* arg, int, TaskHandle_t*, int) {
  std::thread(fn, arg).detach();
  return 1;
}
SemaphoreHandle_t xSemaphoreCreateMutex() { return new std::mutex(); }
int xSemaphoreTake(SemaphoreHandle_t m, TickType_t) { static_cast<std::mutex*>(m)->lock(); return 1; }
int xSemaphoreGive(SemaphoreHandle_t m) { static_cast<std::mutex*>(m)->unlock(); return 1; }

// ---- WiFi (simulated) ----
static std::mutex  s_wifiM;
static bool        s_joined = false;
static std::string s_joinedSsid;
static int         s_scanState = WIFI_SCAN_FAILED;   // -2 idle, -1 running, >=0 results
static uint32_t    s_scanDoneAt = 0;

String SimIP::toString() const { return kind == 1 ? String("localhost:") + g_sim.port : String("127.0.0.1:") + g_sim.port; }

void simWifiJoin(const char* ssid) {
  std::lock_guard<std::mutex> l(s_wifiM);
  if (!s_joined) printf("[sim wifi] joined \"%s\" (simulated)\n", ssid);
  s_joined = true;
  s_joinedSsid = ssid;
}
int SimWiFi::status() { std::lock_guard<std::mutex> l(s_wifiM); return s_joined ? WL_CONNECTED : WL_DISCONNECTED; }
String SimWiFi::SSID() { std::lock_guard<std::mutex> l(s_wifiM); return String(s_joinedSsid); }
bool SimWiFi::softAP(const char* ssid, const char* pass) {
  printf("[sim wifi] setup AP \"%s\" / %s  (simulated: setup page is http://localhost:%d/)\n", ssid, pass, g_sim.port);
  return true;
}
bool SimWiFi::softAPdisconnect(bool) { printf("[sim wifi] setup AP off\n"); return true; }
bool SimWiFi::disconnect(bool, bool) { std::lock_guard<std::mutex> l(s_wifiM); s_joined = false; s_joinedSsid.clear(); return true; }

static const struct { const char* ssid; int rssi; int enc; } FAKE_NETS[] = {
  {"HomeWiFi", -48, WIFI_AUTH_WPA2_PSK}, {"Alan's iPhone", -61, WIFI_AUTH_WPA2_PSK}, {"CoffeeShop Free", -77, WIFI_AUTH_OPEN},
};
int16_t SimWiFi::scanNetworks(bool) { s_scanState = WIFI_SCAN_RUNNING; s_scanDoneAt = (uint32_t)millis() + 2000; return WIFI_SCAN_RUNNING; }
int16_t SimWiFi::scanComplete() {
  if (s_scanState == WIFI_SCAN_RUNNING && (int32_t)((uint32_t)millis() - s_scanDoneAt) >= 0) s_scanState = 3;
  return (int16_t)s_scanState;
}
void SimWiFi::scanDelete() { s_scanState = WIFI_SCAN_FAILED; }
String SimWiFi::SSID(int i) { return (i >= 0 && i < 3) ? String(FAKE_NETS[i].ssid) : String(); }
int32_t SimWiFi::RSSI(int i) { return (i >= 0 && i < 3) ? FAKE_NETS[i].rssi : 0; }
int SimWiFi::encryptionType(int i) { return (i >= 0 && i < 3) ? FAKE_NETS[i].enc : 0; }

// ---- GPIO: BOOT button ----
std::atomic<bool> g_simBootPressed{false};
void pinMode(int, int) {}
int digitalRead(int) { return g_simBootPressed ? LOW : HIGH; }

// ---- Serial input from the terminal ----
static std::mutex s_inM;
static std::string s_in;
static void stdinThread() {
  std::string line;
  while (std::getline(std::cin, line)) {
    std::lock_guard<std::mutex> l(s_inM);
    s_in += line + "\n";
  }
}
int SimSerial::available() {
  static std::once_flag once;
  std::call_once(once, [] { std::thread(stdinThread).detach(); });
  std::lock_guard<std::mutex> l(s_inM);
  return (int)s_in.size();
}
int SimSerial::read() {
  std::lock_guard<std::mutex> l(s_inM);
  if (s_in.empty()) return -1;
  int c = (uint8_t)s_in[0];
  s_in.erase(0, 1);
  return c;
}

// ---- restart: re-exec ourselves ----
char** g_simArgv = nullptr;
void SimEsp::restart() {
  printf("[sim] ESP.restart() - relaunching\n");
  fflush(stdout);
#ifdef _WIN32
  _execv(g_simArgv[0], g_simArgv);
#else
  execv(g_simArgv[0], g_simArgv);
#endif
  perror("execv");
  std::_Exit(3);
}

// ---- Preferences (flat text file) ----
static std::mutex s_prefsMutex;
static std::string prefsFile() { return g_sim.demo ? "lyricue_sim_prefs_demo.txt" : "lyricue_sim_prefs.txt"; }

static std::map<std::string, std::string> loadPrefs() {
  std::map<std::string, std::string> m;
  std::ifstream in(prefsFile());
  std::string line;
  while (std::getline(in, line)) {
    auto eq = line.find('=');
    if (eq != std::string::npos) m[line.substr(0, eq)] = line.substr(eq + 1);
  }
  return m;
}

bool Preferences::begin(const char* ns, bool) { ns_ = ns; return true; }

String Preferences::getString(const char* key, const String& def) {
  std::lock_guard<std::mutex> l(s_prefsMutex);
  auto m = loadPrefs();
  auto it = m.find(ns_ + "." + key);
  if (it != m.end() && !it->second.empty()) return String(it->second);
  return def;
}

size_t Preferences::putString(const char* key, const String& value) {
  std::lock_guard<std::mutex> l(s_prefsMutex);
  auto m = loadPrefs();
  m[ns_ + "." + key] = value.c_str();
  std::ofstream out(prefsFile(), std::ios::trunc);
  for (auto& kv : m) out << kv.first << "=" << kv.second << "\n";
  return value.length();
}

static void savePrefs(const std::map<std::string, std::string>& m) {
  std::ofstream out(prefsFile(), std::ios::trunc);
  for (auto& kv : m) out << kv.first << "=" << kv.second << "\n";
}
bool Preferences::clear() {
  std::lock_guard<std::mutex> l(s_prefsMutex);
  auto m = loadPrefs();
  for (auto it = m.begin(); it != m.end();) it = it->first.compare(0, ns_.size() + 1, ns_ + ".") == 0 ? m.erase(it) : std::next(it);
  savePrefs(m);
  return true;
}
bool Preferences::remove(const char* key) {
  std::lock_guard<std::mutex> l(s_prefsMutex);
  auto m = loadPrefs();
  m.erase(ns_ + "." + key);
  savePrefs(m);
  return true;
}

// ---- base64 ----
String base64::encode(const String& in) {
  static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const std::string& s = in.str();
  std::string out;
  size_t i = 0;
  for (; i + 2 < s.size(); i += 3) {
    uint32_t v = ((uint8_t)s[i] << 16) | ((uint8_t)s[i + 1] << 8) | (uint8_t)s[i + 2];
    out += T[v >> 18]; out += T[(v >> 12) & 63]; out += T[(v >> 6) & 63]; out += T[v & 63];
  }
  if (i + 1 == s.size()) {
    uint32_t v = (uint8_t)s[i] << 16;
    out += T[v >> 18]; out += T[(v >> 12) & 63]; out += "==";
  } else if (i + 2 == s.size()) {
    uint32_t v = ((uint8_t)s[i] << 16) | ((uint8_t)s[i + 1] << 8);
    out += T[v >> 18]; out += T[(v >> 12) & 63]; out += T[(v >> 6) & 63]; out += '=';
  }
  return String(out);
}

// ---- LittleFS -> data/ ----
size_t File::size() {
  if (!f_) return 0;
  long cur = ftell(f_);
  fseek(f_, 0, SEEK_END);
  long n = ftell(f_);
  fseek(f_, cur, SEEK_SET);
  return (size_t)n;
}
bool SimLittleFS::begin(bool) { return true; }
File SimLittleFS::open(const char* path, const char* mode) {
  std::string p = g_sim.dataDir + path;
  return File(fopen(p.c_str(), (mode && mode[0] == 'w') ? "wb" : "rb"));
}
