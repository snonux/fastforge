#include "vendor/unity/src/unity.h"

#include "../src/c/fastforge_presets.h"

#include <string.h>

void test_preset_menu_dense_order_and_kinds(void) {
  TEST_ASSERT_EQUAL_INT(0, PRESET_MENU_INDEX_OPEN);
  TEST_ASSERT_EQUAL_INT(1, PRESET_MENU_INDEX_16H);
  TEST_ASSERT_EQUAL_INT(2, PRESET_MENU_INDEX_18H);
  TEST_ASSERT_EQUAL_INT(3, PRESET_MENU_INDEX_20H);
  TEST_ASSERT_EQUAL_INT(4, PRESET_MENU_INDEX_24H);
  TEST_ASSERT_EQUAL_INT(5, PRESET_MENU_INDEX_26H);
  TEST_ASSERT_EQUAL_INT(6, PRESET_MENU_INDEX_28H);
  TEST_ASSERT_EQUAL_INT(7, PRESET_MENU_INDEX_30H);
  TEST_ASSERT_EQUAL_INT(8, PRESET_MENU_INDEX_36H);
  TEST_ASSERT_EQUAL_INT(9, PRESET_MENU_INDEX_10S);
  TEST_ASSERT_EQUAL_INT(10, PRESET_MENU_ITEM_COUNT);

  TEST_ASSERT_EQUAL_INT(FF_PRESET_KIND_OPEN, ff_preset_kind(PRESET_MENU_INDEX_OPEN));
  TEST_ASSERT_EQUAL_INT(FF_PRESET_KIND_TEST_10S, ff_preset_kind(PRESET_MENU_INDEX_10S));
  TEST_ASSERT_EQUAL_INT(FF_PRESET_KIND_HOURS, ff_preset_kind(PRESET_MENU_INDEX_16H));
  TEST_ASSERT_EQUAL_INT(FF_PRESET_KIND_HOURS, ff_preset_kind(PRESET_MENU_INDEX_36H));
}

void test_preset_menu_titles_and_hours_match_full_sequence(void) {
  static const char *const expected_titles[PRESET_MENU_ITEM_COUNT] = {
    "Open ended", "16 hours", "18 hours", "20 hours", "24 hours",
    "26 hours", "28 hours", "30 hours", "36 hours", "10 seconds"
  };
  static const uint8_t expected_hours[PRESET_MENU_ITEM_COUNT] = {
    0, 16, 18, 20, 24, 26, 28, 30, 36, 0
  };

  for (int i = 0; i < PRESET_MENU_ITEM_COUNT; i++) {
    TEST_ASSERT_EQUAL_STRING(expected_titles[i], FF_PRESET_TITLES[i]);
    TEST_ASSERT_EQUAL_UINT8(expected_hours[i], FF_PRESET_TARGET_HOURS[i]);
  }

  TEST_ASSERT_EQUAL_STRING("No goal, count up",
                           FF_PRESET_SUBTITLES[PRESET_MENU_INDEX_OPEN]);
  TEST_ASSERT_EQUAL_STRING("Dev: test goal alarm",
                           FF_PRESET_SUBTITLES[PRESET_MENU_INDEX_10S]);
}

void test_preset_menu_timed_starts_use_shared_hours(void) {
  TEST_ASSERT_EQUAL_UINT16(16 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_16H));
  TEST_ASSERT_EQUAL_UINT16(18 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_18H));
  TEST_ASSERT_EQUAL_UINT16(20 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_20H));
  TEST_ASSERT_EQUAL_UINT16(24 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_24H));
  TEST_ASSERT_EQUAL_UINT16(26 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_26H));
  TEST_ASSERT_EQUAL_UINT16(28 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_28H));
  TEST_ASSERT_EQUAL_UINT16(30 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_30H));
  TEST_ASSERT_EQUAL_UINT16(36 * 60, ff_preset_target_minutes(PRESET_MENU_INDEX_36H));
}

void test_preset_menu_rejects_invalid_kinds_and_mismatches(void) {
  /* Negative: open-ended / 10s must not look like timed hour presets. */
  TEST_ASSERT_FALSE(ff_preset_kind(PRESET_MENU_INDEX_OPEN) == FF_PRESET_KIND_HOURS);
  TEST_ASSERT_FALSE(ff_preset_kind(PRESET_MENU_INDEX_10S) == FF_PRESET_KIND_HOURS);
  TEST_ASSERT_FALSE(ff_preset_kind(PRESET_MENU_INDEX_16H) == FF_PRESET_KIND_OPEN);
  TEST_ASSERT_EQUAL_UINT16(0, ff_preset_target_minutes(PRESET_MENU_INDEX_OPEN));
  TEST_ASSERT_EQUAL_UINT16(0, ff_preset_target_minutes(PRESET_MENU_INDEX_10S));

  /* Negative: first/last slots must not be swapped or mid-list hour labels. */
  TEST_ASSERT_FALSE(strcmp(FF_PRESET_TITLES[0], "16 hours") == 0);
  TEST_ASSERT_FALSE(strcmp(FF_PRESET_TITLES[0], "10 seconds") == 0);
  TEST_ASSERT_FALSE(strcmp(FF_PRESET_TITLES[PRESET_MENU_ITEM_COUNT - 1],
                           "Open ended") == 0);
  TEST_ASSERT_FALSE(strcmp(FF_PRESET_TITLES[PRESET_MENU_ITEM_COUNT - 1],
                           "36 hours") == 0);
  TEST_ASSERT_FALSE(PRESET_MENU_INDEX_OPEN == PRESET_MENU_INDEX_16H);
  TEST_ASSERT_FALSE(PRESET_MENU_INDEX_OPEN == PRESET_MENU_INDEX_10S);
}
