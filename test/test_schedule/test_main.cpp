#include <unity.h>

#include <initializer_list>

#include "core/schedule.h"

namespace {

TimeZone berlin;
Config config;

// Berlin local time; `day` may overflow the month
uint32_t at(int month, int day, int hour, int minute, int second = 0) {
  return berlin.toUtc(2026, month, day, hour * 60 + minute) + second;
}

constexpr uint32_t kDelay = 300;  // of the wake after its slot when the random number is 0

uint32_t slotAt(int month, int day, int hour, int minute) {
  return at(month, day, hour, minute) + kDelay;
}

uint32_t next(uint32_t now, uint8_t failures = 0, uint32_t random = 0) {
  return nextUpdate(config, berlin, now, failures, random);
}

void test_next_regular_slot() {
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 8, 0), next(at(7, 1, 7, 0, 30)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 23, 0), next(at(7, 1, 22, 0, 30)));
}

void test_skips_wake_under_ten_minutes_away() {
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 8, 0), next(at(7, 1, 6, 58)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 8, 0), next(at(7, 1, 6, 55, 1)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 7, 0), next(at(7, 1, 6, 55)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 2, 6, 0), next(at(7, 1, 22, 56)));
}

void test_night() {
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 2, 6, 0), next(at(7, 1, 23, 0, 30)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 6, 0), next(at(7, 1, 3, 0)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(8, 1, 6, 0), next(at(7, 31, 23, 0, 30)));
  TEST_ASSERT_EQUAL_UINT32(berlin.toUtc(2027, 1, 1, 360) + kDelay, next(at(12, 31, 23, 0, 30)));
}

void test_retries_after_failures() {
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 7, 10, 30), next(at(7, 1, 7, 0, 30), 1));
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 7, 30, 30), next(at(7, 1, 7, 10, 30), 2));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 8, 0), next(at(7, 1, 7, 30, 30), 3));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 9, 0), next(at(7, 1, 8, 0, 30), 4));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 9, 0), next(at(7, 1, 8, 0, 30), 255));
}

void test_retry_never_later_than_regular_slot() {
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 8, 0), next(at(7, 1, 7, 45), 2));
  config.interval = 15;
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 7, 15), next(at(7, 1, 7, 0, 30), 2));
}

void test_retry_stays_inside_window() {
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 2, 6, 0), next(at(7, 1, 22, 56), 1));
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 22, 55), next(at(7, 1, 22, 45), 1));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 23, 0), next(at(7, 1, 22, 50), 1));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 2, 6, 0), next(at(7, 1, 23, 0, 30), 1));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 6, 0), next(at(7, 1, 3, 0), 1));
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 6, 5), next(at(7, 1, 5, 55), 1));
}

void test_changeover_nights() {
  // Spring: 23:00 to 06:00 lasts 6 hours. Autumn: 8 hours.
  TEST_ASSERT_EQUAL_UINT32(1774735200 + 6 * 3600 + kDelay, next(1774735200));  // 2026-03-28 22:00 UTC
  TEST_ASSERT_EQUAL_UINT32(1792875600 + 8 * 3600 + kDelay, next(1792875600));  // 2026-10-24 21:00 UTC
  TEST_ASSERT_EQUAL_INT(6, berlin.toLocal(next(1774735200)).hour);
  TEST_ASSERT_EQUAL_INT(6, berlin.toLocal(next(1792875600)).hour);
}

void test_always_moves_forward_around_the_clock() {
  config.firstUpdate = 10;
  config.lastUpdate = 1439;
  config.interval = 45;
  for (const uint32_t start : {at(3, 28, 12, 0), at(10, 24, 12, 0)}) {
    for (uint32_t now = start; now < start + 2 * 86400; now += 60) {
      for (uint8_t failures = 0; failures < 4; ++failures) {
        const uint32_t wake = next(now, failures);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(now + 600, wake);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(now + 3 * 3600, wake);
      }
    }
  }
}

void test_slots_are_delayed_by_five_to_eight_minutes() {
  const uint32_t now = at(7, 1, 7, 2);
  const uint32_t slot = at(7, 1, 8, 0);
  TEST_ASSERT_EQUAL_UINT32(slot + 300, next(now, 0, 0));
  TEST_ASSERT_EQUAL_UINT32(slot + 479, next(now, 0, 179));
  TEST_ASSERT_EQUAL_UINT32(slot + 300, next(now, 0, 180));
  TEST_ASSERT_UINT32_WITHIN(90, slot + 390, next(now, 0, UINT32_MAX));
}

void test_retries_are_not_delayed_unless_near_the_full_hour() {
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 7, 13), next(at(7, 1, 7, 3), 1, 100));
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 7, 58, 59), next(at(7, 1, 7, 48, 59), 1, 100));
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 8, 6, 40), next(at(7, 1, 7, 49), 1, 100));
  TEST_ASSERT_EQUAL_UINT32(at(7, 1, 8, 6, 40), next(at(7, 1, 7, 50), 1, 100));
}

