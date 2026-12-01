#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>

// ArduinoJson allocator that prefers PSRAM (lyrics/search responses can be
// 100+ KB). Falls back to internal RAM if PSRAM is absent.
struct SpiRamAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(n);
  }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override {
    void* q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return q ? q : realloc(p, n);
  }
};
SpiRamAllocator* psramAllocator();

// Percent-encode a UTF-8 string for a URL query value.
String urlEncode(const String& s);

// Extract a query parameter from a URL or query string ("...?a=1&code=xyz").
String queryParam(const String& urlOrQuery, const char* name);

// millis()-safe "a is before b"
inline bool timeBefore(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }
