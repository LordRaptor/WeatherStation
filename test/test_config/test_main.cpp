#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "core/config.h"

namespace {

const std::string kWifi = R"("wifi":[{"ssid":"Home","password":"change-me"}])";
const std::string kLocation = R"("location":{"name":"Berlin"})";
const std::string kTimezone = R"("timezone":"CET-1CEST,M3.5.0,M10.5.0/3")";

std::string withWifi(const std::string& wifi) {
  return "{" + wifi + "," + kLocation + "," + kTimezone + "}";
}
std::string withLocation(const std::string& location) {
  return "{" + kWifi + "," + location + "," + kTimezone + "}";
}
std::string withTimezone(const std::string& timezone) {
  return "{" + kWifi + "," + kLocation + "," + timezone + "}";
}
std::string withExtra(const std::string& extra) {
  return "{" + kWifi + "," + kLocation + "," + kTimezone + "," + extra + "}";
}
std::string withSchedule(const std::string& schedule) {
  return withExtra("\"schedule\":{" + schedule + "}");
}
std::string withPassword(const std::string& password) {
  return withWifi(R"("wifi":[{"ssid":"Home","password":")" + password + "\"}]");
}

Config expectValid(const std::string& json) {
  Config config;
  memset(&config, 0xFF, sizeof(config));  // nothing may be left over from an earlier config
  const ConfigResult result = parseConfig(json.data(), json.size(), config);
  TEST_ASSERT_TRUE_MESSAGE(result.ok, result.error);
  TEST_ASSERT_EQUAL_STRING("", result.error);
  return config;
}

// Expects a failure whose message contains `field`, with the output left alone.
std::string expectError(const std::string& json, const char* field) {
  Config config, before;
  memset(&config, 0x5A, sizeof(config));
  memcpy(&before, &config, sizeof(config));
  const ConfigResult result = parseConfig(json.data(), json.size(), config);
  TEST_ASSERT_FALSE_MESSAGE(result.ok, json.c_str());
  TEST_ASSERT_NOT_NULL_MESSAGE(strstr(result.error, field), result.error);
  TEST_ASSERT_LESS_THAN_MESSAGE(sizeof(result.error) - 1, strlen(result.error), result.error);
  TEST_ASSERT_EQUAL_MEMORY(&before, &config, sizeof(config));
  return result.error;
}

