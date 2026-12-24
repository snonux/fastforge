/* Regression cover for the streak shown by an app that stays open.
 *
 * Streaks are counted in UTC days, but the refresh on each tick used to wait for
 * local midnight. Outside UTC an open app therefore kept showing an expired
 * streak for hours, while a relaunch already showed 0. These tests run the real
 * fastforge_core.c on a fake clock and fake persistent storage, and compare the
 * open app with a relaunched one. */

#define _POSIX_C_SOURCE 200809L /* setenv(), tzset() */

#include "vendor/unity/src/unity.h"

#include "fastforge_internal.h"

#include <stdlib.h>
#include <string.h>

/* 2027-01-15 00:00 in UTC, and at UTC+2 (Europe/Sofia in winter). */
#define UTC_MIDNIGHT ((time_t)1799971200)
#define LOCAL_MIDNIGHT (UTC_MIDNIGHT - 2 * 3600)

static time_t s_clock;
static time_t s_seconds_per_clock_read;
static struct {
  size_t size;
  uint8_t bytes[PERSIST_DATA_MAX_LENGTH];
} s_storage[KEY_HISTORY_CHUNK_BASE + HISTORY_CHUNK_COUNT];

time_t fake_time(void) {
  const time_t now = s_clock;
  s_clock += s_seconds_per_clock_read;
  return now;
}

bool persist_exists(uint32_t key) { return s_storage[key].size > 0; }

int persist_read_data(uint32_t key, void *buffer, size_t size) {
  const size_t count = size < s_storage[key].size ? size : s_storage[key].size;
  memcpy(buffer, s_storage[key].bytes, count);
  return (int)count;
}

int persist_write_data(uint32_t key, const void *data, size_t size) {
  memcpy(s_storage[key].bytes, data, size);
  s_storage[key].size = size;
  return (int)size;
}

/* Hooks into the other app modules that fastforge_core.c links against. */
void sort_history_by_end_time(void) {}
void history_menu_reload(void) {}
void show_goal_reached_window(void) {}
void refresh_all_ui_state(void) {}

typedef struct {
  uint16_t at_launch;  /* streak right after launch */
  bool refreshed;      /* whether the tick recalculated it */
  uint16_t after_tick; /* streak the open app shows after the tick */
  uint16_t relaunched; /* streak a relaunch shows at the same moment */
} StreakObservation;

/* Launch at `launch`, tick once at `tick`, then relaunch. The only fast ended one
 * second before the UTC day preceding UTC_MIDNIGHT, so its streak expires exactly
 * at UTC_MIDNIGHT. */
static StreakObservation observe_streak(time_t launch, time_t tick,
                                        time_t seconds_per_clock_read) {
  StreakObservation seen;

  setenv("TZ", "EET-2", 1); /* POSIX form: works without installed tzdata */
  tzset();
  history_count = 1;
  history[0] = (FastEntry){.start_time = UTC_MIDNIGHT - 2 * 86400,
                           .end_time = UTC_MIDNIGHT - 86401};
  save_all_data();

  s_clock = launch;
  s_seconds_per_clock_read = seconds_per_clock_read;
  load_all_data();
  seen.at_launch = streak_data.current_streak;

  s_clock = tick;
  s_seconds_per_clock_read = 0;
  seen.refreshed = refresh_streak_if_day_changed();
  seen.after_tick = streak_data.current_streak;

  load_all_data();
  seen.relaunched = streak_data.current_streak;

  setenv("TZ", "UTC", 1); /* the other tests build timestamps with mktime() */
  tzset();
  return seen;
}

void test_open_app_drops_expired_streak_at_utc_midnight(void) {
  const StreakObservation seen = observe_streak(UTC_MIDNIGHT - 1, UTC_MIDNIGHT + 1, 0);

  TEST_ASSERT_EQUAL_UINT16(1, seen.at_launch);
  TEST_ASSERT_EQUAL_UINT16(0, seen.relaunched);
  TEST_ASSERT_EQUAL_UINT16_MESSAGE(seen.relaunched, seen.after_tick,
                                   "open app differs from relaunch");
  TEST_ASSERT_TRUE(seen.refreshed);
}

/* Local midnight does not end a streak day, so there is nothing to refresh. */
void test_open_app_ignores_local_midnight(void) {
  const StreakObservation seen = observe_streak(LOCAL_MIDNIGHT - 1, LOCAL_MIDNIGHT + 1, 0);

  TEST_ASSERT_EQUAL_UINT16(1, seen.relaunched);
  TEST_ASSERT_EQUAL_UINT16(seen.relaunched, seen.after_tick);
  TEST_ASSERT_FALSE(seen.refreshed);
}

/* UTC midnight passes during the launch itself, between two clock reads. The next
 * tick must still notice that the streak was calculated for the previous day. */
void test_open_app_drops_streak_calculated_just_before_utc_midnight(void) {
  const StreakObservation seen = observe_streak(UTC_MIDNIGHT - 1, UTC_MIDNIGHT + 1, 1);

  TEST_ASSERT_EQUAL_UINT16(1, seen.at_launch);
  TEST_ASSERT_EQUAL_UINT16(0, seen.relaunched);
  TEST_ASSERT_EQUAL_UINT16_MESSAGE(seen.relaunched, seen.after_tick,
                                   "open app differs from relaunch");
}
