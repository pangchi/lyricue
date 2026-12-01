#pragma once
#include <Arduino.h>
// Stores key/values in lyricue_sim_prefs.txt in the working directory.
class Preferences {
  std::string ns_;
 public:
  bool begin(const char* ns, bool readOnly = false);
  String getString(const char* key, const String& def = String());
  size_t putString(const char* key, const String& value);
  bool clear();              // remove every key in this namespace
  bool remove(const char* key);
  void end() {}
};