void test_example_file() {
  FILE* file = fopen("config.example.json", "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(file, "run from the project directory");
  char buffer[4096];
  const size_t length = fread(buffer, 1, sizeof(buffer), file);
  fclose(file);

  const Config config = expectValid(std::string(buffer, length));
  TEST_ASSERT_EQUAL_INT(2, config.networkCount);
  TEST_ASSERT_EQUAL_STRING("Home", config.networks[0].ssid);
  TEST_ASSERT_EQUAL_STRING("change-me", config.networks[0].password);
  TEST_ASSERT_FALSE(config.networks[0].hidden);
  TEST_ASSERT_EQUAL_STRING("Phone hotspot", config.networks[1].ssid);
  TEST_ASSERT_TRUE(config.networks[1].hidden);
  TEST_ASSERT_FALSE(config.hasCoordinates);
  TEST_ASSERT_EQUAL_STRING("Berlin", config.place);
  TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", config.timezone);
  TEST_ASSERT_EQUAL_INT(1, config.ntpServerCount);
  TEST_ASSERT_EQUAL_STRING("pool.ntp.org", config.ntpServers[0]);
  TEST_ASSERT_EQUAL_INT(6 * 60, config.firstUpdate);
  TEST_ASSERT_EQUAL_INT(23 * 60, config.lastUpdate);
  TEST_ASSERT_EQUAL_INT(60, config.interval);
  TEST_ASSERT_EQUAL_INT(20 * 60, config.showTomorrowFrom);
}

void test_defaults() {
  for (const char* extra : {"\"unknown\":1", "\"ntp_servers\":[],\"schedule\":{}",
                            "\"ntp_servers\":null,\"schedule\":null"}) {
    const Config config = expectValid(withExtra(extra));
    TEST_ASSERT_EQUAL_INT(1, config.ntpServerCount);
    TEST_ASSERT_EQUAL_STRING("pool.ntp.org", config.ntpServers[0]);
    TEST_ASSERT_EQUAL_INT(6 * 60, config.firstUpdate);
    TEST_ASSERT_EQUAL_INT(23 * 60, config.lastUpdate);
    TEST_ASSERT_EQUAL_INT(60, config.interval);
    TEST_ASSERT_EQUAL_INT(20 * 60, config.showTomorrowFrom);
    TEST_ASSERT_FALSE(config.networks[0].hidden);
  }
}

void test_custom_schedule_and_ntp_servers() {
  const Config config = expectValid(
      withExtra(R"("ntp_servers":["a.example","b.example","192.168.1.1"],"schedule":{)"
                R"("first_update":"5:30","last_update":"23:59","interval_minutes":15,)"
                R"("show_tomorrow_from":"00:00"})"));
  TEST_ASSERT_EQUAL_INT(3, config.ntpServerCount);
  TEST_ASSERT_EQUAL_STRING("192.168.1.1", config.ntpServers[2]);
  TEST_ASSERT_EQUAL_INT(330, config.firstUpdate);
  TEST_ASSERT_EQUAL_INT(1439, config.lastUpdate);
  TEST_ASSERT_EQUAL_INT(15, config.interval);
  TEST_ASSERT_EQUAL_INT(0, config.showTomorrowFrom);
}

void test_byte_order_mark() {
  expectValid("\xEF\xBB\xBF" + withExtra("\"x\":1"));
  expectError("\xEF\xBB\xBF", "config.json");
}

void test_coordinates_override_name() {
  const Config config =
      expectValid(withLocation(R"("location":{"name":"X","latitude":-33.5,"longitude":151})"));
  TEST_ASSERT_TRUE(config.hasCoordinates);
  TEST_ASSERT_TRUE(config.latitude == -33.5);
  TEST_ASSERT_TRUE(config.longitude == 151.0);
  TEST_ASSERT_EQUAL_STRING("X", config.place);
  TEST_ASSERT_TRUE(
      expectValid(withLocation(R"("location":{"latitude":0,"longitude":0})")).hasCoordinates);
}

void test_utf8_place() {
  TEST_ASSERT_EQUAL_STRING(
      "M\xC3\xBCnchen",
      expectValid(withLocation("\"location\":{\"name\":\"M\xC3\xBCnchen\"}")).place);
}

void test_open_networks() {
  for (const char* wifi : {R"("wifi":[{"ssid":"Cafe"}])",
                           R"("wifi":[{"ssid":"Cafe","password":""}])",
                           R"("wifi":[{"ssid":"Cafe","password":null}])"}) {
    TEST_ASSERT_EQUAL_STRING("", expectValid(withWifi(wifi)).networks[0].password);
  }
}

void test_length_limits_are_inclusive() {
  const std::string ssid(32, 's'), password(63, 'p'), key(64, 'A');
  Config config = expectValid(
      withWifi("\"wifi\":[{\"ssid\":\"" + ssid + "\",\"password\":\"" + password + "\"}]"));
  TEST_ASSERT_EQUAL_STRING(ssid.c_str(), config.networks[0].ssid);
  TEST_ASSERT_EQUAL_STRING(password.c_str(), config.networks[0].password);
  TEST_ASSERT_EQUAL_STRING(key.c_str(), expectValid(withPassword(key)).networks[0].password);
  const std::string place(63, 'x');
  config = expectValid(withLocation("\"location\":{\"name\":\"" + place + "\"}"));
  TEST_ASSERT_EQUAL_STRING(place.c_str(), config.place);
}

void test_wifi_errors() {
  expectError("{" + kLocation + "," + kTimezone + "}", "wifi");
  expectError(withWifi(R"("wifi":[])"), "wifi");
  expectError(withWifi(R"("wifi":{"ssid":"Home"})"), "wifi");
  expectError(withWifi(R"("wifi":["Home"])"), "wifi");
  expectError(withWifi(R"("wifi":[{"password":"change-me"}])"), "ssid");
  expectError(withWifi(R"("wifi":[{"ssid":""}])"), "ssid");
  expectError(withWifi(R"("wifi":[{"ssid":5}])"), "ssid");
  expectError(withWifi("\"wifi\":[{\"ssid\":\"" + std::string(33, 's') + "\"}]"), "ssid");
  expectError(withWifi(R"("wifi":[{"ssid":"a\u0000b"}])"), "ssid");
  expectError(withWifi(R"("wifi":[{"ssid":"Home","password":12345678}])"), "password");
  expectError(withWifi(R"("wifi":[{"ssid":"Home","hidden":"yes"}])"), "hidden");
  // The message says which network is wrong
  expectError(withWifi(R"("wifi":[{"ssid":"Home"},{"ssid":"Work","password":"short"}])"),
              "wifi[1]");
}

void test_network_count() {
  std::string list = R"({"ssid":"n"})";
  for (int i = 1; i < 8; ++i) list += R"(,{"ssid":"n"})";
  TEST_ASSERT_EQUAL_INT(8, expectValid(withWifi("\"wifi\":[" + list + "]")).networkCount);
  expectError(withWifi("\"wifi\":[" + list + R"(,{"ssid":"n"}])"), "wifi");
}

void test_password_never_in_error() {
  const std::string secrets[] = {"s3cret!", "s3cret!" + std::string(57, 'x'),
                                 "s3cret!" + std::string(80, 'x')};
  for (const std::string& secret : secrets) {
    const std::string error = expectError(withPassword(secret), "password");
    TEST_ASSERT_TRUE(error.find("s3cret") == std::string::npos);
  }
  // Broken JSON right at the password, and an error elsewhere
  std::string error = expectError(R"({"wifi":[{"ssid":"Home","password":"s3cret!)", "JSON");
  TEST_ASSERT_TRUE(error.find("s3cret") == std::string::npos);
  error = expectError(R"({"wifi":[{"ssid":"Home","password":"s3cret!!"}]})", "location");
  TEST_ASSERT_TRUE(error.find("s3cret") == std::string::npos);
}

void test_location_errors() {
  expectError("{" + kWifi + "," + kTimezone + "}", "location");
  expectError(withLocation(R"("location":"Berlin")"), "location");
  expectError(withLocation(R"("location":{})"), "location");
  expectError(withLocation(R"("location":{"name":""})"), "location");
  expectError(withLocation(R"("location":{"name":7})"), "name");
  expectError(withLocation("\"location\":{\"name\":\"" + std::string(64, 'x') + "\"}"), "name");
  expectError(withLocation(R"("location":{"name":"X","latitude":50})"), "longitude");
  expectError(withLocation(R"("location":{"longitude":50})"), "latitude");
  expectError(withLocation(R"("location":{"latitude":90.1,"longitude":0})"), "latitude");
  expectError(withLocation(R"("location":{"latitude":-91,"longitude":0})"), "latitude");
  expectError(withLocation(R"("location":{"latitude":0,"longitude":180.5})"), "longitude");
  expectError(withLocation(R"("location":{"latitude":0,"longitude":-181})"), "longitude");
  expectError(withLocation(R"("location":{"latitude":"52.5","longitude":13})"), "latitude");
}

void test_timezone_errors() {
  expectError("{" + kWifi + "," + kLocation + "}", "timezone");
  expectError(withTimezone(R"("timezone":"")"), "timezone");
  expectError(withTimezone(R"("timezone":"Europe/Berlin")"), "timezone");
  expectError(withTimezone(R"("timezone":1)"), "timezone");
  expectError(withTimezone("\"timezone\":\"" + std::string(64, 'A') + "0\""), "timezone");
}

void test_ntp_errors() {
  expectError(withExtra(R"("ntp_servers":["a","b","c","d"])"), "ntp_servers");
  expectError(withExtra(R"("ntp_servers":"pool.ntp.org")"), "ntp_servers");
  expectError(withExtra(R"("ntp_servers":[""])"), "ntp_servers");
  expectError(withExtra(R"("ntp_servers":[1])"), "ntp_servers");
  expectError(withExtra("\"ntp_servers\":[\"" + std::string(64, 'n') + "\"]"), "ntp_servers");
}

void test_schedule_errors() {
  expectError(withExtra(R"("schedule":[])"), "schedule");
  for (const char* time : {"25:00", "24:00", "12:60", "12:5", "12", ":30", "", "012:00", "12:000",
                           "12:00 ", "-1:00", "ab:cd"}) {
    expectError(withSchedule("\"first_update\":\"" + std::string(time) + "\""), "first_update");
  }
  expectError(withSchedule(R"("first_update":6)"), "first_update");
  expectError(withSchedule(R"("last_update":"25:00")"), "last_update");
  expectError(withSchedule(R"("show_tomorrow_from":"25:00")"), "show_tomorrow_from");
  for (const char* interval : {"14", "0", "-60", "1441", "100000", "60.5", "\"60\"", "true"}) {
    expectError(withSchedule("\"interval_minutes\":" + std::string(interval)), "interval_minutes");
  }
  expectError(withSchedule(R"("first_update":"10:00","last_update":"09:59")"), "last_update");
  expectValid(withSchedule(R"("first_update":"10:00","last_update":"10:00")"));
}

void test_battery() {
  Config config = expectValid(withSchedule(""));
  TEST_ASSERT_FALSE(config.hasBatteryMonitor);
  TEST_ASSERT_EQUAL_FLOAT(1, config.batteryCalibration);
  config = expectValid(withExtra(R"("battery":{"monitor":true})"));
  TEST_ASSERT_TRUE(config.hasBatteryMonitor);
  TEST_ASSERT_EQUAL_FLOAT(1, config.batteryCalibration);
  config = expectValid(withExtra(R"("battery":{"monitor":true,"calibration":1.034})"));
  TEST_ASSERT_EQUAL_FLOAT(1.034f, config.batteryCalibration);
  config = expectValid(withExtra(R"("battery":{"calibration":1})"));
  TEST_ASSERT_FALSE(config.hasBatteryMonitor);

  expectError(withExtra(R"("battery":true)"), "battery");
  expectError(withExtra(R"("battery":{"monitor":"yes"})"), "battery.monitor");
  for (const char* value : {"0", "0.79", "1.26", "-1", "\"1\"", "true", "1e40"}) {
    expectError(withExtra("\"battery\":{\"calibration\":" + std::string(value) + "}"),
                "battery.calibration");
  }
}

void test_bad_json() {
  expectError("", "config.json");
  expectError("   ", "config.json");
  expectError("{\"wifi\":[", "JSON");
  expectError("{" + kWifi + " " + kLocation + "}", "JSON");
  expectError("[]", "config.json");
  expectError("null", "config.json");
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_example_file);
  RUN_TEST(test_defaults);
  RUN_TEST(test_custom_schedule_and_ntp_servers);
  RUN_TEST(test_byte_order_mark);
  RUN_TEST(test_coordinates_override_name);
  RUN_TEST(test_utf8_place);
  RUN_TEST(test_open_networks);
  RUN_TEST(test_length_limits_are_inclusive);
  RUN_TEST(test_wifi_errors);
  RUN_TEST(test_network_count);
  RUN_TEST(test_password_never_in_error);
  RUN_TEST(test_location_errors);
  RUN_TEST(test_timezone_errors);
  RUN_TEST(test_ntp_errors);
  RUN_TEST(test_schedule_errors);
  RUN_TEST(test_battery);
  RUN_TEST(test_bad_json);
  return UNITY_END();
}
