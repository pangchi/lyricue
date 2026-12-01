#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <map>
#include <string>
#include <vector>

class SimBodyStream : public Stream {
  const std::string* b_ = nullptr;
  size_t pos_ = 0;
 public:
  void reset(const std::string* b) { b_ = b; pos_ = 0; }
  int available() override { return b_ ? (int)(b_->size() - pos_) : 0; }
  int read() override { return (b_ && pos_ < b_->size()) ? (uint8_t)(*b_)[pos_++] : -1; }
  int peek() override { return (b_ && pos_ < b_->size()) ? (uint8_t)(*b_)[pos_] : -1; }
};

// libcurl-backed stand-in for the ESP32 HTTPClient (+ demo-mode mock).
class HTTPClient {
  std::string url_, ua_ = "ESP32HTTPClient", body_, err_;
  std::vector<std::pair<std::string, std::string>> reqHeaders_;
  std::vector<std::string> wantHeaders_;
  std::map<std::string, std::string> respHeaders_;
  long timeoutMs_ = 10000;
  SimBodyStream stream_;
  int perform(const char* method, const std::string& payload);
 public:
  bool begin(WiFiClientSecure&, const String& url) { url_ = url.c_str(); return true; }
  bool begin(const String& url) { url_ = url.c_str(); return true; }
  void useHTTP10(bool) {}
  void setTimeout(uint16_t ms) { timeoutMs_ = ms; }
  void setUserAgent(const String& ua) { ua_ = ua.c_str(); }
  void addHeader(const String& k, const String& v) { reqHeaders_.push_back({k.c_str(), v.c_str()}); }
  void collectHeaders(const char* keys[], size_t n) { for (size_t i = 0; i < n; i++) wantHeaders_.push_back(keys[i]); }
  String header(const char* k);
  int GET() { return perform("GET", ""); }
  int POST(const String& body) { return perform("POST", body.c_str()); }
  String getString() { return String(body_); }
  Stream& getStream() { stream_.reset(&body_); return stream_; }
  String errorToString(int code);
  void end() {}
};
