#pragma once
#include <Arduino.h>
#include <functional>
#include <map>
#include <string>
#include <vector>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
// Tiny single-threaded HTTP server; serves the portal on localhost:<port>.
class WebServer {
 public:
  explicit WebServer(int port);
  void on(const char* path, HTTPMethod m, std::function<void()> fn) { routes_.push_back({path, m, fn}); }
  void onNotFound(std::function<void()> fn) { notFound_ = fn; }
  void begin();
  void handleClient();
  void send(int code, const char* type, const String& body);
  void sendHeader(const String& k, const String& v, bool = false) { extraHeaders_ += std::string(k.c_str()) + ": " + v.c_str() + "\r\n"; }
  String arg(const char* name);
  bool authenticate(const char* user, const char* pass);   // HTTP Basic
  void requestAuthentication();
  String hostHeader() { return String(host_); }
 private:
  struct Route { std::string path; HTTPMethod m; std::function<void()> fn; };
  int port_;
  long listenFd_ = -1;
  long clientFd_ = -1;
  std::vector<Route> routes_;
  std::function<void()> notFound_;
  std::map<std::string, std::string> args_;
  std::string extraHeaders_;
  std::string host_, authHeader_;
};
