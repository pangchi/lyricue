#include "util.h"

SpiRamAllocator* psramAllocator() {
  static SpiRamAllocator a;
  return &a;
}

String urlEncode(const String& s) {
  static const char hex[] = "0123456789ABCDEF";
  String out;
  out.reserve(s.length() * 3);
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = (uint8_t)s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static String urlDecode(const String& s) {
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '+') out += ' ';
    else if (c == '%' && i + 2 < s.length() && hexVal(s[i + 1]) >= 0 && hexVal(s[i + 2]) >= 0) {
      out += (char)(hexVal(s[i + 1]) * 16 + hexVal(s[i + 2]));
      i += 2;
    } else out += c;
  }
  return out;
}

String queryParam(const String& urlOrQuery, const char* name) {
  String key = String(name) + "=";
  int q = urlOrQuery.indexOf('?');
  String qs = q >= 0 ? urlOrQuery.substring(q + 1) : urlOrQuery;
  int hash = qs.indexOf('#');
  if (hash >= 0) qs = qs.substring(0, hash);
  int start = 0;
  while (start < (int)qs.length()) {
    int amp = qs.indexOf('&', start);
    if (amp < 0) amp = qs.length();
    String part = qs.substring(start, amp);
    if (part.startsWith(key)) return urlDecode(part.substring(key.length()));
    start = amp + 1;
  }
  return "";
}
