#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
typedef enum { ESP_PARTITION_TYPE_DATA = 1 } esp_partition_type_t;
typedef int esp_partition_subtype_t;
struct esp_partition_t { uint32_t size; };
extern uint8_t g_flash[]; extern uint32_t g_flashSize; extern int g_erases, g_writeErr;
inline const esp_partition_t *esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char *) { static esp_partition_t p{g_flashSize}; return &p; }
inline esp_err_t esp_partition_read(const esp_partition_t *, size_t off, void *dst, size_t n) { if (off + n > g_flashSize) return ESP_FAIL; memcpy(dst, g_flash + off, n); return ESP_OK; }
inline esp_err_t esp_partition_write(const esp_partition_t *, size_t off, const void *src, size_t n) {
  if (off + n > g_flashSize) return ESP_FAIL;
  const uint8_t *s = (const uint8_t *)src;
  for (size_t i = 0; i < n; i++) { if ((g_flash[off + i] & s[i]) != s[i]) g_writeErr++; g_flash[off + i] &= s[i]; }  // NOR: nur 1->0
  return ESP_OK; }
inline esp_err_t esp_partition_erase_range(const esp_partition_t *, size_t off, size_t n) { if (off % 4096 || n % 4096) return ESP_FAIL; memset(g_flash + off, 0xFF, n); g_erases++; return ESP_OK; }
