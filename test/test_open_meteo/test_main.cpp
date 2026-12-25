#include <unity.h>

#include <cstring>
#include <string>

#include "core/open_meteo.h"
#include "fixtures.h"

static constexpr uint32_t kFirstHour = 1798153200;  // of all forecasts here
static constexpr uint32_t kFetchedAt = kFirstHour + 60;

void setUp() {}
void tearDown() {}

static std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const size_t position = text.find(from);
  TEST_ASSERT_TRUE_MESSAGE(position != std::string::npos, from.c_str());
  return text.replace(position, from.size(), to);
}

static bool parse(const std::string& json, Forecast& out, uint32_t fetchedAt = kFetchedAt) {
  return parseForecast(json.data(), json.size(), fetchedAt, out);
}

static void assertForecastRejected(const std::string& json, uint32_t fetchedAt = kFetchedAt) {
  Forecast forecast;
  memset(&forecast, 0x5A, sizeof(forecast));
  Forecast before;
  memcpy(&before, &forecast, sizeof(forecast));
  TEST_ASSERT_FALSE(parse(json, forecast, fetchedAt));
  TEST_ASSERT_EQUAL_MEMORY(&before, &forecast, sizeof(forecast));
}

static void assertPlaceRejected(PlaceResult expected, const std::string& json) {
  Place place;
  memset(&place, 0x5A, sizeof(place));
  Place before;
  memcpy(&before, &place, sizeof(place));
  TEST_ASSERT_EQUAL(static_cast<int>(expected),
                    static_cast<int>(parsePlace(json.data(), json.size(), place)));
  TEST_ASSERT_EQUAL_MEMORY(&before, &place, sizeof(place));
}

// One hour and one day; the smallest response that is still complete.
static const char kSmallForecast[] = R"json({
  "current": {"temperature_2m": -3.5, "apparent_temperature": -10, "weather_code": 71,
              "is_day": 0, "wind_speed_10m": 17.6},
  "hourly": {"time": [1798153200], "temperature_2m": [-0.4], "apparent_temperature": [-12.3],
             "precipitation_probability": [70], "weather_code": [73], "wind_speed_10m": [9.5]},
  "daily": {"time": [1798153200], "weather_code": [75], "temperature_2m_max": [-1.2],
            "temperature_2m_min": [-18.9]}})json";

// --- URLs ---

static void test_forecast_url_requests_all_fields() {
  char url[640];
  const size_t length = buildForecastUrl(52.52, -13.405, url, sizeof(url));
  TEST_ASSERT_EQUAL_STRING(
      "https://api.open-meteo.com/v1/forecast?latitude=52.5200&longitude=-13.4050"
      "&current=temperature_2m,apparent_temperature,weather_code,is_day,wind_speed_10m"
      "&hourly=temperature_2m,apparent_temperature,precipitation_probability,weather_code,"
      "wind_speed_10m,relative_humidity_2m,precipitation,wind_gusts_10m,pressure_msl"
      "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,uv_index_max"
      "&timezone=auto&timeformat=unixtime&forecast_days=6",
      url);
  TEST_ASSERT_EQUAL(strlen(url), length);
}

static void test_forecast_url_reports_a_small_buffer() {
  char url[640];
  const size_t length = buildForecastUrl(52.52, 13.405, url, sizeof(url));
  TEST_ASSERT_TRUE(length > 0);
  TEST_ASSERT_EQUAL(length, buildForecastUrl(52.52, 13.405, url, length + 1));
  TEST_ASSERT_EQUAL(0, buildForecastUrl(52.52, 13.405, url, length));
}

static void test_geocoding_url_encodes_utf8_and_reserved_characters() {
  char url[256];
  const size_t length = buildGeocodingUrl("München a&b=c", url, sizeof(url));
  TEST_ASSERT_EQUAL_STRING(
      "https://geocoding-api.open-meteo.com/v1/search?name=M%C3%BCnchen%20a%26b%3Dc"
      "&count=1&language=en",
      url);
  TEST_ASSERT_EQUAL(strlen(url), length);
}

static void test_geocoding_url_keeps_unreserved_characters() {
  char url[256];
  buildGeocodingUrl("Az09-_.~", url, sizeof(url));
  TEST_ASSERT_NOT_NULL(strstr(url, "name=Az09-_.~&"));
}

