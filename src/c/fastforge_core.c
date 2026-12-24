#include "fastforge_internal.h"

#include <string.h>

FastEntry history[MAX_FASTS];
int history_count = 0;
FastEntry current_fast = {0};
uint16_t global_target_minutes = DEFAULT_TARGET_MINUTES;
uint16_t global_min_fast_minutes = DEFAULT_MIN_FAST_MINUTES;
bool developer_mode_enabled = false;
StreakData streak_data = {0};
AppTimer *alarm_timer = NULL;
time_t target_time = 0;

#ifdef DEBUG
bool s_fake_time_enabled = false;
int32_t s_fake_time_offset_seconds = 0;
int32_t s_current_fast_origin_offset_seconds = 0;
#endif

/* UTC day number that streak_data was last calculated for. */
static time_t s_last_streak_refresh_day = 0;
static const uint32_t s_alarm_vibe[] = {200, 100, 200, 100, 400, 100, 200};
static VibePattern s_alarm_pattern = {
  .durations = s_alarm_vibe,
  .num_segments = ARRAY_LENGTH(s_alarm_vibe),
};

static int clamp_history_count(int value) {
  if (value < 0) {
    return 0;
  }
  if (value > MAX_FASTS) {
    return MAX_FASTS;
  }
  return value;
}

static void normalize_loaded_data(void) {
  if (global_target_minutes == 0) {
    global_target_minutes = DEFAULT_TARGET_MINUTES;
  }
  if (global_min_fast_minutes > MAX_MIN_FAST_MINUTES) {
    global_min_fast_minutes = DEFAULT_MIN_FAST_MINUTES;
  }

  /* target_minutes == 0 on a running fast always means "open-ended" —
   * fast_start() resolves a real target before saving, and only
   * fast_start_open_ended() persists 0 on purpose. Coercing it to
   * global_target_minutes here (as this used to do) silently turned an
   * open-ended fast back into a countdown fast on the next app launch. */

  if (current_fast.end_time != 0 && current_fast.end_time < current_fast.start_time) {
    current_fast.end_time = 0;
  }
}

#ifdef DEBUG
time_t fastforge_now(void) {
  return time(NULL) + (s_fake_time_enabled ? s_fake_time_offset_seconds : 0);
}
#else
time_t fastforge_now(void) {
  return time(NULL);
}
#endif

/* Reads the clock only once: if UTC midnight passed between two reads, the new
 * day would be remembered for a streak calculated for the old one, and the
 * expired streak would stay on screen for another day. */
void recompute_streak_data_for_today(void) {
  const time_t now = fastforge_now();
  fastforge_streak_recompute(history, history_count, now, &streak_data);
  s_last_streak_refresh_day = utc_day_number(now);
}

/* Called on every tick, so that an open app drops an expired streak at the same
 * moment a relaunch would. Streaks are counted in UTC days, so the refresh has to
 * follow the UTC day as well: waiting for local midnight left the expired streak
 * on screen for hours outside UTC. */
bool refresh_streak_if_day_changed(void) {
  const time_t today = utc_day_number(fastforge_now());
  if (today < 0 || today == s_last_streak_refresh_day) {
    return false;
  }

  recompute_streak_data_for_today();
  save_all_data();
  return true;
}

/* Persist the history array in chunks of at most PERSIST_DATA_MAX_LENGTH bytes.
 *
 * A single persist value cannot exceed 256 bytes, and persist_write_data()
 * fails outright rather than truncating. Writing the whole array under one key
 * therefore stopped working once the 6th fast was completed: the blob stayed
 * stale while KEY_HISTORY_COUNT kept growing, so the next launch saw a size
 * mismatch and wiped the entire history.
 *
 * Chunks past history_count may still hold entries from a longer history. They
 * are never read (loading stops at history_count) and are overwritten as the
 * history grows again, so deleting them on every save would be wasted work. */