// Everyone else fetches then, and the server is overloaded
void test_never_at_the_full_hour() {
  for (const uint16_t interval : {15, 19, 60}) {
    config.interval = interval;
    for (uint32_t now = at(7, 1, 0, 0); now < at(7, 2, 0, 0); now += 47) {
      for (uint8_t failures = 0; failures < 3; ++failures) {
        const uint32_t second = next(now, failures, now * 7919) % 3600;
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(300, second);
        TEST_ASSERT_LESS_THAN_UINT32(3540, second);
      }
    }
  }
}

void test_short_interval_uses_every_slot() {
  config.interval = 15;
  for (uint32_t random = 0; random < 180; ++random) {
    const uint32_t wake = next(at(7, 1, 7, 7, 59), 0, random);
    TEST_ASSERT_UINT32_WITHIN(90, at(7, 1, 7, 15) + 390, wake);
    TEST_ASSERT_UINT32_WITHIN(90, at(7, 1, 7, 30) + 390, next(wake, 0, 179 - random));
  }
}

void test_single_daily_update() {
  config.firstUpdate = config.lastUpdate = 7 * 60;
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 2, 7, 0), next(at(7, 1, 7, 0, 30)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 2, 7, 0), next(at(7, 1, 6, 56)));
}

void test_near_slot_is_kept_if_it_switches_to_tomorrow() {
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 20, 0), next(at(7, 1, 19, 55)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 20, 0), next(at(7, 1, 19, 59, 59)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 20, 0), next(at(7, 1, 19, 55), 1));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 21, 0), next(at(7, 1, 20, 0)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 20, 0), next(at(7, 1, 18, 56)));  // no switch at 19:00
}

void test_near_slot_is_kept_only_while_the_switch_is_ahead() {
  config.showTomorrowFrom = 19 * 60 + 56;
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 20, 0), next(at(7, 1, 19, 55)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 21, 0), next(at(7, 1, 19, 56)));
  config.showTomorrowFrom = 20 * 60 + 1;
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 21, 0), next(at(7, 1, 19, 56)));
}

void test_early_wake_counts_as_the_planned_time() {
  const uint32_t slot = at(7, 1, 20, 0);
  TEST_ASSERT_EQUAL_UINT32(slot, effectiveTime(slot, at(7, 1, 19, 59, 45)));
  TEST_ASSERT_EQUAL_UINT32(slot, effectiveTime(slot, at(7, 1, 19, 50, 1)));
  TEST_ASSERT_EQUAL_UINT32(slotAt(7, 1, 21, 0), next(effectiveTime(slot, at(7, 1, 19, 59, 45))));
}

void test_effective_time_is_otherwise_the_real_time() {
  const uint32_t slot = at(7, 1, 20, 0);
  TEST_ASSERT_EQUAL_UINT32(slot, effectiveTime(slot, slot));
  TEST_ASSERT_EQUAL_UINT32(slot + 30, effectiveTime(slot, slot + 30));
  TEST_ASSERT_EQUAL_UINT32(slot - 600, effectiveTime(slot, slot - 600));
  TEST_ASSERT_EQUAL_UINT32(slot, effectiveTime(0, slot));    // nothing planned
  TEST_ASSERT_EQUAL_UINT32(slot, effectiveTime(700, slot));  // planned before the clock was set
}

void test_failures_in_a_row_are_counted() {
  TEST_ASSERT_EQUAL_UINT8(1, countFailures(0, true, true, false));
  TEST_ASSERT_EQUAL_UINT8(3, countFailures(2, true, true, false));
  TEST_ASSERT_EQUAL_UINT8(255, countFailures(255, true, true, false));
}

void test_success_resets_the_failures() {
  TEST_ASSERT_EQUAL_UINT8(0, countFailures(2, false, true, false));
  TEST_ASSERT_EQUAL_UINT8(0, countFailures(2, false, false, false));
}

void test_failures_do_not_carry_over_to_the_next_day() {
  TEST_ASSERT_EQUAL_UINT8(1, countFailures(5, true, true, true));
}

void test_failed_manual_update_does_not_count() {
  TEST_ASSERT_EQUAL_UINT8(0, countFailures(0, true, false, false));
  TEST_ASSERT_EQUAL_UINT8(2, countFailures(2, true, false, false));
}

void test_sync_is_due_without_a_clock_or_an_earlier_sync() {
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, 0, false, 700));
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, at(7, 1, 6, 0), false, 700));
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, 600, false, 700));  // a server sent nonsense
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, 0, true, at(7, 1, 6, 0)));
}

