#include <unity.h>

#include <cstring>
#include <string>

#include "../test_open_meteo/fixtures.h"
#include "core/open_meteo.h"
#include "core/views.h"

static constexpr uint32_t kHour = 3600;
static constexpr uint32_t kDay = 24 * kHour;

static TimeZone zone;
static Config config;
static Forecast forecast;
static WeatherView view;

// Friday 9 October 2026, 00:00 in Berlin
static uint32_t friday() { return zone.toUtc(2026, 10, 9, 0); }
static uint32_t at(int hour, int minute = 0) { return friday() + hour * kHour + minute * 60; }

// Like the API: six blocks of 24 hours from `start`, also across a daylight saving change.
static void makeForecast(uint32_t start, uint32_t fetchedAt) {
  memset(&forecast, 0, sizeof(forecast));
  forecast.fetchedAt = fetchedAt;
  forecast.current = {41, 9, 2, 18, true};
  forecast.firstHour = start;
  forecast.hourCount = 144;
  for (int i = 0; i < 144; ++i) {
    // Day in the hundreds of tenths, hour in the units: day 1, 15:00 is 25 degrees
    forecast.hours[i] = {static_cast<int16_t>((i / 24) * 100 + (i % 24) * 10), 0, 0, 3, 5, 60, 20, 0, 10200};
  }
  forecast.dayCount = 6;
  for (int i = 0; i < 6; ++i) {
    forecast.days[i] = {start + i * kDay, static_cast<int16_t>(120 + i * 10),
                        static_cast<int16_t>(30 + i * 10), 3, 5, 0, 0};
  }
}

// `nextUpdate` 0 = already due
static bool build(uint32_t now, bool lastFetchFailed = false, uint32_t nextUpdate = 0) {
  memset(&view, 0, sizeof(view));
  return buildWeatherView(forecast, config, zone, now, nextUpdate, lastFetchFailed, view);
}

static void assertIcon(Icon expected, Icon actual) {
  TEST_ASSERT_EQUAL(static_cast<int>(expected), static_cast<int>(actual));
}

// Hours are local to day 0 of the forecast; 24 and more is tomorrow.
static void setRain(int fromHour, int endHour, uint8_t probability = 80, uint8_t code = 61) {
  for (int hour = fromHour; hour < endHour; ++hour) {
    forecast.hours[hour].rainProbability = probability;
    forecast.hours[hour].weatherCode = code;
  }
}

void setUp() {
  TEST_ASSERT_TRUE(TimeZone::parse("CET-1CEST,M3.5.0,M10.5.0/3", zone));
  memset(&config, 0, sizeof(config));
  config.firstUpdate = 6 * 60;
  config.lastUpdate = 23 * 60;
  config.interval = 60;
  config.showTomorrowFrom = 20 * 60;
  makeForecast(friday(), at(7));
}
void tearDown() {}

// --- Icons ---

static void test_icon_for_every_wmo_code() {
  const struct {
    uint8_t code;
    Icon icon;
  } cases[] = {
      {0, Icon::Clear},
      {1, Icon::Clear},
      {2, Icon::PartlyCloudy},
      {3, Icon::Overcast},
      {45, Icon::Fog},
      {48, Icon::Fog},
      {51, Icon::Drizzle},
      {53, Icon::Drizzle},
      {55, Icon::Drizzle},
      {56, Icon::FreezingRain},
      {57, Icon::FreezingRain},
      {61, Icon::Rain},
      {63, Icon::Rain},
      {65, Icon::HeavyRain},
      {66, Icon::FreezingRain},
      {67, Icon::FreezingRain},
      {71, Icon::Snow},
      {73, Icon::Snow},
      {75, Icon::HeavySnow},
      {77, Icon::Snow},
      {80, Icon::Showers},
      {81, Icon::Showers},
      {82, Icon::HeavyRain},
      {85, Icon::Snow},
      {86, Icon::HeavySnow},
      {95, Icon::Thunder},
      {96, Icon::Hail},
      {99, Icon::Hail},
  };
  for (const auto& entry : cases) assertIcon(entry.icon, iconFor(entry.code));
}

static void test_icon_night_versions_where_the_sun_would_show() {
  assertIcon(Icon::ShowersNight, iconFor(80, false));
  assertIcon(Icon::ShowersNight, iconFor(81, false));
  assertIcon(Icon::HeavyRain, iconFor(82, false));
  assertIcon(Icon::ClearNight, iconFor(0, false));
  assertIcon(Icon::ClearNight, iconFor(1, false));
  assertIcon(Icon::PartlyCloudyNight, iconFor(2, false));
  assertIcon(Icon::Overcast, iconFor(3, false));
  assertIcon(Icon::Rain, iconFor(61, false));
}

static void test_icon_unknown_code_is_overcast() {
  assertIcon(Icon::Overcast, iconFor(4));
  assertIcon(Icon::Overcast, iconFor(99 + 1));
}

// --- Today and tomorrow ---

static void test_today_shows_date_without_heading() {
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_FALSE(view.tomorrow);
  TEST_ASSERT_EQUAL_STRING("Fri 9 October", view.date);
  TEST_ASSERT_EQUAL_STRING("", view.heading);
  TEST_ASSERT_EQUAL_INT16(22, view.high);
  TEST_ASSERT_EQUAL_INT16(7, view.low);
}

static void test_today_is_shown_until_one_minute_before_the_switch() {
  TEST_ASSERT_TRUE(build(at(19, 59)));
  TEST_ASSERT_FALSE(view.tomorrow);
}

static void test_tomorrow_is_shown_from_the_switch_time() {
  forecast.fetchedAt = at(20);
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_TRUE(view.tomorrow);
  TEST_ASSERT_EQUAL_STRING("Fri 9 October", view.date);
  TEST_ASSERT_EQUAL_STRING("Tomorrow, Sat 10 October", view.heading);
}

static void test_tomorrow_switch_time_is_configurable() {
  config.showTomorrowFrom = 18 * 60 + 30;
  TEST_ASSERT_TRUE(build(at(18, 29)));
  TEST_ASSERT_FALSE(view.tomorrow);
  TEST_ASSERT_TRUE(build(at(18, 30)));
  TEST_ASSERT_TRUE(view.tomorrow);
}