static void save_history_entries(void) {
  for (int chunk = 0; chunk < HISTORY_CHUNK_COUNT; chunk++) {
    const int count = history_chunk_entry_count(history_count, chunk);
    if (count == 0) {
      break;
    }
    persist_write_data(KEY_HISTORY_CHUNK_BASE + chunk,
                       &history[chunk * HISTORY_ENTRIES_PER_CHUNK],
                       sizeof(FastEntry) * (size_t)count);
  }
}

void save_all_data(void) {
  persist_write_int(KEY_HISTORY_COUNT, history_count);
  save_history_entries();
  persist_write_data(KEY_CURRENT_FAST, &current_fast, sizeof(FastEntry));
  persist_write_int(KEY_TARGET_MIN, global_target_minutes);
  persist_write_int(KEY_MIN_FAST_MIN, global_min_fast_minutes);
  persist_write_data(KEY_STREAK_DATA, &streak_data, sizeof(StreakData));
  persist_write_bool(KEY_DEV_MODE, developer_mode_enabled);
#ifdef DEBUG
  persist_write_int(KEY_DEBUG_FAKE_OFFSET, s_fake_time_offset_seconds);
  persist_write_int(KEY_DEBUG_FAST_ORIGIN, s_current_fast_origin_offset_seconds);
#endif
}

static void reset_loaded_data(void) {
  history_count = 0;
  memset(history, 0, sizeof(history));
  memset(&current_fast, 0, sizeof(current_fast));
  global_target_minutes = DEFAULT_TARGET_MINUTES;
  developer_mode_enabled = false;
  memset(&streak_data, 0, sizeof(streak_data));
#ifdef DEBUG
  s_fake_time_enabled = false;
  s_fake_time_offset_seconds = 0;
  s_current_fast_origin_offset_seconds = 0;
#endif
}

/* Read back the chunks written by save_history_entries(). Returns false if any
 * chunk is missing or shorter than expected, so the caller can fall back to the
 * legacy layout or start from an empty history. */
static bool load_history_chunks(void) {
  for (int chunk = 0; chunk < HISTORY_CHUNK_COUNT; chunk++) {
    const int count = history_chunk_entry_count(history_count, chunk);
    if (count == 0) {
      break;
    }
    const uint32_t key = KEY_HISTORY_CHUNK_BASE + chunk;
    const int expected_size = (int)(sizeof(FastEntry) * (size_t)count);
    if (!persist_exists(key) ||
        persist_read_data(key, &history[chunk * HISTORY_ENTRIES_PER_CHUNK],
                          expected_size) != expected_size) {
      return false;
    }
  }
  return true;
}

/* Migrate a history written by app <= 1.1, which stored the whole array under
 * the single KEY_HISTORY_DATA key. Only the entries that fitted into one
 * persist value were ever really stored, so recover those and drop the rest;
 * the next save_all_data() rewrites everything in the chunked layout. */
static bool load_legacy_history(void) {
  if (!persist_exists(KEY_HISTORY_DATA)) {
    return false;
  }
  if (history_count > HISTORY_ENTRIES_PER_CHUNK) {
    history_count = HISTORY_ENTRIES_PER_CHUNK;
  }
  const int expected_size = (int)(sizeof(FastEntry) * (size_t)history_count);
  return persist_read_data(KEY_HISTORY_DATA, history, expected_size) == expected_size;
}

static void load_persisted_history(void) {
  if (history_count <= 0) {
    return;
  }
  if (load_history_chunks() || load_legacy_history()) {
    return;
  }
  history_count = 0;
  memset(history, 0, sizeof(history));
}