static void test_geocoding_url_reports_a_small_buffer() {
  char url[256];
  const size_t length = buildGeocodingUrl("München", url, sizeof(url));
  TEST_ASSERT_TRUE(length > 0);
  TEST_ASSERT_EQUAL(length, buildGeocodingUrl("München", url, length + 1));
  for (size_t size = 0; size <= length; ++size) {
    TEST_ASSERT_EQUAL(0, buildGeocodingUrl("München", url, size));
  }
}

// --- Forecast ---

static void test_forecast_reads_the_recorded_response() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kBerlinForecast, forecast));

  TEST_ASSERT_EQUAL_UINT32(kFetchedAt, forecast.fetchedAt);
  TEST_ASSERT_EQUAL_INT16(61, forecast.current.temperature);
  TEST_ASSERT_EQUAL_INT16(41, forecast.current.feelsLike);
  TEST_ASSERT_EQUAL_UINT8(3, forecast.current.weatherCode);
  TEST_ASSERT_EQUAL_UINT8(6, forecast.current.wind);
  TEST_ASSERT_TRUE(forecast.current.isDay);

  TEST_ASSERT_EQUAL_UINT32(1798153200, forecast.firstHour);
  TEST_ASSERT_EQUAL_UINT8(144, forecast.hourCount);
  TEST_ASSERT_EQUAL_INT16(66, forecast.hours[0].temperature);
  TEST_ASSERT_EQUAL_INT16(42, forecast.hours[0].feelsLike);
  TEST_ASSERT_EQUAL_UINT8(0, forecast.hours[0].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(2, forecast.hours[0].weatherCode);
  TEST_ASSERT_EQUAL_UINT8(9, forecast.hours[0].wind);
  TEST_ASSERT_EQUAL_UINT8(89, forecast.hours[79].rainProbability);  // API index 80
  TEST_ASSERT_EQUAL_INT16(49, forecast.hours[143].temperature);
  TEST_ASSERT_EQUAL_INT16(9, forecast.hours[143].feelsLike);
  TEST_ASSERT_EQUAL_UINT8(55, forecast.hours[143].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(15, forecast.hours[143].wind);

  TEST_ASSERT_EQUAL_UINT8(6, forecast.dayCount);
  TEST_ASSERT_EQUAL_UINT32(1798153200, forecast.days[0].start);
  TEST_ASSERT_EQUAL_INT16(78, forecast.days[0].high);
  TEST_ASSERT_EQUAL_INT16(54, forecast.days[0].low);
  TEST_ASSERT_EQUAL_UINT8(61, forecast.days[0].weatherCode);
  TEST_ASSERT_EQUAL_UINT32(1798585200, forecast.days[5].start);
  TEST_ASSERT_EQUAL_INT16(88, forecast.days[5].high);
}

static void test_forecast_reads_the_details() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kBerlinDetails, forecast));
  TEST_ASSERT_EQUAL_UINT8(91, forecast.hours[0].humidity);
  TEST_ASSERT_EQUAL_UINT8(80, forecast.hours[15].humidity);
  TEST_ASSERT_EQUAL_UINT16(10177, forecast.hours[0].pressure);
  TEST_ASSERT_EQUAL_UINT16(10287, forecast.hours[24].pressure);
  TEST_ASSERT_EQUAL_UINT16(0, forecast.hours[0].rain);
  // Rain and gusts cover the hour before
  TEST_ASSERT_EQUAL_UINT8(21, forecast.hours[0].gust);  // API index 1: 20.5
  TEST_ASSERT_EQUAL_UINT8(3, forecast.hours[6].gust);
  TEST_ASSERT_EQUAL_UINT32(1798182988, forecast.days[0].sunrise);
  TEST_ASSERT_EQUAL_UINT32(1798210583, forecast.days[0].sunset);
  TEST_ASSERT_EQUAL_UINT8(7, forecast.days[0].uvIndex);
  TEST_ASSERT_EQUAL_UINT8(5, forecast.days[3].uvIndex);  // 0.45
}

static void test_forecast_shifts_the_amount_of_rain() {
  const std::string json = replaced(
      kSmallForecast, "[9.5]}", "[9.5], \"precipitation\": [2.34], \"wind_gusts_10m\": [31.4]}");
  Forecast forecast;
  TEST_ASSERT_TRUE(parse(json, forecast));
  TEST_ASSERT_EQUAL_UINT16(23, forecast.hours[0].rain);  // the last hour keeps its own
  TEST_ASSERT_EQUAL_UINT8(31, forecast.hours[0].gust);
}