static void test_tomorrow_keeps_current_values_but_high_and_low_of_the_day_shown() {
  forecast.fetchedAt = at(20);
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_EQUAL_INT16(4, view.temperature);
  TEST_ASSERT_EQUAL_INT16(32, view.high);
  TEST_ASSERT_EQUAL_INT16(17, view.low);
}

static void test_high_and_low_cover_the_hours_of_the_chart() {
  forecast.hours[6].temperature = -50;
  forecast.hours[23].temperature = 400;
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(22, view.high);
  TEST_ASSERT_EQUAL_INT16(7, view.low);
  forecast.hours[7].temperature = -20;
  forecast.hours[22].temperature = 300;
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(30, view.high);
  TEST_ASSERT_EQUAL_INT16(-2, view.low);
}

static void test_night_low_covers_00_to_07() {
  forecast.hours[0].temperature = -21;
  forecast.hours[8].temperature = -90;
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_TRUE(view.hasNightLow);
  TEST_ASSERT_EQUAL_INT16(-2, view.nightLow);
  forecast.hours[7].temperature = -40;
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(-4, view.nightLow);
}

static void test_night_low_is_shown_until_noon() {
  TEST_ASSERT_TRUE(build(at(0)));
  TEST_ASSERT_TRUE(view.hasNightLow);
  TEST_ASSERT_TRUE(build(at(11, 59)));
  TEST_ASSERT_TRUE(view.hasNightLow);
  TEST_ASSERT_TRUE(build(at(12)));
  TEST_ASSERT_FALSE(view.hasNightLow);
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_FALSE(view.hasNightLow);
}

static void test_no_night_low_for_tomorrow() {
  config.showTomorrowFrom = 9 * 60;
  TEST_ASSERT_TRUE(build(at(10)));
  TEST_ASSERT_TRUE(view.tomorrow);
  TEST_ASSERT_FALSE(view.hasNightLow);
}

static void test_tomorrow_chart_and_parts_use_tomorrow() {
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_EQUAL_INT16(17, view.hourTemperatures[0]);
  TEST_ASSERT_EQUAL_INT16(32, view.hourTemperatures[15]);
  TEST_ASSERT_EQUAL_INT16(18, view.parts[0].temperature);
}

static void test_after_midnight_the_new_day_is_today() {
  TEST_ASSERT_TRUE(build(at(24 + 3)));
  TEST_ASSERT_FALSE(view.tomorrow);
  TEST_ASSERT_EQUAL_STRING("Sat 10 October", view.date);
  TEST_ASSERT_EQUAL_INT16(32, view.high);
  TEST_ASSERT_EQUAL_INT16(10, view.nightLow);
}

static void test_tomorrow_heading_across_a_year_end() {
  const uint32_t start = zone.toUtc(2026, 12, 31, 0);
  makeForecast(start, start + 21 * kHour);
  TEST_ASSERT_TRUE(build(start + 21 * kHour));
  TEST_ASSERT_EQUAL_STRING("Thu 31 December", view.date);
  TEST_ASSERT_EQUAL_STRING("Tomorrow, Fri 1 January", view.heading);
}

static void test_longest_heading_fits() {
  const uint32_t start = zone.toUtc(2026, 9, 29, 0);
  makeForecast(start, start + 21 * kHour);
  TEST_ASSERT_TRUE(build(start + 21 * kHour));
  TEST_ASSERT_EQUAL_STRING("Tomorrow, Wed 30 September", view.heading);
}

// --- Day list ---

static void test_day_list_starts_after_today() {
  forecast.days[1].weatherCode = 0;
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_UINT8(4, view.dayCount);
  TEST_ASSERT_EQUAL_STRING("Sat", view.days[0].label);
  TEST_ASSERT_EQUAL_STRING("Tue", view.days[3].label);
  TEST_ASSERT_EQUAL_INT16(13, view.days[0].high);
  TEST_ASSERT_EQUAL_INT16(4, view.days[0].low);
  assertIcon(Icon::Clear, view.days[0].icon);
}

static void test_day_list_starts_after_tomorrow_when_tomorrow_is_shown() {
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_EQUAL_UINT8(4, view.dayCount);
  TEST_ASSERT_EQUAL_STRING("Sun", view.days[0].label);
  TEST_ASSERT_EQUAL_STRING("Wed", view.days[3].label);
}

static void test_day_list_is_shorter_with_old_data() {
  TEST_ASSERT_TRUE(build(at(3 * 24 + 8)));
  TEST_ASSERT_EQUAL_UINT8(2, view.dayCount);
  TEST_ASSERT_EQUAL_STRING("Tue", view.days[0].label);
}

// --- Chart ---

static void test_chart_covers_07_to_22() {
  setRain(22, 23, 65);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(7, view.hourTemperatures[0]);
  TEST_ASSERT_EQUAL_INT16(22, view.hourTemperatures[15]);
  TEST_ASSERT_EQUAL_UINT8(0, view.hourRain[14]);
  TEST_ASSERT_EQUAL_UINT8(65, view.hourRain[15]);
}

static void test_chart_marker_follows_the_current_hour() {
  TEST_ASSERT_TRUE(build(at(6, 59)));
  TEST_ASSERT_EQUAL_INT8(-1, view.currentHourIndex);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT8(0, view.currentHourIndex);
  TEST_ASSERT_TRUE(build(at(19, 59)));
  TEST_ASSERT_EQUAL_INT8(12, view.currentHourIndex);
  config.showTomorrowFrom = 23 * 60 + 59;
  TEST_ASSERT_TRUE(build(at(22, 59)));
  TEST_ASSERT_EQUAL_INT8(15, view.currentHourIndex);
  TEST_ASSERT_TRUE(build(at(23)));  // the whole chart is in the past
  TEST_ASSERT_EQUAL_INT8(kChartHours, view.currentHourIndex);
}

static void test_chart_has_no_marker_for_tomorrow() {
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_EQUAL_INT8(-1, view.currentHourIndex);
}

static void test_heavy_snow_is_called_snow() {
  setRain(15, 18, 80, 75);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Snow from 15:00", view.rainLine);
}