static void load_persisted_base_data(void) {
  if (persist_exists(KEY_HISTORY_COUNT)) {
    history_count = clamp_history_count(persist_read_int(KEY_HISTORY_COUNT));
  }
  load_persisted_history();
  if (persist_exists(KEY_CURRENT_FAST)) {
    const int read_size = persist_read_data(KEY_CURRENT_FAST, &current_fast, sizeof(FastEntry));
    if (read_size != (int)sizeof(FastEntry)) {
      memset(&current_fast, 0, sizeof(current_fast));
    }
  }
  if (persist_exists(KEY_TARGET_MIN)) {
    const int read_target = persist_read_int(KEY_TARGET_MIN);
    if (read_target > 0 && read_target <= UINT16_MAX) {
      global_target_minutes = (uint16_t)read_target;
    }
  }
  if (persist_exists(KEY_MIN_FAST_MIN)) {
    const int read_min = persist_read_int(KEY_MIN_FAST_MIN);
    if (read_min >= 0 && read_min <= UINT16_MAX) {
      global_min_fast_minutes = (uint16_t)read_min;
    }
  }
  if (persist_exists(KEY_STREAK_DATA)) {
    const int read_size = persist_read_data(KEY_STREAK_DATA, &streak_data, sizeof(StreakData));
    if (read_size != (int)sizeof(StreakData)) {
      memset(&streak_data, 0, sizeof(streak_data));
    }
  }
  if (persist_exists(KEY_DEV_MODE)) {
    developer_mode_enabled = persist_read_bool(KEY_DEV_MODE);
  }
}

static void load_persisted_debug_data(void) {
#ifdef DEBUG
  if (persist_exists(KEY_DEBUG_FAKE_OFFSET)) {
    s_fake_time_offset_seconds = persist_read_int(KEY_DEBUG_FAKE_OFFSET);
    s_fake_time_enabled = s_fake_time_offset_seconds != 0;
  }
  if (persist_exists(KEY_DEBUG_FAST_ORIGIN)) {
    s_current_fast_origin_offset_seconds = persist_read_int(KEY_DEBUG_FAST_ORIGIN);
  }
#endif
}

static void finish_loaded_data(void) {
  normalize_loaded_data();
  recompute_streak_data_for_today();
}

void load_all_data(void) {
  reset_loaded_data();
  load_persisted_base_data();
  load_persisted_debug_data();
  finish_loaded_data();
}

bool fast_is_running(void) {
  return current_fast.start_time != 0;
}

void format_entry_datetime(time_t timestamp, char *buffer, size_t size) {
  if (!buffer || size == 0) {
    return;
  }
  if (timestamp <= 0) {
    snprintf(buffer, size, "--");
    return;
  }

  struct tm *tm_info = localtime(&timestamp);
  if (!tm_info) {
    snprintf(buffer, size, "--");
    return;
  }
  strftime(buffer, size, "%b %d %H:%M", tm_info);
}

#if FASTFORGE_SHOW_GOAL_CLOCK
/* Render `timestamp` as a wall-clock time relative to `reference`, e.g. "14:30"
 * (or "2:30 PM" on watches configured for 12-hour time). The weekday is
 * prepended ("Tue 14:30") when the two fall on different calendar days, so a
 * fast that finishes after midnight is not mistaken for one finishing today. */
void format_clock_time(time_t timestamp, time_t reference, char *buffer, size_t size) {
  if (!buffer || size == 0) {
    return;
  }
  if (timestamp <= 0) {
    snprintf(buffer, size, "--");
    return;
  }

  struct tm *tm_info = localtime(&timestamp);
  if (!tm_info) {
    snprintf(buffer, size, "--");
    return;
  }
  /* localtime() hands back a shared static struct, so copy before calling it
   * again for the reference timestamp below. */
  struct tm target_tm = *tm_info;

  bool same_day = false;
  tm_info = localtime(&reference);
  if (tm_info) {
    same_day = (tm_info->tm_year == target_tm.tm_year &&
                tm_info->tm_yday == target_tm.tm_yday);
  }

  /* 24-hour watches get the conventional zero-padded "09:05"; 12-hour ones drop
   * the padding ("9:05 PM") to keep the rendered line as short as possible. */
  int hour = target_tm.tm_hour;
  const char *suffix = "";
  bool pad_hour = true;
  if (!clock_is_24h_style()) {
    suffix = (hour < 12) ? " AM" : " PM";
    hour %= 12;
    if (hour == 0) {
      hour = 12;
    }
    pad_hour = false;
  }

  /* Weekday names packed into one string instead of a pointer table, and the
   * time assembled by hand rather than via strftime — both keep code and data
   * footprint down on the tighter platforms. */
  static const char weekday_names[] = "SunMonTueWedThuFriSat";
  char day_prefix[5] = "";
  if (!same_day && target_tm.tm_wday >= 0 && target_tm.tm_wday < 7) {
    memcpy(day_prefix, &weekday_names[target_tm.tm_wday * 3], 3);
    day_prefix[3] = ' ';
  }

  snprintf(buffer, size, pad_hour ? "%s%02d:%02d%s" : "%s%d:%02d%s",
           day_prefix, hour, target_tm.tm_min, suffix);
}
#endif /* FASTFORGE_SHOW_GOAL_CLOCK */

