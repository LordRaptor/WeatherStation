#include <unity.h>

#include <initializer_list>

#include "core/battery.h"

void setUp() {}
void tearDown() {}

static void test_percent() {
  const int cases[][2] = {{0, 0},     {3300, 0},   {3400, 0},   {3450, 10}, {3680, 10}, {3740, 20},
                          {3765, 30}, {3790, 40},  {3830, 50},  {3870, 60}, {3920, 70}, {4000, 80},
                          {4100, 90}, {4199, 100}, {4200, 100}, {4400, 100}};
  for (const auto& entry : cases) TEST_ASSERT_EQUAL(entry[1], batteryPercent(entry[0]));
}

static void test_percent_never_falls_with_voltage() {
  int previous = 0;
  for (int millivolts = 2500; millivolts <= 4500; ++millivolts) {
    const int percent = batteryPercent(millivolts);
    TEST_ASSERT_GREATER_OR_EQUAL(previous, percent);
    TEST_ASSERT_LESS_OR_EQUAL(previous + 10, percent);
    TEST_ASSERT_EQUAL(0, percent % 10);
    previous = percent;
  }
  TEST_ASSERT_EQUAL(100, previous);
}

static void test_low_and_empty() {
  TEST_ASSERT_FALSE(isBatteryLow(3700, false));
  TEST_ASSERT_TRUE(isBatteryLow(3699, false));
  TEST_ASSERT_TRUE(isBatteryLow(3759, true));
  TEST_ASSERT_FALSE(isBatteryLow(3760, true));

  TEST_ASSERT_FALSE(isBatteryEmpty(3400, false));
  TEST_ASSERT_TRUE(isBatteryEmpty(3399, false));
  TEST_ASSERT_TRUE(isBatteryEmpty(3599, true));
  TEST_ASSERT_FALSE(isBatteryEmpty(3600, true));
}

static void test_unknown_voltage_is_no_warning() {
  for (const bool previous : {false, true}) {
    TEST_ASSERT_FALSE(isBatteryLow(0, previous));
    TEST_ASSERT_FALSE(isBatteryEmpty(0, previous));
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_percent);
  RUN_TEST(test_percent_never_falls_with_voltage);
  RUN_TEST(test_low_and_empty);
  RUN_TEST(test_unknown_voltage_is_no_warning);
  return UNITY_END();
}