// --- Freezing rain: dangerous, so nothing may hide it ---

static void test_freezing_rain_line() {
  setRain(15, 18, 80, 66);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Freezing rain from 15:00", view.rainLine);
  TEST_ASSERT_TRUE(build(at(15)));
  TEST_ASSERT_EQUAL_STRING("Freezing rain until 18:00", view.rainLine);
}

static void test_freezing_rain_comes_before_other_rain_in_the_line() {
  setRain(9, 20);
  setRain(16, 18, 80, 56);
  TEST_ASSERT_TRUE(build(at(10)));
  TEST_ASSERT_EQUAL_STRING("Freezing rain from 16:00", view.rainLine);
  TEST_ASSERT_TRUE(build(at(18)));  // over
  TEST_ASSERT_EQUAL_STRING("Rain until 20:00", view.rainLine);
}

static void test_freezing_rain_wins_in_parts_and_days() {
  setRain(14, 17, 80, 95);
  setRain(15, 16, 80, 67);
  setRain(24 + 3, 24 + 4, 80, 66);
  forecast.days[1].weatherCode = 75;
  forecast.days[2].weatherCode = 75;
  TEST_ASSERT_TRUE(build(at(7)));
  assertIcon(Icon::FreezingRain, view.parts[2].icon);
  assertIcon(Icon::FreezingRain, view.days[0].icon);
  assertIcon(Icon::HeavySnow, view.days[1].icon);
}

// --- Rain line ---

static void test_rain_line_no_rain() {
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("No rain expected", view.rainLine);
}

static void test_rain_line_from_the_first_wet_hour() {
  setRain(15, 18);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Rain from 15:00", view.rainLine);
}

static void test_rain_line_wet_means_at_least_50_percent() {
  setRain(10, 11, 49);
  setRain(15, 16, 50);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Rain from 15:00", view.rainLine);
}

static void test_rain_line_until_the_first_dry_hour_when_wet_now() {
  setRain(7, 11);
  setRain(15, 18);
  TEST_ASSERT_TRUE(build(at(8, 30)));
  TEST_ASSERT_EQUAL_STRING("Rain until 11:00", view.rainLine);
}

static void test_rain_line_ignores_rain_that_is_over() {
  setRain(6, 9);
  TEST_ASSERT_TRUE(build(at(9)));
  TEST_ASSERT_EQUAL_STRING("No rain expected", view.rainLine);
}

static void test_rain_line_looks_as_far_as_22() {
  setRain(23, 26);
  TEST_ASSERT_TRUE(build(at(12)));
  TEST_ASSERT_EQUAL_STRING("No rain expected", view.rainLine);
  setRain(22, 23);
  TEST_ASSERT_TRUE(build(at(12)));
  TEST_ASSERT_EQUAL_STRING("Rain from 22:00", view.rainLine);
}

static void test_rain_line_without_a_dry_hour_until_22() {
  setRain(8, 24);
  TEST_ASSERT_TRUE(build(at(8)));
  TEST_ASSERT_EQUAL_STRING("Rain all day", view.rainLine);
}

static void test_rain_line_says_snow_for_a_snow_code() {
  setRain(15, 16, 80, 73);
  setRain(16, 18, 80, 61);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Snow from 15:00", view.rainLine);
  TEST_ASSERT_TRUE(build(at(15)));
  TEST_ASSERT_EQUAL_STRING("Snow until 18:00", view.rainLine);
}

static void test_rain_line_goes_by_the_first_wet_hour_for_snow() {
  setRain(14, 15, 80, 61);
  setRain(15, 18, 80, 86);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Rain from 14:00", view.rainLine);
}

static void test_rain_line_for_tomorrow_starts_at_06() {
  setRain(18, 24);          // today
  setRain(24 + 0, 24 + 4);  // tomorrow night, before the parts of the day begin
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_EQUAL_STRING("No rain expected", view.rainLine);
  setRain(24 + 6, 24 + 8);
  TEST_ASSERT_TRUE(build(at(20)));
  TEST_ASSERT_EQUAL_STRING("Rain from 06:00", view.rainLine);
}

static void test_rain_line_after_22_uses_the_current_hour() {
  config.showTomorrowFrom = 23 * 60 + 59;
  TEST_ASSERT_TRUE(build(at(23)));
  TEST_ASSERT_EQUAL_STRING("No rain expected", view.rainLine);
}

// --- Parts of the day ---

static void test_parts_average_their_hours_with_exclusive_ends() {
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(8, view.parts[0].temperature);   // 6..10
  TEST_ASSERT_EQUAL_INT16(12, view.parts[1].temperature);  // 11..13
  TEST_ASSERT_EQUAL_INT16(16, view.parts[2].temperature);  // 14..17 is 15.5
  TEST_ASSERT_EQUAL_INT16(20, view.parts[3].temperature);  // 18..21 is 19.5
}

