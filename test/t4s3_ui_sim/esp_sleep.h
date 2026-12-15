// esp_sleep.h - host stand-ins for the ESP-IDF sleep / reset calls t4s3_ui.h uses at start-up (panel retry). Host tool only.
#pragma once
#include <cstdint>
#define RTC_NOINIT_ATTR
enum { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT,
       ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT };
static inline int esp_reset_reason() { return ESP_RST_POWERON; }
static inline void esp_sleep_enable_timer_wakeup(uint64_t) {}
static inline void esp_deep_sleep_start() {}
