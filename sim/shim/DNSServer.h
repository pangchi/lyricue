#pragma once
#include <WiFi.h>
// Captive-portal DNS isn't needed in the simulator.
class DNSServer {
 public:
  bool start(uint16_t, const char*, const SimIP&) { return true; }
  void stop() {}
  void processNextRequest() {}
};
