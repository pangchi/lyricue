#pragma once
#include <stdlib.h>
#include <stdint.h>
#define MALLOC_CAP_SPIRAM   (1 << 0)
#define MALLOC_CAP_8BIT     (1 << 1)
#define MALLOC_CAP_INTERNAL (1 << 2)
#define MALLOC_CAP_DMA      (1 << 3)
inline void* heap_caps_malloc(size_t n, uint32_t) { return malloc(n); }
inline void* heap_caps_realloc(void* p, size_t n, uint32_t) { return realloc(p, n); }
inline void  heap_caps_free(void* p) { free(p); }