void update_max_stage_if_needed(time_t elapsed_seconds) {
  if (!fast_is_running()) {
    return;
  }

  uint8_t stage_level = stage_level_for_elapsed(elapsed_seconds);
  if (stage_level > current_fast.max_stage_reached) {
    current_fast.max_stage_reached = stage_level;
    save_all_data();
  }
}

bool running_current_fast_is_at_target(time_t now) {
  return running_fast_is_at_target(&current_fast, now);
}

static void append_history_entry(const FastEntry *entry) {
  if (!entry) {
    return;
  }

  if (history_count < MAX_FASTS) {
    history[history_count++] = *entry;
    return;
  }

  memmove(&history[0], &history[1], sizeof(FastEntry) * (MAX_FASTS - 1));
  history[MAX_FASTS - 1] = *entry;
}

/* Remove history[index], shift tail entries down, and persist the change. */
bool history_delete_entry(int index) {
  if (index < 0 || index >= history_count) {
    return false;
  }

  int entries_after = history_count - index - 1;
  if (entries_after > 0) {
    memmove(&history[index], &history[index + 1], sizeof(FastEntry) * (size_t)entries_after);
  }
  history_count--;
  memset(&history[history_count], 0, sizeof(FastEntry));

  recompute_streak_data_for_today();
  save_all_data();
  history_menu_reload();
  APP_LOG(APP_LOG_LEVEL_INFO, "Deleted history entry %d, history_count=%d", index, history_count);
  return true;
}

static uint16_t resolve_target_minutes(uint16_t preset_target_minutes) {
  if (preset_target_minutes > 0) {
    return preset_target_minutes;
  }
  if (global_target_minutes == 0) {
    global_target_minutes = DEFAULT_TARGET_MINUTES;
  }
  return global_target_minutes;
}

static void alarm_callback(void *data);

void schedule_alarm_if_needed(void) {
  if (alarm_timer) {
    app_timer_cancel(alarm_timer);
    alarm_timer = NULL;
  }

  if (!fast_is_running() || current_fast.target_minutes == 0) {
    target_time = 0;
    return;
  }

  target_time = current_fast.start_time + (time_t)current_fast.target_minutes * 60;
  time_t now = fastforge_now();
  if (target_time <= now) {
    alarm_callback(NULL);
    return;
  }

  uint32_t ms_until_alarm = (uint32_t)(target_time - now) * 1000;
  alarm_timer = app_timer_register(ms_until_alarm, alarm_callback, NULL);
}

/* Begin a fast with an already-resolved target. A target of 0 marks an
 * open-ended fast: schedule_alarm_if_needed() then registers no alarm and the
 * UI counts up instead of down. */
static bool begin_fast(uint16_t target_minutes) {
  if (fast_is_running()) {
    return false;
  }

  current_fast.start_time = fastforge_now();
  current_fast.end_time = 0;
  current_fast.target_minutes = target_minutes;
  memset(current_fast.note, 0, sizeof(current_fast.note));
  current_fast.max_stage_reached = 0;
#ifdef DEBUG
  s_current_fast_origin_offset_seconds = s_fake_time_enabled ? s_fake_time_offset_seconds : 0;
#endif
  save_all_data();
  schedule_alarm_if_needed();
  APP_LOG(APP_LOG_LEVEL_INFO, "Started fast at %ld target=%u",
          (long)current_fast.start_time, current_fast.target_minutes);
  return true;
}

