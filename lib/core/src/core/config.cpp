#include "core/config.h"

#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>

#include "core/time_zone.h"

namespace {

constexpr int kMinInterval = 15;
constexpr int kMaxInterval = 24 * 60;
constexpr size_t kMinPassword = 8;
constexpr size_t kRawKeyLength = 64;  // a 64 character password is a key in hex, not a passphrase

// Messages must only be built from field names and limits, never from values in the file.
ConfigResult failure(const char* field, const char* problem) {
  ConfigResult result{};
  snprintf(result.error, sizeof(result.error), "%s: %s", field, problem);
  return result;
}

// Copies a string of 1 to N-1 bytes.
template <size_t N>
bool copyString(JsonVariantConst value, char (&out)[N]) {
  if (!value.is<JsonString>()) return false;
  const JsonString text = value.as<JsonString>();
  if (text.size() == 0 || text.size() >= N) return false;
  if (memchr(text.c_str(), '\0', text.size()) != nullptr) return false;
  memcpy(out, text.c_str(), text.size());
  out[text.size()] = '\0';
  return true;
}

bool isHex(const char* text) { return text[strspn(text, "0123456789abcdefABCDEF")] == '\0'; }

// "H:MM" or "HH:MM". A missing value keeps the default already in `minutes`.
bool readTime(JsonVariantConst value, uint16_t& minutes) {
  if (value.isNull()) return true;
  char text[6];
  if (!copyString(value, text)) return false;
  const char* const colon = strchr(text, ':');
  if (colon == nullptr) return false;
  const size_t hourDigits = colon - text;
  if (hourDigits < 1 || hourDigits > 2 || strlen(colon + 1) != 2) return false;
  int hour = 0, minute = 0;
  for (const char* p = text; *p != '\0'; ++p) {
    if (p == colon) continue;
    if (*p < '0' || *p > '9') return false;
    int& number = p < colon ? hour : minute;
    number = number * 10 + (*p - '0');
  }
  if (hour > 23 || minute > 59) return false;
  minutes = static_cast<uint16_t>(hour * 60 + minute);
  return true;
}

// Each reader returns ok, or the first problem found.
constexpr ConfigResult kOk = {true, ""};

ConfigResult readNetworks(JsonVariantConst value, Config& config) {
  const JsonArrayConst list = value.as<JsonArrayConst>();
  if (list.isNull() || list.size() == 0) {
    return failure("wifi", "needs a list with at least one network");
  }
  if (list.size() > kMaxNetworks) return failure("wifi", "more than 8 networks");

  for (const JsonVariantConst entry : list) {
    WifiNetwork& network = config.networks[config.networkCount];
    char field[24];
    const auto fail = [&](const char* key, const char* problem) {
      snprintf(field, sizeof(field), "wifi[%u]%s", static_cast<unsigned>(config.networkCount), key);
      return failure(field, problem);
    };
    if (!entry.is<JsonObjectConst>()) return fail("", "must be an object with ssid and password");
    if (!copyString(entry["ssid"], network.ssid)) {
      return fail(".ssid", "must be 1 to 32 bytes long");
    }

    const JsonVariantConst password = entry["password"];
    const bool open = password.isNull() || password == "";
    if (!open && (!copyString(password, network.password) ||
                  strlen(network.password) < kMinPassword ||
                  (strlen(network.password) == kRawKeyLength && !isHex(network.password)))) {
      return fail(".password", "must be 8 to 63 characters, omit it for open networks");
    }

    const JsonVariantConst hidden = entry["hidden"];
    if (!hidden.isNull() && !hidden.is<bool>()) return fail(".hidden", "must be true or false");
    network.hidden = hidden.as<bool>();
    ++config.networkCount;
  }
  return kOk;
}

ConfigResult readLocation(JsonVariantConst location, Config& config) {
  constexpr char kMissing[] = "needs a name, or latitude and longitude";
  if (!location.is<JsonObjectConst>()) return failure("location", kMissing);

  const JsonVariantConst name = location["name"];
  const JsonVariantConst latitude = location["latitude"];
  const JsonVariantConst longitude = location["longitude"];
  config.hasCoordinates = !latitude.isNull() || !longitude.isNull();
  if (name.isNull() && !config.hasCoordinates) return failure("location", kMissing);
  if (!name.isNull() && !copyString(name, config.place)) {
    return failure("location.name", "must be 1 to 63 bytes of text");
  }
  if (config.hasCoordinates) {
    config.latitude = latitude.as<double>();
    config.longitude = longitude.as<double>();
    if (!latitude.is<double>() || !(config.latitude >= -90 && config.latitude <= 90)) {
      return failure("location.latitude", "must be a number from -90 to 90");
    }
    if (!longitude.is<double>() || !(config.longitude >= -180 && config.longitude <= 180)) {
      return failure("location.longitude", "must be a number from -180 to 180");
    }
  }
  return kOk;
}

ConfigResult readTimezone(JsonVariantConst value, Config& config) {
  TimeZone zone;
  if (!copyString(value, config.timezone) || !TimeZone::parse(config.timezone, zone)) {
    return failure("timezone", "needs a POSIX rule like CET-1CEST,M3.5.0,M10.5.0/3");
  }
  return kOk;
}

ConfigResult readNtpServers(JsonVariantConst value, Config& config) {
  if (!value.isNull() && !value.is<JsonArrayConst>()) {
    return failure("ntp_servers", "must be a list of host names");
  }
  const JsonArrayConst list = value.as<JsonArrayConst>();
  if (list.size() > kMaxNtpServers) return failure("ntp_servers", "more than 3 servers");
  for (const JsonVariantConst server : list) {
    if (!copyString(server, config.ntpServers[config.ntpServerCount])) {
      return failure("ntp_servers", "each must be a host name of 1 to 63 characters");
    }
    ++config.ntpServerCount;
  }
  if (config.ntpServerCount == 0) {
    strcpy(config.ntpServers[0], "pool.ntp.org");
    config.ntpServerCount = 1;
  }
  return kOk;
}

ConfigResult readSchedule(JsonVariantConst schedule, Config& config) {
  config.firstUpdate = 6 * 60;
  config.lastUpdate = 23 * 60;
  config.interval = 60;
  config.showTomorrowFrom = 20 * 60;
  if (schedule.isNull()) return kOk;
  if (!schedule.is<JsonObjectConst>()) return failure("schedule", "must be an object");

  constexpr char kTimeProblem[] = "must be a time from \"00:00\" to \"23:59\"";
  if (!readTime(schedule["first_update"], config.firstUpdate)) {
    return failure("schedule.first_update", kTimeProblem);
  }
  if (!readTime(schedule["last_update"], config.lastUpdate)) {
    return failure("schedule.last_update", kTimeProblem);
  }
  if (!readTime(schedule["show_tomorrow_from"], config.showTomorrowFrom)) {
    return failure("schedule.show_tomorrow_from", kTimeProblem);
  }
  if (config.lastUpdate < config.firstUpdate) {
    return failure("schedule.last_update", "must not be before first_update");
  }

  const JsonVariantConst interval = schedule["interval_minutes"];
  if (!interval.isNull()) {
    const int minutes = interval.is<int>() ? interval.as<int>() : 0;
    if (minutes < kMinInterval || minutes > kMaxInterval) {
      return failure("schedule.interval_minutes", "must be a whole number from 15 to 1440");
    }
    config.interval = static_cast<uint16_t>(minutes);
  }
  return kOk;
}

ConfigResult readBattery(JsonVariantConst battery, Config& config) {
  config.batteryCalibration = 1;
  if (battery.isNull()) return kOk;
  if (!battery.is<JsonObjectConst>()) return failure("battery", "must be an object");

  const JsonVariantConst monitor = battery["monitor"];
  if (!monitor.isNull() && !monitor.is<bool>()) {
    return failure("battery.monitor", "must be true or false");
  }
  config.hasBatteryMonitor = monitor.as<bool>();

  const JsonVariantConst calibration = battery["calibration"];
  if (!calibration.isNull()) {
    config.batteryCalibration = calibration.as<float>();
    if (!calibration.is<float>() ||
        !(config.batteryCalibration >= 0.8f && config.batteryCalibration <= 1.25f)) {
      return failure("battery.calibration", "must be a number from 0.8 to 1.25");
    }
  }
  return kOk;
}

}  // namespace

ConfigResult parseConfig(const char* json, size_t length, Config& out) {
  // Windows Notepad may save a UTF-8 byte order mark
  if (length >= 3 && memcmp(json, "\xEF\xBB\xBF", 3) == 0) {
    json += 3;
    length -= 3;
  }

  JsonDocument document;
  const DeserializationError error = deserializeJson(document, json, length);
  if (error == DeserializationError::EmptyInput) return failure("config.json", "the file is empty");
  if (error == DeserializationError::NoMemory) return failure("config.json", "out of memory");
  if (error) return failure("config.json", "not valid JSON, check commas, quotes and brackets");
  if (!document.is<JsonObject>()) return failure("config.json", "must be a JSON object { ... }");

  Config config{};
  ConfigResult result = readNetworks(document["wifi"], config);
  if (result.ok) result = readLocation(document["location"], config);
  if (result.ok) result = readTimezone(document["timezone"], config);
  if (result.ok) result = readNtpServers(document["ntp_servers"], config);
  if (result.ok) result = readSchedule(document["schedule"], config);
  if (result.ok) result = readBattery(document["battery"], config);
  if (result.ok) out = config;
  return result;
}
