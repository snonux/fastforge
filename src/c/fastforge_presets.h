#ifndef FASTFORGE_PRESETS_H
#define FASTFORGE_PRESETS_H

#include <stdint.h>

/* Start New Fast menu order. Index 0 is the highlighted default on open.
 * Open-ended is first for one-Select reach; the 10s dev preset stays last. */
enum {
  PRESET_MENU_INDEX_OPEN = 0, /* count up, no goal and no alarm */
  PRESET_MENU_INDEX_16H = 1,
  PRESET_MENU_INDEX_18H = 2,
  PRESET_MENU_INDEX_20H = 3,
  PRESET_MENU_INDEX_24H = 4,
  PRESET_MENU_INDEX_26H = 5,
  PRESET_MENU_INDEX_28H = 6,
  PRESET_MENU_INDEX_30H = 7,
  PRESET_MENU_INDEX_36H = 8,
  PRESET_MENU_INDEX_10S = 9,  /* dev/test: fires alarm after 10 s */
  PRESET_MENU_ITEM_COUNT = 10
};

typedef enum {
  FF_PRESET_KIND_OPEN = 0,
  FF_PRESET_KIND_HOURS = 1,
  FF_PRESET_KIND_TEST_10S = 2
} FfPresetKind;

/* Target duration behind each preset, in whole hours; 0 marks a preset with
 * no fixed duration (Open-ended, and the dev 10s test). Display end-times,
 * accent colours, and timed starts all read this table. */
static const uint8_t FF_PRESET_TARGET_HOURS[PRESET_MENU_ITEM_COUNT] = {
  [PRESET_MENU_INDEX_OPEN] = 0,
  [PRESET_MENU_INDEX_16H] = 16,
  [PRESET_MENU_INDEX_18H] = 18,
  [PRESET_MENU_INDEX_20H] = 20,
  [PRESET_MENU_INDEX_24H] = 24,
  [PRESET_MENU_INDEX_26H] = 26,
  [PRESET_MENU_INDEX_28H] = 28,
  [PRESET_MENU_INDEX_30H] = 30,
  [PRESET_MENU_INDEX_36H] = 36,
  [PRESET_MENU_INDEX_10S] = 0
};

static const char *const FF_PRESET_TITLES[PRESET_MENU_ITEM_COUNT] = {
  [PRESET_MENU_INDEX_OPEN] = "Open ended",
  [PRESET_MENU_INDEX_16H] = "16 hours",
  [PRESET_MENU_INDEX_18H] = "18 hours",
  [PRESET_MENU_INDEX_20H] = "20 hours",
  [PRESET_MENU_INDEX_24H] = "24 hours",
  [PRESET_MENU_INDEX_26H] = "26 hours",
  [PRESET_MENU_INDEX_28H] = "28 hours",
  [PRESET_MENU_INDEX_30H] = "30 hours",
  [PRESET_MENU_INDEX_36H] = "36 hours",
  [PRESET_MENU_INDEX_10S] = "10 seconds"
};

static const char *const FF_PRESET_SUBTITLES[PRESET_MENU_ITEM_COUNT] = {
  [PRESET_MENU_INDEX_OPEN] = "No goal, count up",
  [PRESET_MENU_INDEX_16H] = "Beginner baseline",
  [PRESET_MENU_INDEX_18H] = "Moderate challenge",
  [PRESET_MENU_INDEX_20H] = "Aggressive cutting",
  [PRESET_MENU_INDEX_24H] = "OMAD extended",
  [PRESET_MENU_INDEX_26H] = "Long adaptation",
  [PRESET_MENU_INDEX_28H] = "Extended burn",
  [PRESET_MENU_INDEX_30H] = "Deep focus",
  [PRESET_MENU_INDEX_36H] = "Deep ketosis push",
  [PRESET_MENU_INDEX_10S] = "Dev: test goal alarm"
};

static inline FfPresetKind ff_preset_kind(int index) {
  if (index == PRESET_MENU_INDEX_OPEN) {
    return FF_PRESET_KIND_OPEN;
  }
  if (index == PRESET_MENU_INDEX_10S) {
    return FF_PRESET_KIND_TEST_10S;
  }
  return FF_PRESET_KIND_HOURS;
}

/* Timed preset goal in minutes. Meaningful only when kind is HOURS. */
static inline uint16_t ff_preset_target_minutes(int index) {
  return (uint16_t)FF_PRESET_TARGET_HOURS[index] * 60;
}

#endif