bool fast_start(uint16_t preset_target_minutes) {
  return begin_fast(resolve_target_minutes(preset_target_minutes));
}

/* Open-ended fast: no goal, no alarm — the user stops it whenever they like. */
bool fast_start_open_ended(void) {
  return begin_fast(0);
}

bool fast_stop(void) {
  if (!fast_is_running()) {
    return false;
  }

  FastEntry completed = current_fast;
  completed.end_time = fastforge_now();
  if (completed.end_time < completed.start_time) {
    completed.end_time = completed.start_time;
  }
  time_t duration = completed.end_time - completed.start_time;
  /* Fasts shorter than the configured minimum are discarded instead of
   * polluting history (e.g. an accidental start/stop). A threshold of 0
   * keeps every fast. */
  bool stored = true;
  if (global_min_fast_minutes > 0 &&
      duration < (time_t)global_min_fast_minutes * 60) {
    stored = false;
  }
  if (stored) {
    append_history_entry(&completed);
    sort_history_by_end_time();
    recompute_streak_data_for_today();
  }
  memset(&current_fast, 0, sizeof(current_fast));
#ifdef DEBUG
  s_current_fast_origin_offset_seconds = 0;
#endif
  if (alarm_timer) {
    app_timer_cancel(alarm_timer);
    alarm_timer = NULL;
  }
  target_time = 0;
  save_all_data();
  history_menu_reload();
  APP_LOG(APP_LOG_LEVEL_INFO, "Stopped fast (duration=%lds) %s history_count=%d",
          (long)duration, stored ? "saved" : "discarded (below minimum)",
          history_count);
  return true;
}

/* Restore the most-recently completed fast as the running fast.
 * Removes the last history entry, sets it as current_fast with end_time=0,
 * and reschedules the alarm.  Acts as an "undo stop". */
bool fast_resume_last(void) {
  if (fast_is_running() || history_count <= 0) {
    return false;
  }

  current_fast = history[history_count - 1];
  current_fast.end_time = 0;                  /* mark as running again */
  history_count--;
  memset(&history[history_count], 0, sizeof(FastEntry));

  recompute_streak_data_for_today();
  save_all_data();
  schedule_alarm_if_needed();
  APP_LOG(APP_LOG_LEVEL_INFO, "Resumed last fast: start=%ld target=%u",
          (long)current_fast.start_time, current_fast.target_minutes);
  return true;
}

/* Cancel discards the running fast without recording it in history. */
bool fast_cancel(void) {
  if (!fast_is_running()) {
    return false;
  }

  memset(&current_fast, 0, sizeof(current_fast));
#ifdef DEBUG
  s_current_fast_origin_offset_seconds = 0;
#endif
  if (alarm_timer) {
    app_timer_cancel(alarm_timer);
    alarm_timer = NULL;
  }
  target_time = 0;
  save_all_data();
  APP_LOG(APP_LOG_LEVEL_INFO, "Cancelled fast (not saved to history)");
  return true;
}

static void alarm_callback(void *data) {
  (void)data;
  alarm_timer = NULL;
  target_time = 0;
  vibes_enqueue_custom_pattern(s_alarm_pattern);
  light_enable_interaction();
  show_goal_reached_window();
  refresh_all_ui_state();
}

void fastforge_force_goal_alarm(void) {
  alarm_callback(NULL);
}

/* Override the scheduled alarm to fire after the given number of seconds.
 * Used by the 10-second dev preset to bypass the per-minute granularity of
 * target_minutes without touching the FastEntry data model. */
void fastforge_reschedule_alarm_for_seconds(uint32_t seconds) {
  if (alarm_timer) {
    app_timer_cancel(alarm_timer);
    alarm_timer = NULL;
  }
  target_time = fastforge_now() + (time_t)seconds;
  alarm_timer = app_timer_register(seconds * 1000, alarm_callback, NULL);
}
