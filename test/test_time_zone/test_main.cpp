#include <unity.h>

#include <initializer_list>

#include "core/time_zone.h"

namespace {

constexpr char kBerlin[] = "CET-1CEST,M3.5.0,M10.5.0/3";
constexpr char kNewYork[] = "EST5EDT,M3.2.0,M11.1.0";
constexpr char kSydney[] = "AEST-10AEDT,M10.1.0,M4.1.0/3";

constexpr uint32_t kBerlinSpring = 1774746000;  // 2026-03-29 01:00 UTC
constexpr uint32_t kBerlinAutumn = 1792890000;  // 2026-10-25 01:00 UTC

TimeZone zoneFor(const char* posix) {
  TimeZone zone;
  TEST_ASSERT_TRUE_MESSAGE(TimeZone::parse(posix, zone), posix);
  return zone;
}

void assertLocal(const TimeZone& zone, uint32_t utc, int year, int month, int day, int weekday,
                 int hour, int minute, int second) {
  const CivilTime local = zone.toLocal(utc);
  TEST_ASSERT_EQUAL_INT(year, local.year);
  TEST_ASSERT_EQUAL_INT(month, local.month);
  TEST_ASSERT_EQUAL_INT(day, local.day);
  TEST_ASSERT_EQUAL_INT(weekday, local.weekday);
  TEST_ASSERT_EQUAL_INT(hour, local.hour);
  TEST_ASSERT_EQUAL_INT(minute, local.minute);
  TEST_ASSERT_EQUAL_INT(second, local.second);
}

void test_berlin_changeovers() {
  const TimeZone zone = zoneFor(kBerlin);
  TEST_ASSERT_EQUAL_INT32(3600, zone.offsetAt(kBerlinSpring - 1));
  TEST_ASSERT_EQUAL_INT32(7200, zone.offsetAt(kBerlinSpring));
  TEST_ASSERT_EQUAL_INT32(7200, zone.offsetAt(kBerlinAutumn - 1));
  TEST_ASSERT_EQUAL_INT32(3600, zone.offsetAt(kBerlinAutumn));
}

void test_berlin_local_time() {
  const TimeZone zone = zoneFor(kBerlin);
  assertLocal(zone, kBerlinSpring - 1, 2026, 3, 29, 0, 1, 59, 59);
  assertLocal(zone, kBerlinSpring, 2026, 3, 29, 0, 3, 0, 0);
  assertLocal(zone, kBerlinAutumn - 1, 2026, 10, 25, 0, 2, 59, 59);
  assertLocal(zone, kBerlinAutumn, 2026, 10, 25, 0, 2, 0, 0);
  assertLocal(zone, 1798758000, 2027, 1, 1, 5, 0, 0, 0);     // 2026-12-31 23:00 UTC
  assertLocal(zone, 1835440496, 2028, 2, 29, 2, 13, 34, 56);  // leap day
}

void test_new_york_changeovers() {
  const TimeZone zone = zoneFor(kNewYork);
  TEST_ASSERT_EQUAL_INT32(-18000, zone.offsetAt(1772953200 - 1));  // 2026-03-08 07:00 UTC
  TEST_ASSERT_EQUAL_INT32(-14400, zone.offsetAt(1772953200));
  TEST_ASSERT_EQUAL_INT32(-14400, zone.offsetAt(1793512800 - 1));  // 2026-11-01 06:00 UTC
  TEST_ASSERT_EQUAL_INT32(-18000, zone.offsetAt(1793512800));
}

void test_southern_hemisphere() {
  const TimeZone zone = zoneFor(kSydney);
  TEST_ASSERT_EQUAL_INT32(39600, zone.offsetAt(1768478400));      // January
  TEST_ASSERT_EQUAL_INT32(39600, zone.offsetAt(1775318400 - 1));  // 2026-04-04 16:00 UTC
  TEST_ASSERT_EQUAL_INT32(36000, zone.offsetAt(1775318400));
  TEST_ASSERT_EQUAL_INT32(36000, zone.offsetAt(1791043200 - 1));  // 2026-10-03 16:00 UTC
  TEST_ASSERT_EQUAL_INT32(39600, zone.offsetAt(1791043200));
}

void test_zones_without_daylight_saving() {
  TEST_ASSERT_EQUAL_INT32(19800, zoneFor("<+0530>-5:30").offsetAt(kBerlinSpring));
  TEST_ASSERT_EQUAL_INT32(10800, zoneFor("<+03>-3").offsetAt(kBerlinSpring));
  TEST_ASSERT_EQUAL_INT32(-12600, zoneFor("NST3:30").offsetAt(kBerlinSpring));
  TEST_ASSERT_EQUAL_INT32(0, zoneFor("UTC0").offsetAt(kBerlinSpring));
}

void test_unusual_rules_from_the_zone_database() {
  // Ireland: "daylight" time is winter time, one hour behind standard
  const TimeZone dublin = zoneFor("IST-1GMT0,M10.5.0,M3.5.0/1");
  TEST_ASSERT_EQUAL_INT32(0, dublin.offsetAt(kBerlinSpring - 1));
  TEST_ASSERT_EQUAL_INT32(3600, dublin.offsetAt(kBerlinSpring));
  TEST_ASSERT_EQUAL_INT32(3600, dublin.offsetAt(kBerlinAutumn - 1));
  TEST_ASSERT_EQUAL_INT32(0, dublin.offsetAt(kBerlinAutumn));
  // Greenland changes together with Europe, at a negative local time
  const TimeZone nuuk = zoneFor("<-02>2<-01>,M3.5.0/-1,M10.5.0/0");
  TEST_ASSERT_EQUAL_INT32(-7200, nuuk.offsetAt(kBerlinSpring - 1));
  TEST_ASSERT_EQUAL_INT32(-3600, nuuk.offsetAt(kBerlinSpring));
  TEST_ASSERT_EQUAL_INT32(-3600, nuuk.offsetAt(kBerlinAutumn - 1));
  TEST_ASSERT_EQUAL_INT32(-7200, nuuk.offsetAt(kBerlinAutumn));
  // Israel uses hours beyond 24, Lord Howe a half hour of daylight saving
  zoneFor("IST-2IDT,M3.4.4/26,M10.5.0");
  TEST_ASSERT_EQUAL_INT32(39600,
                          zoneFor("<+1030>-10:30<+11>-11,M10.1.0,M4.1.0").offsetAt(1768478400));
}

void test_rejects_invalid_rules() {
  const char* const invalid[] = {
      "",
      "Europe/Berlin",
      "CET",
      "CE-1",
      "CET-1CEST",  // no rules
      "CET-1CEST,M3.5.0",
      "CET-1CEST,M3.5.0,M10.5.0/3x",
      "CET-1CEST,M3.5.0,M10.5.0/3 ",
      " CET-1",
      "UTC0 ",
      "UTC25",
      "UTC1:60",
      "UTC1:",
      "CET-1CEST,M13.5.0,M10.5.0",
      "CET-1CEST,M3.6.0,M10.5.0",
      "CET-1CEST,M3.0.0,M10.5.0",
      "CET-1CEST,M3.5.7,M10.5.0",
      "CET-1CEST,M3.5.0/168,M10.5.0",
      "CET-1CEST,J60,J300",
      "<+03-3",
      "<>0",
      "UTC99999999999999999999",
  };
  for (const char* posix : invalid) {
    TimeZone zone = zoneFor(kBerlin);
    TEST_ASSERT_FALSE_MESSAGE(TimeZone::parse(posix, zone), posix);
    TEST_ASSERT_EQUAL_INT32_MESSAGE(7200, zone.offsetAt(kBerlinSpring), posix);  // untouched
  }
  TimeZone zone;
  TEST_ASSERT_FALSE(TimeZone::parse(nullptr, zone));
}

void test_to_utc_round_trip() {
  for (const char* posix : {kBerlin, kNewYork, kSydney, "<+0530>-5:30", "UTC0"}) {
    const TimeZone zone = zoneFor(posix);
    for (int day = 1; day <= 366; ++day) {
      const uint32_t utc = zone.toUtc(2026, 1, day, 12 * 60 + 34);
      const CivilTime local = zone.toLocal(utc);
      TEST_ASSERT_EQUAL_INT(12, local.hour);
      TEST_ASSERT_EQUAL_INT(34, local.minute);
      TEST_ASSERT_EQUAL_UINT32(utc, zone.toUtc(local.year, local.month, local.day, 12 * 60 + 34));
    }
  }
}

void test_to_utc_known_values() {
  const TimeZone zone = zoneFor(kBerlin);
  TEST_ASSERT_EQUAL_UINT32(1782907200, zone.toUtc(2026, 7, 1, 14 * 60));
  TEST_ASSERT_EQUAL_UINT32(1768478400, zone.toUtc(2026, 1, 15, 13 * 60));
}

void test_to_utc_day_overflow() {
  const TimeZone zone = zoneFor(kBerlin);
  TEST_ASSERT_EQUAL_UINT32(zone.toUtc(2026, 5, 1, 360), zone.toUtc(2026, 4, 31, 360));
  TEST_ASSERT_EQUAL_UINT32(zone.toUtc(2026, 3, 1, 360), zone.toUtc(2026, 2, 29, 360));
  TEST_ASSERT_EQUAL_UINT32(zone.toUtc(2027, 1, 1, 0), zone.toUtc(2026, 12, 32, 0));
}

void test_to_utc_on_changeover_days() {
  const TimeZone zone = zoneFor(kBerlin);
  // 23 and 25 hour days
  TEST_ASSERT_EQUAL_UINT32(23 * 3600, zone.toUtc(2026, 3, 30, 0) - zone.toUtc(2026, 3, 29, 0));
  TEST_ASSERT_EQUAL_UINT32(25 * 3600, zone.toUtc(2026, 10, 26, 0) - zone.toUtc(2026, 10, 25, 0));
  // 02:30 does not exist in spring: moved to 03:30. In autumn it is the first of the two.
  TEST_ASSERT_EQUAL_UINT32(kBerlinSpring + 1800, zone.toUtc(2026, 3, 29, 150));
  TEST_ASSERT_EQUAL_UINT32(kBerlinAutumn - 1800, zone.toUtc(2026, 10, 25, 150));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_berlin_changeovers);
  RUN_TEST(test_berlin_local_time);
  RUN_TEST(test_new_york_changeovers);
  RUN_TEST(test_southern_hemisphere);
  RUN_TEST(test_zones_without_daylight_saving);
  RUN_TEST(test_unusual_rules_from_the_zone_database);
  RUN_TEST(test_rejects_invalid_rules);
  RUN_TEST(test_to_utc_round_trip);
  RUN_TEST(test_to_utc_known_values);
  RUN_TEST(test_to_utc_day_overflow);
  RUN_TEST(test_to_utc_on_changeover_days);
  return UNITY_END();
}
