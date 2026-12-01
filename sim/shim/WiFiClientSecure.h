#pragma once
#include <Arduino.h>
// TLS is handled by libcurl inside HTTPClient; this is a placeholder.
class WiFiClientSecure {
 public:
  void setInsecure() {}
  void setTimeout(int) {}
};