void test_sync_is_due_once_per_local_date() {
  TEST_ASSERT_FALSE(isNtpSyncDue(berlin, at(7, 1, 6, 0), true, at(7, 1, 7, 0)));
  TEST_ASSERT_FALSE(isNtpSyncDue(berlin, at(7, 1, 0, 0), true, at(7, 1, 23, 59)));
  TEST_ASSERT_FALSE(isNtpSyncDue(berlin, at(7, 1, 1, 30), true, at(7, 1, 2, 30)));  // UTC midnight
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, at(7, 1, 23, 59), true, at(7, 2, 0, 0)));
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, at(7, 1, 6, 0), true, at(8, 1, 6, 0)));
}

void test_sync_time_in_the_future_after_a_clock_correction() {
  TEST_ASSERT_FALSE(isNtpSyncDue(berlin, at(7, 1, 6, 0, 1), true, at(7, 1, 6, 0)));
  // Waiting for that date could take forever
  TEST_ASSERT_TRUE(isNtpSyncDue(berlin, at(7, 3, 6, 0), true, at(7, 1, 6, 0)));
}

void test_unusable_config_does_not_hang() {
  config = Config{};
  const uint32_t now = at(7, 1, 7, 0);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(now + 600, next(now));
  config.firstUpdate = 100;  // last before first: no slots at all
  TEST_ASSERT_EQUAL_UINT32(now + 3600 + kDelay, next(now));
}

void test_first_update_of_day() {
  TEST_ASSERT_TRUE(isFirstUpdateOfDay(berlin, 0, at(7, 1, 6, 0)));
  TEST_ASSERT_TRUE(isFirstUpdateOfDay(berlin, at(6, 30, 23, 0), at(7, 1, 6, 0)));
  TEST_ASSERT_FALSE(isFirstUpdateOfDay(berlin, at(7, 1, 6, 0), at(7, 1, 7, 0)));
  // The local date counts, not the UTC date
  TEST_ASSERT_TRUE(isFirstUpdateOfDay(berlin, at(7, 1, 23, 59), at(7, 2, 0, 1)));
  TEST_ASSERT_FALSE(isFirstUpdateOfDay(berlin, at(7, 1, 1, 30), at(7, 1, 2, 30)));
  // Same day of the month, one month later; new year; clock corrected backwards
  TEST_ASSERT_TRUE(isFirstUpdateOfDay(berlin, at(7, 1, 6, 0), at(8, 1, 6, 0)));
  TEST_ASSERT_TRUE(isFirstUpdateOfDay(berlin, at(12, 31, 23, 0), at(12, 32, 6, 0)));
  TEST_ASSERT_FALSE(isFirstUpdateOfDay(berlin, at(7, 2, 0, 1), at(7, 1, 23, 59)));
}

}  // namespace

void setUp() {
  TEST_ASSERT_TRUE(TimeZone::parse("CET-1CEST,M3.5.0,M10.5.0/3", berlin));
  config = Config{};
  config.firstUpdate = 6 * 60;
  config.lastUpdate = 23 * 60;
  config.interval = 60;
  config.showTomorrowFrom = 20 * 60;
}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_next_regular_slot);
  RUN_TEST(test_skips_wake_under_ten_minutes_away);
  RUN_TEST(test_night);
  RUN_TEST(test_retries_after_failures);
  RUN_TEST(test_retry_never_later_than_regular_slot);
  RUN_TEST(test_retry_stays_inside_window);
  RUN_TEST(test_changeover_nights);
  RUN_TEST(test_always_moves_forward_around_the_clock);
  RUN_TEST(test_slots_are_delayed_by_five_to_eight_minutes);
  RUN_TEST(test_retries_are_not_delayed_unless_near_the_full_hour);
  RUN_TEST(test_never_at_the_full_hour);
  RUN_TEST(test_short_interval_uses_every_slot);
  RUN_TEST(test_single_daily_update);
  RUN_TEST(test_near_slot_is_kept_if_it_switches_to_tomorrow);
  RUN_TEST(test_near_slot_is_kept_only_while_the_switch_is_ahead);
  RUN_TEST(test_early_wake_counts_as_the_planned_time);
  RUN_TEST(test_effective_time_is_otherwise_the_real_time);
  RUN_TEST(test_failures_in_a_row_are_counted);
  RUN_TEST(test_success_resets_the_failures);
  RUN_TEST(test_failures_do_not_carry_over_to_the_next_day);
  RUN_TEST(test_failed_manual_update_does_not_count);
  RUN_TEST(test_sync_is_due_without_a_clock_or_an_earlier_sync);
  RUN_TEST(test_sync_is_due_once_per_local_date);
  RUN_TEST(test_sync_time_in_the_future_after_a_clock_correction);
  RUN_TEST(test_unusable_config_does_not_hang);
  RUN_TEST(test_first_update_of_day);
  return UNITY_END();
}