static void assertNoDetails(const Forecast& forecast) {
  TEST_ASSERT_EQUAL_UINT8(kUnknown8, forecast.hours[0].humidity);
  TEST_ASSERT_EQUAL_UINT8(kUnknown8, forecast.hours[0].gust);
  TEST_ASSERT_EQUAL_UINT16(kUnknown16, forecast.hours[0].rain);
  TEST_ASSERT_EQUAL_UINT16(kUnknown16, forecast.hours[0].pressure);
  TEST_ASSERT_EQUAL_UINT32(0, forecast.days[0].sunrise);
  TEST_ASSERT_EQUAL_UINT32(0, forecast.days[0].sunset);
  TEST_ASSERT_EQUAL_UINT8(kUnknown8, forecast.days[0].uvIndex);
}

// The weather itself must not depend on the details.
static void test_forecast_is_valid_without_details() {
  Forecast forecast;
  TEST_ASSERT_TRUE(parse(kSmallForecast, forecast));
  assertNoDetails(forecast);
  std::string json = replaced(kSmallForecast, "[9.5]}",
                              "[9.5], \"precipitation\": [null], \"wind_gusts_10m\": [-1], "
                              "\"relative_humidity_2m\": [101], \"pressure_msl\": \"x\"}");
  json = replaced(json, "[-18.9]}",
                  "[-18.9], \"sunrise\": [null], \"sunset\": [], \"uv_index_max\": [null]}");
  TEST_ASSERT_TRUE(parse(json, forecast));
  assertNoDetails(forecast);
}

static void test_forecast_reads_negative_and_integer_values() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kSmallForecast, forecast));
  TEST_ASSERT_EQUAL_INT16(-35, forecast.current.temperature);
  TEST_ASSERT_EQUAL_INT16(-100, forecast.current.feelsLike);
  TEST_ASSERT_EQUAL_UINT8(18, forecast.current.wind);
  TEST_ASSERT_FALSE(forecast.current.isDay);
  TEST_ASSERT_EQUAL_INT16(-4, forecast.hours[0].temperature);
  TEST_ASSERT_EQUAL_INT16(-123, forecast.hours[0].feelsLike);
  TEST_ASSERT_EQUAL_INT16(-12, forecast.days[0].high);
  TEST_ASSERT_EQUAL_INT16(-189, forecast.days[0].low);
}

// Three hours whose rain probabilities and codes tell the API indexes apart
static const char kThreeHours[] = R"json({
  "current": {"temperature_2m": 1, "apparent_temperature": 1, "weather_code": 3,
              "is_day": 1, "wind_speed_10m": 1},
  "hourly": {"time": [1798153200, 1798156800, 1798160400], "temperature_2m": [1, 2, 3],
             "apparent_temperature": [4, 5, 6], "precipitation_probability": [10, 20, 30],
             "weather_code": [51, 61, 71], "wind_speed_10m": [7, 8, 9]},
  "daily": {"time": [1798153200], "weather_code": [3], "temperature_2m_max": [3],
            "temperature_2m_min": [1]}})json";

static void test_forecast_shifts_rain_and_code_to_the_hour_they_describe() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kThreeHours, forecast));
  TEST_ASSERT_EQUAL_UINT32(1798153200, forecast.firstHour);
  TEST_ASSERT_EQUAL_UINT8(3, forecast.hourCount);
  TEST_ASSERT_EQUAL_UINT8(20, forecast.hours[0].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(61, forecast.hours[0].weatherCode);
  TEST_ASSERT_EQUAL_UINT8(30, forecast.hours[1].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(71, forecast.hours[1].weatherCode);
}

static void test_forecast_last_hour_keeps_its_own_rain_and_code() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kThreeHours, forecast));
  TEST_ASSERT_EQUAL_UINT8(30, forecast.hours[2].rainProbability);
  TEST_ASSERT_EQUAL_UINT8(71, forecast.hours[2].weatherCode);
}

static void test_forecast_does_not_shift_temperatures_and_wind() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kThreeHours, forecast));
  for (int i = 0; i < 3; ++i) {
    TEST_ASSERT_EQUAL_INT16(10 * (i + 1), forecast.hours[i].temperature);
    TEST_ASSERT_EQUAL_INT16(10 * (i + 4), forecast.hours[i].feelsLike);
    TEST_ASSERT_EQUAL_UINT8(i + 7, forecast.hours[i].wind);
  }
}

static void test_forecast_validates_the_first_rain_and_code_although_unused() {
  assertForecastRejected(replaced(kThreeHours, "[10,", "[170,"));
  assertForecastRejected(replaced(kThreeHours, "[51,", "[null,"));
}

