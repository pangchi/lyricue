#pragma once
#include <WiFi.h>
#include <string>
#include <vector>
class WiFiMulti {
  std::vector<std::string> ssids_;
 public:
  bool addAP(const char* ssid, const char* = nullptr) { ssids_.push_back(ssid ? ssid : ""); return true; }
  uint8_t run(uint32_t = 5000) {
    if (WiFi.status() == WL_CONNECTED) return WL_CONNECTED;
    if (ssids_.empty()) return WL_DISCONNECTED;
    simWifiJoin(ssids_.front().c_str());
    return WL_CONNECTED;
  }
};