static void test_parts_show_the_highest_rain_probability() {
  setRain(12, 13, 30);
  setRain(13, 14, 45);
  setRain(14, 15, 20);
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_UINT8(0, view.parts[0].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(45, view.parts[1].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(20, view.parts[2].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(0, view.parts[3].rainProbability);
}

static void test_parts_show_the_most_severe_icon() {
  // Rain showers have a higher WMO code than snow but are less severe
  forecast.hours[7].weatherCode = 75;
  forecast.hours[8].weatherCode = 80;
  forecast.hours[12].weatherCode = 95;
  for (int hour = 14; hour < 18; ++hour) forecast.hours[hour].weatherCode = 1;
  forecast.hours[16].weatherCode = 2;
  forecast.hours[19].weatherCode = 45;
  forecast.hours[20].weatherCode = 51;
  TEST_ASSERT_TRUE(build(at(7)));
  assertIcon(Icon::HeavySnow, view.parts[0].icon);
  assertIcon(Icon::Thunder, view.parts[1].icon);
  assertIcon(Icon::PartlyCloudy, view.parts[2].icon);
  assertIcon(Icon::Drizzle, view.parts[3].icon);
}

static void test_parts_never_use_night_icons() {
  for (int hour = 18; hour < 22; ++hour) forecast.hours[hour].weatherCode = 0;
  TEST_ASSERT_TRUE(build(at(7)));
  assertIcon(Icon::Clear, view.parts[3].icon);
}

static void assertCurrentPart(int expected, uint32_t now) {
  TEST_ASSERT_TRUE(build(now));
  for (int i = 0; i < 4; ++i) TEST_ASSERT_EQUAL(i == expected, view.parts[i].isCurrent);
}

static void test_parts_mark_the_current_one() {
  config.showTomorrowFrom = 23 * 60 + 59;
  assertCurrentPart(-1, at(5, 59));
  assertCurrentPart(0, at(6));
  assertCurrentPart(0, at(10, 59));
  assertCurrentPart(1, at(11));
  assertCurrentPart(2, at(14));
  assertCurrentPart(3, at(18));
  assertCurrentPart(3, at(21, 59));
  assertCurrentPart(-1, at(22));
}

static void test_parts_mark_none_for_tomorrow() { assertCurrentPart(-1, at(20)); }

// --- Rounding ---

static void test_rounding_of_negative_temperatures() {
  forecast.current.temperature = -4;
  forecast.current.feelsLike = -5;
  forecast.hours[3].temperature = -126;
  forecast.hours[7].temperature = -16;
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(0, view.temperature);
  TEST_ASSERT_EQUAL_INT16(-1, view.feelsLike);
  TEST_ASSERT_EQUAL_INT16(-2, view.low);
  TEST_ASSERT_EQUAL_INT16(-13, view.nightLow);
  TEST_ASSERT_EQUAL_INT16(-2, view.hourTemperatures[0]);
}

static void test_rounding_of_a_negative_average() {
  const int16_t midday[] = {-10, -20, -14};  // average -14.67 tenths
  for (int i = 0; i < 3; ++i) forecast.hours[11 + i].temperature = midday[i];
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(-1, view.parts[1].temperature);
  forecast.hours[11].temperature = -11;  // average exactly -15
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_INT16(-2, view.parts[1].temperature);
}

// --- Now, age and offline ---

static void test_now_uses_current_values_while_fresh() {
  TEST_ASSERT_TRUE(build(at(9)));  // exactly 2 hours old
  TEST_ASSERT_EQUAL_INT16(4, view.temperature);
  TEST_ASSERT_EQUAL_INT16(1, view.feelsLike);
  TEST_ASSERT_EQUAL_INT16(18, view.wind);
  assertIcon(Icon::PartlyCloudy, view.icon);
}

static void test_now_uses_hourly_data_once_older_than_two_hours() {
  forecast.hours[9] = {112, 85, 0, 61, 33, 60, 20, 0, 10200};
  TEST_ASSERT_TRUE(build(at(9, 1)));
  TEST_ASSERT_EQUAL_INT16(11, view.temperature);
  TEST_ASSERT_EQUAL_INT16(9, view.feelsLike);
  TEST_ASSERT_EQUAL_INT16(33, view.wind);
  assertIcon(Icon::Rain, view.icon);
}

static void test_now_uses_the_night_icon() {
  forecast.current.weatherCode = 0;
  forecast.current.isDay = false;
  TEST_ASSERT_TRUE(build(at(7)));
  assertIcon(Icon::ClearNight, view.icon);
}

static void test_now_from_hourly_data_estimates_day_and_night() {
  for (auto& hour : forecast.hours) hour.weatherCode = 0;
  TEST_ASSERT_TRUE(build(at(12)));
  assertIcon(Icon::Clear, view.icon);
  TEST_ASSERT_TRUE(build(at(23)));
  assertIcon(Icon::ClearNight, view.icon);
  TEST_ASSERT_TRUE(build(at(24 + 3)));
  assertIcon(Icon::ClearNight, view.icon);
}

static void test_updated_line_shows_the_fetch_time() {
  TEST_ASSERT_TRUE(build(at(7, 30)));
  TEST_ASSERT_FALSE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Updated 07:00", view.updated);
}

static void test_offline_needs_a_failed_fetch() {
  TEST_ASSERT_TRUE(build(at(24 + 3), false));
  TEST_ASSERT_FALSE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Updated 07:00", view.updated);
}

static void test_offline_needs_data_older_than_two_hours() {
  TEST_ASSERT_TRUE(build(at(9), true));
  TEST_ASSERT_FALSE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Updated 07:00", view.updated);
}

static void test_offline_names_the_day_and_time_of_the_data() {
  TEST_ASSERT_TRUE(build(at(9, 1), true));
  TEST_ASSERT_TRUE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Offline, data from Fri 07:00", view.updated);
}

static void test_offline_if_the_data_gets_too_old_before_the_next_update() {
  TEST_ASSERT_TRUE(build(at(8, 59), true, at(9, 1)));
  TEST_ASSERT_TRUE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Offline, data from Fri 07:00", view.updated);
  TEST_ASSERT_EQUAL_INT16(4, view.temperature);  // still the current values
}

static void test_not_offline_if_the_next_update_comes_in_time() {
  TEST_ASSERT_TRUE(build(at(8, 30), true, at(9)));
  TEST_ASSERT_FALSE(view.offline);
}

static void test_not_offline_before_a_long_sleep_after_a_successful_fetch() {
  forecast.fetchedAt = at(23);
  TEST_ASSERT_TRUE(build(at(23), false, at(24 + 6)));
  TEST_ASSERT_FALSE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Paused until 06:00", view.updated);
}

static void test_clock_slightly_behind_the_fetch_time_counts_as_fresh() {
  TEST_ASSERT_TRUE(build(at(6, 58), true));
  TEST_ASSERT_FALSE(view.offline);
  TEST_ASSERT_EQUAL_INT16(4, view.temperature);
}

// --- Coverage ---

static void test_data_from_yesterday_still_shows_today() {
  TEST_ASSERT_TRUE(build(at(24 + 8), true));
  TEST_ASSERT_EQUAL_STRING("Sat 10 October", view.date);
  TEST_ASSERT_EQUAL_INT16(17, view.hourTemperatures[0]);
  TEST_ASSERT_EQUAL_INT16(18, view.temperature);
  TEST_ASSERT_EQUAL_STRING("Offline, data from Fri 07:00", view.updated);
}

static void assertNoView(uint32_t now) {
  WeatherView before;
  memset(&view, 0x5A, sizeof(view));
  memcpy(&before, &view, sizeof(view));
  TEST_ASSERT_FALSE(buildWeatherView(forecast, config, zone, now, 0, true, view));
  TEST_ASSERT_EQUAL_MEMORY(&before, &view, sizeof(view));
}

static void test_last_covered_day_shows_until_the_evening() {
  TEST_ASSERT_TRUE(build(at(5 * 24 + 19, 59), true));
  TEST_ASSERT_EQUAL_UINT8(0, view.dayCount);
  assertNoView(at(5 * 24 + 20));  // tomorrow is not covered
}

static void test_six_day_old_data_is_no_forecast() { assertNoView(at(6 * 24 + 7)); }

static void test_time_before_the_data_is_no_forecast() { assertNoView(at(-1)); }

static void test_empty_forecast_is_no_forecast() {
  memset(&forecast, 0, sizeof(forecast));
  assertNoView(at(7));
}

static void test_missing_hours_of_the_day_shown_are_no_forecast() {
  forecast.hourCount = 20;
  assertNoView(at(7));
}

// --- Daylight saving changes ---

// Berlin, Sunday 25 October 2026: 25 hours long. The API keeps the summer offset for all days, so
// from Monday on its days start at 23:00 local time of the day before.
static void test_changeover_in_autumn_with_data_from_before() {
  const uint32_t saturday = zone.toUtc(2026, 10, 24, 0);
  makeForecast(saturday, saturday + 7 * kHour);
  const uint32_t sunday0800 = zone.toUtc(2026, 10, 25, 8 * 60);
  TEST_ASSERT_EQUAL_UINT32(saturday + 33 * kHour, sunday0800);
  setRain(24 + 16, 24 + 17);  // the 17th hour after midnight is 15:00
  TEST_ASSERT_TRUE(build(sunday0800));
  TEST_ASSERT_EQUAL_STRING("Sun 25 October", view.date);
  TEST_ASSERT_EQUAL_INT16(18, view.hourTemperatures[0]);  // index 24 + 8
  TEST_ASSERT_EQUAL_INT8(1, view.currentHourIndex);
  TEST_ASSERT_EQUAL_STRING("Rain from 15:00", view.rainLine);
  TEST_ASSERT_EQUAL_INT16(33, view.high);
  TEST_ASSERT_EQUAL_STRING("Mon", view.days[0].label);
  TEST_ASSERT_EQUAL_INT16(14, view.days[0].high);
  TEST_ASSERT_EQUAL_STRING("Thu", view.days[3].label);
}

static void test_changeover_in_autumn_tomorrow_on_the_evening_before() {
  const uint32_t saturday = zone.toUtc(2026, 10, 24, 0);
  makeForecast(saturday, saturday + 20 * kHour);
  TEST_ASSERT_TRUE(build(saturday + 20 * kHour));
  TEST_ASSERT_EQUAL_STRING("Tomorrow, Sun 25 October", view.heading);
  TEST_ASSERT_EQUAL_INT16(18, view.hourTemperatures[0]);
  TEST_ASSERT_EQUAL_STRING("Mon", view.days[0].label);
}

// Fetched after the change on the same day, the API starts the day at 23:00Z, which was 01:00.
static void test_changeover_in_autumn_with_data_from_the_same_day() {
  const uint32_t sunday0100 = zone.toUtc(2026, 10, 25, 60);
  const uint32_t sunday0800 = zone.toUtc(2026, 10, 25, 8 * 60);
  makeForecast(sunday0100, sunday0800);
  TEST_ASSERT_TRUE(build(sunday0800));
  TEST_ASSERT_EQUAL_STRING("Sun 25 October", view.date);
  TEST_ASSERT_EQUAL_INT16(7, view.hourTemperatures[0]);
  TEST_ASSERT_TRUE(view.hasNightLow);  // from the hours there are
  TEST_ASSERT_EQUAL_INT16(0, view.nightLow);
  TEST_ASSERT_EQUAL_STRING("Mon", view.days[0].label);
}

// Berlin, Sunday 29 March 2026: 23 hours long. With the winter offset the API's later days start at
// 01:00 local time.
static void test_changeover_in_spring_with_data_from_before() {
  const uint32_t saturday = zone.toUtc(2026, 3, 28, 0);
  makeForecast(saturday, saturday + 7 * kHour);
  const uint32_t sunday0800 = zone.toUtc(2026, 3, 29, 8 * 60);
  TEST_ASSERT_EQUAL_UINT32(saturday + 31 * kHour, sunday0800);
  TEST_ASSERT_TRUE(build(sunday0800));
  TEST_ASSERT_EQUAL_STRING("Sun 29 March", view.date);
  TEST_ASSERT_EQUAL_INT16(16, view.hourTemperatures[0]);  // index 24 + 6
  TEST_ASSERT_EQUAL_INT8(1, view.currentHourIndex);
  TEST_ASSERT_EQUAL_INT16(31, view.high);
  TEST_ASSERT_EQUAL_STRING("Mon", view.days[0].label);
  TEST_ASSERT_EQUAL_INT16(14, view.days[0].high);
}

// --- Details ---

static DetailsView details;

static bool buildDetails(uint32_t now, bool lastFetchFailed = false, uint32_t nextUpdate = 0) {
  memset(&details, 0, sizeof(details));
  return buildDetailsView(forecast, config, zone, now, nextUpdate, lastFetchFailed, details);
}

static void test_details_of_the_recorded_berlin_response() {
  const uint32_t now = zone.toUtc(2026, 12, 25, 21 * 60 + 5);
  TEST_ASSERT_TRUE(parseForecast(kBerlinDetails, strlen(kBerlinDetails), now, forecast));
  TEST_ASSERT_TRUE(buildDetails(now));
  TEST_ASSERT_EQUAL_STRING("Today, Fri 25 December", details.heading);
  TEST_ASSERT_EQUAL_STRING("Updated 21:05", details.updated);
  TEST_ASSERT_EQUAL_INT8(21, details.currentHour);
  TEST_ASSERT_EQUAL_INT16(67, details.temperatures[0]);
  TEST_ASSERT_EQUAL_INT16(68, details.temperatures[23]);
  TEST_ASSERT_EQUAL_STRING("Temperature 6° to 7°, dots = feels like 3° to 5°",
                           details.temperatureLine);
  TEST_ASSERT_TRUE(details.hasHumidity);
  TEST_ASSERT_EQUAL_STRING("Humidity 80% to 96%", details.humidityLine);
  TEST_ASSERT_TRUE(details.hasRain);
  TEST_ASSERT_EQUAL_STRING("Rain or snow 0 mm", details.rainLine);
  const char* const expected[][2] = {
      {"Humidity", "88%"},      {"Pressure", "1028 hPa"}, {"Trend", "rising"}, {"Wind", "8 km/h"},
      {"Max gust", "21 km/h"}, {"Max UV", "0.7"},        {"Sunrise", "08:16"}, {"Sunset", "15:56"}};
  for (int i = 0; i < DetailsView::kRows; ++i) {
    TEST_ASSERT_EQUAL_STRING(expected[i][0], details.rows[i].label);
    TEST_ASSERT_EQUAL_STRING(expected[i][1], details.rows[i].value);
  }
}

static void test_details_without_optional_values() {
  const uint32_t now = zone.toUtc(2026, 12, 25, 11 * 60 + 16);
  TEST_ASSERT_TRUE(parseForecast(kBerlinForecast, strlen(kBerlinForecast), now, forecast));
  TEST_ASSERT_TRUE(buildDetails(now));
  TEST_ASSERT_FALSE(details.hasHumidity);
  TEST_ASSERT_FALSE(details.hasRain);
  TEST_ASSERT_EQUAL_STRING("Humidity unknown", details.humidityLine);
  TEST_ASSERT_EQUAL_STRING("Rain unknown", details.rainLine);
  for (int i : {0, 1, 2, 4, 5, 6, 7}) TEST_ASSERT_EQUAL_STRING("-", details.rows[i].value);
  TEST_ASSERT_EQUAL_STRING("6 km/h", details.rows[3].value);
}

static void test_details_rain_and_trend() {
  for (int i = 0; i < 144; ++i) forecast.hours[i].pressure = 10200 - i * 4;
  forecast.hours[7].rain = 11;
  forecast.hours[23].rain = 6;
  forecast.hours[24].rain = 90;  // tomorrow
  TEST_ASSERT_TRUE(buildDetails(at(12)));
  TEST_ASSERT_EQUAL_STRING("Rain or snow 1.7 mm, most at 07:00", details.rainLine);
  TEST_ASSERT_EQUAL_STRING("falling", details.rows[2].value);
  for (int i = 0; i < 144; ++i) forecast.hours[i].pressure = 10200 - i * 3;
  TEST_ASSERT_TRUE(buildDetails(at(12)));
  TEST_ASSERT_EQUAL_STRING("steady", details.rows[2].value);
}

static void test_details_stay_on_today_in_the_evening() {
  TEST_ASSERT_TRUE(buildDetails(at(23, 59)));
  TEST_ASSERT_EQUAL_STRING("Today, Fri 9 October", details.heading);
  TEST_ASSERT_EQUAL_INT16(230, details.temperatures[23]);
  TEST_ASSERT_TRUE(buildDetails(at(24), true));
  TEST_ASSERT_EQUAL_STRING("Today, Sat 10 October", details.heading);
  TEST_ASSERT_TRUE(details.offline);
  TEST_ASSERT_EQUAL_STRING("Offline, data from Fri 07:00", details.updated);
}

static void test_details_need_data_for_the_whole_day() {
  TEST_ASSERT_TRUE(buildDetails(at(5 * 24)));
  TEST_ASSERT_FALSE(buildDetails(at(6 * 24)));
  forecast.fetchedAt = 0;
  TEST_ASSERT_FALSE(buildDetails(at(7)));
}

static void test_details_on_changeover_days() {
  const uint32_t autumn = zone.toUtc(2026, 10, 25, 0);
  makeForecast(autumn, autumn + 8 * kHour);
  for (int i = 0; i < 25; ++i) forecast.hours[i].rain = 1;
  TEST_ASSERT_TRUE(buildDetails(autumn + 8 * kHour));
  TEST_ASSERT_EQUAL_INT8(7, details.currentHour);
  TEST_ASSERT_EQUAL_STRING("Rain or snow 2.5 mm, most at 02:00", details.rainLine);
  const uint32_t spring = zone.toUtc(2026, 3, 29, 0);
  makeForecast(spring, spring + 8 * kHour);
  for (int i = 0; i < 24; ++i) forecast.hours[i].rain = 1;
  TEST_ASSERT_TRUE(buildDetails(spring + 8 * kHour));
  TEST_ASSERT_EQUAL_INT8(9, details.currentHour);
  TEST_ASSERT_EQUAL_INT8('2', details.rainLine[13]);  // 23 hours
  TEST_ASSERT_EQUAL_INT8('3', details.rainLine[15]);
  // Fetched after the change, the data starts at 01:00
  makeForecast(autumn + kHour, autumn + 9 * kHour);
  TEST_ASSERT_TRUE(buildDetails(autumn + 9 * kHour));
}

// --- Failed update by the user ---

static void test_failed_update_by_the_user_is_shown() {
  forecast.fetchedAt = at(22, 8);
  TEST_ASSERT_TRUE(build(at(22, 12), true, at(23, 7)));
  TEST_ASSERT_EQUAL_STRING("Updated 22:08", view.updated);
  showFailedUpdate(forecast, zone, view);
  TEST_ASSERT_TRUE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Update failed, data 22:08", view.updated);
  TEST_ASSERT_TRUE(buildDetails(at(22, 12), true, at(23, 7)));
  showFailedUpdate(forecast, zone, details);
  TEST_ASSERT_EQUAL_STRING("Update failed, data 22:08", details.updated);
  // Old data is the more important message
  TEST_ASSERT_TRUE(build(at(24 + 2), true, at(24 + 6, 7)));
  showFailedUpdate(forecast, zone, view);
  TEST_ASSERT_EQUAL_STRING("Offline, data from Fri 22:08", view.updated);
}

// --- Pause at night ---

static void test_pause_is_announced_by_the_last_update() {
  forecast.fetchedAt = at(23, 6);
  TEST_ASSERT_TRUE(build(at(23, 6), false, at(24 + 6, 7)));
  TEST_ASSERT_TRUE(view.paused);
  TEST_ASSERT_EQUAL_STRING("Paused until 06:07", view.updated);
  TEST_ASSERT_EQUAL_STRING("Sat 10 October", view.heading);  // still right after midnight
  TEST_ASSERT_TRUE(buildDetails(at(23, 6), false, at(24 + 6, 7)));
  TEST_ASSERT_TRUE(details.paused);
  TEST_ASSERT_EQUAL_STRING("Paused until 06:07", details.updated);
  TEST_ASSERT_EQUAL_STRING("Fri 9 October", details.heading);
}

static void test_no_pause_between_updates() {
  forecast.fetchedAt = at(22, 6);
  TEST_ASSERT_TRUE(build(at(22, 6), false, at(23, 7)));
  TEST_ASSERT_FALSE(view.paused);
  TEST_ASSERT_EQUAL_STRING("Updated 22:06", view.updated);
  TEST_ASSERT_EQUAL_STRING("Tomorrow, Sat 10 October", view.heading);
  forecast.fetchedAt = at(10, 58);  // by hand, the slot at 11:00 is skipped
  TEST_ASSERT_TRUE(build(at(10, 58), false, at(12, 8)));
  TEST_ASSERT_FALSE(view.paused);
}

static void test_pause_with_buttons_at_night() {
  forecast.fetchedAt = at(23, 6);
  TEST_ASSERT_TRUE(build(at(24 + 5, 30), false, at(24 + 6, 7)));  // only redrawn
  TEST_ASSERT_EQUAL_STRING("Paused until 06:07", view.updated);
  forecast.fetchedAt = at(24 + 2);
  TEST_ASSERT_TRUE(build(at(24 + 2), false, at(24 + 6, 7)));
  TEST_ASSERT_EQUAL_STRING("Paused until 06:07", view.updated);
  TEST_ASSERT_EQUAL_STRING("Sat 10 October", view.date);
}

static void test_offline_comes_before_the_pause() {
  forecast.fetchedAt = at(22, 6);
  TEST_ASSERT_TRUE(build(at(23, 6), true, at(24 + 6, 7)));
  TEST_ASSERT_TRUE(view.offline);
  TEST_ASSERT_EQUAL_STRING("Offline, data from Fri 22:06", view.updated);
  TEST_ASSERT_EQUAL_STRING("Sat 10 October", view.heading);
}

static void test_no_pause_without_a_break_in_the_schedule() {
  config.firstUpdate = config.lastUpdate = 7 * 60;  // once a day
  config.interval = 24 * 60;
  TEST_ASSERT_TRUE(build(at(7, 6), false, at(24 + 7, 8)));
  TEST_ASSERT_FALSE(view.paused);
  config.firstUpdate = 0;  // around the clock
  config.lastUpdate = 23 * 60;
  config.interval = 60;
  forecast.fetchedAt = at(23, 5);
  TEST_ASSERT_TRUE(build(at(23, 5), false, at(24, 8)));
  TEST_ASSERT_FALSE(view.paused);
}

// --- With a real response ---

static void test_recorded_berlin_response() {
  const uint32_t now = zone.toUtc(2026, 12, 25, 11 * 60 + 16);
  TEST_ASSERT_TRUE(parseForecast(kBerlinForecast, strlen(kBerlinForecast), now, forecast));
  TEST_ASSERT_TRUE(build(now));
  TEST_ASSERT_EQUAL_STRING("Fri 25 December", view.date);
  TEST_ASSERT_EQUAL_STRING("Updated 11:16", view.updated);
  TEST_ASSERT_EQUAL_INT16(6, view.temperature);
  TEST_ASSERT_EQUAL_INT16(4, view.feelsLike);
  TEST_ASSERT_EQUAL_INT16(7, view.high);
  TEST_ASSERT_EQUAL_INT16(5, view.low);
  TEST_ASSERT_EQUAL_INT16(6, view.nightLow);  // 5.5
  TEST_ASSERT_EQUAL_STRING("No rain expected", view.rainLine);
  TEST_ASSERT_EQUAL_INT8(4, view.currentHourIndex);
  TEST_ASSERT_TRUE(view.parts[1].isCurrent);
  TEST_ASSERT_EQUAL_STRING("Sat", view.days[0].label);
  TEST_ASSERT_EQUAL_INT16(11, view.days[0].high);
}

// The API's value for 16:00 covers 15:00 to 16:00.
static void test_rain_line_from_an_api_response_names_the_hour_the_rain_starts() {
  std::string json = R"({"current":{"temperature_2m":4,"apparent_temperature":1,"weather_code":3,)"
                     R"("is_day":1,"wind_speed_10m":18},"hourly":{)";
  const auto addHours = [&](const char* name, auto valueAt) {
    json += std::string("\"") + name + "\":[";
    for (int i = 0; i < 24; ++i) json += (i ? "," : "") + std::to_string(valueAt(i));
    json += "]";
  };
  addHours("time", [](int i) { return at(i); });
  json += ",";
  addHours("temperature_2m", [](int i) { return i; });
  json += ",";
  addHours("apparent_temperature", [](int i) { return i; });
  json += ",";
  addHours("precipitation_probability", [](int i) { return i >= 16 && i < 19 ? 80 : 10; });
  json += ",";
  addHours("weather_code", [](int i) { return i >= 16 && i < 19 ? 61 : 3; });
  json += ",";
  addHours("wind_speed_10m", [](int) { return 5; });
  json += R"(},"daily":{"time":[)" + std::to_string(friday()) +
          R"(],"weather_code":[61],"temperature_2m_max":[12],"temperature_2m_min":[3]}})";

  TEST_ASSERT_TRUE(parseForecast(json.data(), json.size(), at(7), forecast));
  TEST_ASSERT_TRUE(build(at(7)));
  TEST_ASSERT_EQUAL_STRING("Rain from 15:00", view.rainLine);
  TEST_ASSERT_EQUAL_UINT8(10, view.hourRain[14 - 7]);
  TEST_ASSERT_EQUAL_UINT8(80, view.hourRain[15 - 7]);
  TEST_ASSERT_TRUE(build(at(15)));
  TEST_ASSERT_EQUAL_STRING("Rain until 18:00", view.rainLine);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_icon_for_every_wmo_code);
  RUN_TEST(test_icon_night_versions_where_the_sun_would_show);
  RUN_TEST(test_icon_unknown_code_is_overcast);
  RUN_TEST(test_today_shows_date_without_heading);
  RUN_TEST(test_today_is_shown_until_one_minute_before_the_switch);
  RUN_TEST(test_tomorrow_is_shown_from_the_switch_time);
  RUN_TEST(test_tomorrow_switch_time_is_configurable);
  RUN_TEST(test_tomorrow_keeps_current_values_but_high_and_low_of_the_day_shown);
  RUN_TEST(test_high_and_low_cover_the_hours_of_the_chart);
  RUN_TEST(test_night_low_covers_00_to_07);
  RUN_TEST(test_night_low_is_shown_until_noon);
  RUN_TEST(test_no_night_low_for_tomorrow);
  RUN_TEST(test_tomorrow_chart_and_parts_use_tomorrow);
  RUN_TEST(test_after_midnight_the_new_day_is_today);
  RUN_TEST(test_tomorrow_heading_across_a_year_end);
  RUN_TEST(test_longest_heading_fits);
  RUN_TEST(test_day_list_starts_after_today);
  RUN_TEST(test_day_list_starts_after_tomorrow_when_tomorrow_is_shown);
  RUN_TEST(test_day_list_is_shorter_with_old_data);
  RUN_TEST(test_chart_covers_07_to_22);
  RUN_TEST(test_chart_marker_follows_the_current_hour);
  RUN_TEST(test_chart_has_no_marker_for_tomorrow);
  RUN_TEST(test_heavy_snow_is_called_snow);
  RUN_TEST(test_freezing_rain_line);
  RUN_TEST(test_freezing_rain_comes_before_other_rain_in_the_line);
  RUN_TEST(test_freezing_rain_wins_in_parts_and_days);
  RUN_TEST(test_rain_line_no_rain);
  RUN_TEST(test_rain_line_from_the_first_wet_hour);
  RUN_TEST(test_rain_line_wet_means_at_least_50_percent);
  RUN_TEST(test_rain_line_until_the_first_dry_hour_when_wet_now);
  RUN_TEST(test_rain_line_ignores_rain_that_is_over);
  RUN_TEST(test_rain_line_looks_as_far_as_22);
  RUN_TEST(test_rain_line_without_a_dry_hour_until_22);
  RUN_TEST(test_rain_line_says_snow_for_a_snow_code);
  RUN_TEST(test_rain_line_goes_by_the_first_wet_hour_for_snow);
  RUN_TEST(test_rain_line_for_tomorrow_starts_at_06);
  RUN_TEST(test_rain_line_after_22_uses_the_current_hour);
  RUN_TEST(test_parts_average_their_hours_with_exclusive_ends);
  RUN_TEST(test_parts_show_the_highest_rain_probability);
  RUN_TEST(test_parts_show_the_most_severe_icon);
  RUN_TEST(test_parts_never_use_night_icons);
  RUN_TEST(test_parts_mark_the_current_one);
  RUN_TEST(test_parts_mark_none_for_tomorrow);
  RUN_TEST(test_rounding_of_negative_temperatures);
  RUN_TEST(test_rounding_of_a_negative_average);
  RUN_TEST(test_now_uses_current_values_while_fresh);
  RUN_TEST(test_now_uses_hourly_data_once_older_than_two_hours);
  RUN_TEST(test_now_uses_the_night_icon);
  RUN_TEST(test_now_from_hourly_data_estimates_day_and_night);
  RUN_TEST(test_updated_line_shows_the_fetch_time);
  RUN_TEST(test_offline_needs_a_failed_fetch);
  RUN_TEST(test_offline_needs_data_older_than_two_hours);
  RUN_TEST(test_offline_names_the_day_and_time_of_the_data);
  RUN_TEST(test_offline_if_the_data_gets_too_old_before_the_next_update);
  RUN_TEST(test_not_offline_if_the_next_update_comes_in_time);
  RUN_TEST(test_not_offline_before_a_long_sleep_after_a_successful_fetch);
  RUN_TEST(test_clock_slightly_behind_the_fetch_time_counts_as_fresh);
  RUN_TEST(test_data_from_yesterday_still_shows_today);
  RUN_TEST(test_last_covered_day_shows_until_the_evening);
  RUN_TEST(test_six_day_old_data_is_no_forecast);
  RUN_TEST(test_time_before_the_data_is_no_forecast);
  RUN_TEST(test_empty_forecast_is_no_forecast);
  RUN_TEST(test_missing_hours_of_the_day_shown_are_no_forecast);
  RUN_TEST(test_changeover_in_autumn_with_data_from_before);
  RUN_TEST(test_changeover_in_autumn_tomorrow_on_the_evening_before);
  RUN_TEST(test_changeover_in_autumn_with_data_from_the_same_day);
  RUN_TEST(test_changeover_in_spring_with_data_from_before);
  RUN_TEST(test_details_of_the_recorded_berlin_response);
  RUN_TEST(test_details_without_optional_values);
  RUN_TEST(test_details_rain_and_trend);
  RUN_TEST(test_details_stay_on_today_in_the_evening);
  RUN_TEST(test_details_need_data_for_the_whole_day);
  RUN_TEST(test_details_on_changeover_days);
  RUN_TEST(test_failed_update_by_the_user_is_shown);
  RUN_TEST(test_pause_is_announced_by_the_last_update);
  RUN_TEST(test_no_pause_between_updates);
  RUN_TEST(test_pause_with_buttons_at_night);
  RUN_TEST(test_offline_comes_before_the_pause);
  RUN_TEST(test_no_pause_without_a_break_in_the_schedule);
  RUN_TEST(test_recorded_berlin_response);
  RUN_TEST(test_rain_line_from_an_api_response_names_the_hour_the_rain_starts);
  return UNITY_END();
}
