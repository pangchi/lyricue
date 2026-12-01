#pragma once
#include <Arduino.h>
#define WL_CONNECTED 3
#define WL_DISCONNECTED 6
#define WIFI_STA 1
#define WIFI_AP 2
#define WIFI_AP_STA 3
#define WIFI_SCAN_RUNNING (-1)
#define WIFI_SCAN_FAILED (-2)
#define WIFI_AUTH_OPEN 0
#define WIFI_AUTH_WPA2_PSK 3
// Simulated Wi-Fi: joining any saved network "succeeds"; the setup AP is the
// simulator's own web server (http://localhost:<port>/).
struct SimIP { int kind = 0; String toString() const; };
struct SimWiFi {
  int status();
  SimIP localIP() { return SimIP{0}; }
  SimIP softAPIP() { return SimIP{1}; }
  String SSID();
  String SSID(int i);
  int32_t RSSI(int i);
  int encryptionType(int i);
  String macAddress() { return "02:00:00:00:51:4D"; }
  void setHostname(const char*) {}
  void mode(int) {}
  void setSleep(bool) {}
  void persistent(bool) {}
  bool softAP(const char* ssid, const char* pass);
  bool softAPdisconnect(bool = false);
  bool disconnect(bool = false, bool = false);
  int16_t scanNetworks(bool async = false);
  int16_t scanComplete();
  void scanDelete();
};
extern SimWiFi WiFi;
void simWifiJoin(const char* ssid);   // used by WiFiMulti shim