static void test_forecast_null_rain_probability_becomes_zero() {
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(replaced(kSmallForecast, "[70]", "[null]"), forecast));
  TEST_ASSERT_EQUAL_UINT8(0, forecast.hours[0].rainProbability);
}

static void test_forecast_rejects_null_in_any_required_value() {
  assertForecastRejected(replaced(kSmallForecast, "-3.5", "null"));
  assertForecastRejected(replaced(kSmallForecast, "-10,", "null,"));
  assertForecastRejected(replaced(kSmallForecast, "71", "null"));
  assertForecastRejected(replaced(kSmallForecast, "\"is_day\": 0", "\"is_day\": null"));
  assertForecastRejected(replaced(kSmallForecast, "17.6", "null"));
  assertForecastRejected(replaced(kSmallForecast, "[1798153200]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[-0.4]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[-12.3]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[73]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[9.5]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[75]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[-1.2]", "[null]"));
  assertForecastRejected(replaced(kSmallForecast, "[-18.9]", "[null]"));
}

static void test_forecast_rejects_a_null_late_in_the_response() {
  assertForecastRejected(replaced(kBerlinForecast, "4.9],\"apparent", "null],\"apparent"));
}

static void test_forecast_rejects_truncation_at_every_length() {
  const std::string full = kSmallForecast;
  for (size_t length = 0; length < full.size(); ++length) {
    assertForecastRejected(full.substr(0, length));
  }
  const std::string recorded = kBerlinForecast;
  for (size_t length = 0; length < recorded.size(); length += 97) {
    assertForecastRejected(recorded.substr(0, length));
  }
}

static void test_forecast_rejects_arrays_of_different_length() {
  assertForecastRejected(replaced(kSmallForecast, "[-0.4]", "[-0.4, 1.0]"));
  assertForecastRejected(replaced(kSmallForecast, "[70]", "[]"));
  assertForecastRejected(replaced(kSmallForecast, "[-18.9]", "[]"));
}

static void test_forecast_rejects_empty_or_missing_sections() {
  assertForecastRejected("{}");
  assertForecastRejected("[]");
  assertForecastRejected("null");
  assertForecastRejected("");
  assertForecastRejected(replaced(kSmallForecast, "\"current\"", "\"other\""));
  assertForecastRejected(replaced(kSmallForecast, "\"daily\"", "\"other\""));
  assertForecastRejected(replaced(kSmallForecast, "\"wind_speed_10m\": [9.5]", "\"x\": [9.5]"));
}

static void test_forecast_rejects_hours_with_a_gap() {
  assertForecastRejected(replaced(kBerlinForecast, "1798156800", "1798156900"));
}

static void test_forecast_rejects_days_out_of_order() {
  assertForecastRejected(replaced(kBerlinForecast, "[1798153200,1798239600,1798326000",
                                  "[1798153200,1798326000,1798239600"));
}

static void test_forecast_rejects_implausible_values() {
  assertForecastRejected(replaced(kSmallForecast, "-3.5", "9999"));
  assertForecastRejected(replaced(kSmallForecast, "[73]", "[300]"));
  assertForecastRejected(replaced(kSmallForecast, "[9.5]", "[-1]"));
  assertForecastRejected(replaced(kSmallForecast, "[70]", "[170]"));
  assertForecastRejected(replaced(kSmallForecast, "[-0.4]", "[\"-0.4\"]"));
}

static void test_forecast_rejects_data_that_does_not_cover_the_fetch_time() {
  assertForecastRejected(kThreeHours, kFirstHour - 1);
  assertForecastRejected(kThreeHours, kFirstHour + 3 * 3600);
  assertForecastRejected(kBerlinForecast, kFirstHour + 90 * 86400);
  Forecast forecast{};
  TEST_ASSERT_TRUE(parse(kThreeHours, forecast, kFirstHour));
  TEST_ASSERT_TRUE(parse(kThreeHours, forecast, kFirstHour + 3 * 3600 - 1));
}

static void test_forecast_rejects_api_error() { assertForecastRejected(kApiError); }

static void test_forecast_rejects_html_from_a_login_page() {
  assertForecastRejected("<!DOCTYPE html><html><body>Please log in</body></html>");
}

// --- Places ---

