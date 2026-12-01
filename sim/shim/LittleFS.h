#pragma once
#include <Arduino.h>
// Maps LittleFS paths onto the project's data/ folder.
class File {
  FILE* f_ = nullptr;
 public:
  File() = default;
  explicit File(FILE* f) : f_(f) {}
  explicit operator bool() const { return f_ != nullptr; }
  size_t size();
  size_t read(uint8_t* buf, size_t n) { return f_ ? fread(buf, 1, n, f_) : 0; }
  void close() { if (f_) fclose(f_); f_ = nullptr; }
};
class SimLittleFS {
 public:
  bool begin(bool formatOnFail = false);
  File open(const char* path, const char* mode = "r");
};
extern SimLittleFS LittleFS;
