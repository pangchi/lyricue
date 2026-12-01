// Lyricue PC simulator: minimal Arduino core shim (just what the firmware uses)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <math.h>
#include <string>
#include <utility>

typedef bool boolean;

class String {
  std::string s_;
 public:
  String() = default;
  String(const char* c) : s_(c ? c : "") {}
  String(const std::string& s) : s_(s) {}
  String(char c) : s_(1, c) {}
  String(int v) : s_(std::to_string(v)) {}
  String(unsigned v) : s_(std::to_string(v)) {}
  String(long v) : s_(std::to_string(v)) {}
  String(unsigned long v) : s_(std::to_string(v)) {}
  String(long long v) : s_(std::to_string(v)) {}
  String(unsigned long long v) : s_(std::to_string(v)) {}

  const char* c_str() const { return s_.c_str(); }
  const std::string& str() const { return s_; }
  unsigned length() const { return (unsigned)s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  bool reserve(unsigned n) { s_.reserve(n); return true; }
  char operator[](unsigned i) const { return i < s_.size() ? s_[i] : 0; }
  char& operator[](unsigned i) { return s_[i]; }

  String& operator+=(const String& o) { s_ += o.s_; return *this; }
  String& operator+=(const char* o) { if (o) s_ += o; return *this; }
  String& operator+=(char c) { s_ += c; return *this; }
  bool concat(const String& o) { s_ += o.s_; return true; }
  bool concat(const char* c) { if (c) s_ += c; return true; }
  bool concat(const char* c, unsigned n) { s_.append(c, n); return true; }
  bool concat(char c) { s_ += c; return true; }

  friend String operator+(const String& a, const String& b) { return String(a.s_ + b.s_); }
  friend String operator+(const String& a, const char* b) { return String(a.s_ + (b ? b : "")); }
  friend String operator+(const char* a, const String& b) { return String((a ? a : "") + b.s_); }
  friend String operator+(const String& a, char b) { return String(a.s_ + b); }
  // Arduino appends numbers as decimal text (String("x") + 1 == "x1")
  friend String operator+(const String& a, int b) { return a + String(b); }
  friend String operator+(const String& a, unsigned b) { return a + String(b); }
  friend String operator+(const String& a, long b) { return a + String(b); }
  friend String operator+(const String& a, unsigned long b) { return a + String(b); }
  friend String operator+(const String& a, long long b) { return a + String(b); }
  friend String operator+(const String& a, unsigned long long b) { return a + String(b); }
  String& operator+=(int v) { s_ += std::to_string(v); return *this; }
  String& operator+=(unsigned v) { s_ += std::to_string(v); return *this; }
  String& operator+=(long v) { s_ += std::to_string(v); return *this; }
  String& operator+=(unsigned long v) { s_ += std::to_string(v); return *this; }

  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  bool operator==(const char* o) const { return s_ == (o ? o : ""); }
  bool operator!=(const char* o) const { return !(*this == o); }
  bool operator<(const String& o) const { return s_ < o.s_; }

  int indexOf(char c, unsigned from = 0) const { auto p = s_.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const char* c, unsigned from = 0) const { auto p = s_.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& c, unsigned from = 0) const { return indexOf(c.c_str(), from); }
  String substring(unsigned a) const { return a >= s_.size() ? String() : String(s_.substr(a)); }
  String substring(unsigned a, unsigned b) const {
    if (a > b) std::swap(a, b);
    if (a >= s_.size()) return String();
    return String(s_.substr(a, b - a));
  }
  bool startsWith(const String& p) const { return s_.rfind(p.s_, 0) == 0; }
  bool endsWith(const String& p) const { return s_.size() >= p.s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0; }
  long toInt() const { return atol(s_.c_str()); }
  void replace(const String& from, const String& to) {
    if (from.s_.empty()) return;
    size_t p = 0;
    while ((p = s_.find(from.s_, p)) != std::string::npos) { s_.replace(p, from.s_.size(), to.s_); p += to.s_.size(); }
  }
  void trim() {
    size_t a = s_.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) { s_.clear(); return; }
    size_t b = s_.find_last_not_of(" \t\r\n");
    s_ = s_.substr(a, b - a + 1);
  }
};

class Print;
class Printable { public: virtual ~Printable() = default; virtual size_t printTo(Print&) const = 0; };
class Print {
 public:
  virtual ~Print() = default;
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t* b, size_t n) { size_t i = 0; for (; i < n; i++) write(b[i]); return i; }
};
class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  size_t readBytes(char* buf, size_t n) {
    size_t i = 0;
    for (; i < n; i++) { int c = read(); if (c < 0) break; buf[i] = (char)c; }
    return i;
  }
  size_t readBytes(uint8_t* buf, size_t n) { return readBytes((char*)buf, n); }
  size_t write(uint8_t) override { return 0; }
};

struct SimSerial {
  void begin(unsigned long) {}
  int available();   // lines typed in the terminal (stdin)
  int read();
  void println(const char* s = "") { printf("%s\n", s); fflush(stdout); }
  void println(const String& s) { println(s.c_str()); }
  void print(const char* s) { printf("%s", s); }
  template <class... A> void printf(const char* f, A... a) { ::printf(f, a...); fflush(stdout); }
};
extern SimSerial Serial;

struct SimEsp {
  void restart();    // re-executes the simulator with the same arguments
  uint32_t getFreePsram() { return 8u * 1024 * 1024; }
  uint32_t getFreeHeap() { return 300u * 1024; }
};
extern SimEsp ESP;

#define LOW 0
#define HIGH 1
#define INPUT 0
#define INPUT_PULLUP 2
void pinMode(int pin, int mode);
int  digitalRead(int pin);   // BOOT button = 'B' key held in the sim window

unsigned long millis();
void delay(unsigned long ms);
void* ps_malloc(size_t n);
