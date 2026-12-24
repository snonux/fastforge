/* Minimal host stand-in for the Pebble SDK header.
 *
 * It lets the unit tests compile and drive the real fastforge_core.c, so it
 * covers only what that file uses. UI and hardware calls do nothing; the clock
 * and the persistent storage are implemented by the test that controls them. */
#ifndef FASTFORGE_TEST_PEBBLE_H
#define FASTFORGE_TEST_PEBBLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define PERSIST_DATA_MAX_LENGTH 256
#define ARRAY_LENGTH(array) (sizeof(array) / sizeof((array)[0]))
#define APP_LOG(...) ((void)0)

/* Route the app's clock reads to the test's fake clock. */
#define time(unused) fake_time()
time_t fake_time(void);

bool persist_exists(uint32_t key);
int persist_read_data(uint32_t key, void *buffer, size_t size);
int persist_write_data(uint32_t key, const void *data, size_t size);

static inline int32_t persist_read_int(uint32_t key) {
  int32_t value = 0;
  persist_read_data(key, &value, sizeof(value));
  return value;
}
static inline int persist_write_int(uint32_t key, int32_t value) {
  return persist_write_data(key, &value, sizeof(value));
}
static inline bool persist_read_bool(uint32_t key) { return persist_read_int(key) != 0; }
static inline int persist_write_bool(uint32_t key, bool value) {
  return persist_write_int(key, value);
}

typedef struct AppTimer AppTimer;
typedef struct MenuLayer MenuLayer;
typedef struct {
  const uint32_t *durations;
  uint32_t num_segments;
} VibePattern;

static inline AppTimer *app_timer_register(uint32_t ms, void (*callback)(void *), void *data) {
  (void)ms;
  (void)callback;
  (void)data;
  return NULL;
}
static inline void app_timer_cancel(AppTimer *timer) { (void)timer; }
static inline void vibes_enqueue_custom_pattern(VibePattern pattern) { (void)pattern; }
static inline void light_enable_interaction(void) {}
static inline bool clock_is_24h_style(void) { return true; }

#endif