static void test_place_reads_the_recorded_munich_response() {
  Place place{};
  TEST_ASSERT_EQUAL(static_cast<int>(PlaceResult::Found),
                    static_cast<int>(parsePlace(kMunichPlace, strlen(kMunichPlace), place)));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 48.13743f, static_cast<float>(place.latitude));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 11.57549f, static_cast<float>(place.longitude));
  TEST_ASSERT_EQUAL_STRING("Munich, Germany", place.label);
}

static void test_place_without_country_uses_the_name_alone() {
  const std::string json =
      R"({"results":[{"name":"Atlantis","latitude":-1,"longitude":-2.5}]})";
  Place place{};
  TEST_ASSERT_EQUAL(static_cast<int>(PlaceResult::Found),
                    static_cast<int>(parsePlace(json.data(), json.size(), place)));
  TEST_ASSERT_EQUAL_STRING("Atlantis", place.label);
}

static void test_place_label_is_cut_between_utf8_characters() {
  // The 63rd byte would be the first half of an "ü"
  const std::string json = R"({"results":[{"name":")" + std::string(62, 'a') +
                           R"(üb","country":"X","latitude":1,"longitude":2}]})";
  Place place{};
  parsePlace(json.data(), json.size(), place);
  TEST_ASSERT_EQUAL_STRING(std::string(62, 'a').c_str(), place.label);
}

static void test_place_unknown_name_is_not_found() {
  assertPlaceRejected(PlaceResult::NotFound, kUnknownPlace);
  assertPlaceRejected(PlaceResult::NotFound, R"({"results":[]})");
}

static void test_place_rejects_invalid_responses() {
  assertPlaceRejected(PlaceResult::Invalid, "<html></html>");
  assertPlaceRejected(PlaceResult::Invalid, "");
  assertPlaceRejected(PlaceResult::Invalid, "{}");
  assertPlaceRejected(PlaceResult::Invalid, kApiError);
  const std::string full = kMunichPlace;
  assertPlaceRejected(PlaceResult::Invalid, full.substr(0, full.size() / 2));
  assertPlaceRejected(PlaceResult::Invalid, replaced(full, "48.13743", "null"));
  assertPlaceRejected(PlaceResult::Invalid, replaced(full, "48.13743", "148.1"));
  assertPlaceRejected(PlaceResult::Invalid, replaced(full, "\"Munich\"", "null"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_forecast_url_requests_all_fields);
  RUN_TEST(test_forecast_url_reports_a_small_buffer);
  RUN_TEST(test_geocoding_url_encodes_utf8_and_reserved_characters);
  RUN_TEST(test_geocoding_url_keeps_unreserved_characters);
  RUN_TEST(test_geocoding_url_reports_a_small_buffer);
  RUN_TEST(test_forecast_reads_the_recorded_response);
  RUN_TEST(test_forecast_reads_the_details);
  RUN_TEST(test_forecast_shifts_the_amount_of_rain);
  RUN_TEST(test_forecast_is_valid_without_details);
  RUN_TEST(test_forecast_reads_negative_and_integer_values);
  RUN_TEST(test_forecast_shifts_rain_and_code_to_the_hour_they_describe);
  RUN_TEST(test_forecast_last_hour_keeps_its_own_rain_and_code);
  RUN_TEST(test_forecast_does_not_shift_temperatures_and_wind);
  RUN_TEST(test_forecast_validates_the_first_rain_and_code_although_unused);
  RUN_TEST(test_forecast_null_rain_probability_becomes_zero);
  RUN_TEST(test_forecast_rejects_null_in_any_required_value);
  RUN_TEST(test_forecast_rejects_a_null_late_in_the_response);
  RUN_TEST(test_forecast_rejects_truncation_at_every_length);
  RUN_TEST(test_forecast_rejects_arrays_of_different_length);
  RUN_TEST(test_forecast_rejects_empty_or_missing_sections);
  RUN_TEST(test_forecast_rejects_hours_with_a_gap);
  RUN_TEST(test_forecast_rejects_days_out_of_order);
  RUN_TEST(test_forecast_rejects_implausible_values);
  RUN_TEST(test_forecast_rejects_data_that_does_not_cover_the_fetch_time);
  RUN_TEST(test_forecast_rejects_api_error);
  RUN_TEST(test_forecast_rejects_html_from_a_login_page);
  RUN_TEST(test_place_reads_the_recorded_munich_response);
  RUN_TEST(test_place_without_country_uses_the_name_alone);
  RUN_TEST(test_place_label_is_cut_between_utf8_characters);
  RUN_TEST(test_place_unknown_name_is_not_found);
  RUN_TEST(test_place_rejects_invalid_responses);
  return UNITY_END();
}
