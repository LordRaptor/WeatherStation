#include "core/open_meteo.h"

#include <ArduinoJson.h>

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t kSecondsPerHour = 3600;

// Readers return false for null, a wrong type or an implausible value.

bool readTemperature(JsonVariantConst value, int16_t& out) {
  if (!value.is<float>()) return false;
  const float celsius = value.as<float>();
  if (!(celsius >= -100.0f && celsius <= 100.0f)) return false;
  out = static_cast<int16_t>(lroundf(celsius * 10.0f));
  return true;
}

bool readRounded(JsonVariantConst value, float maximum, uint8_t& out) {
  if (!value.is<float>()) return false;
  const float number = value.as<float>();
  if (!(number >= 0.0f && number <= maximum)) return false;
  out = static_cast<uint8_t>(lroundf(number));
  return true;
}

bool readWind(JsonVariantConst value, uint8_t& out) { return readRounded(value, 255.0f, out); }

bool readWeatherCode(JsonVariantConst value, uint8_t& out) {
  return readRounded(value, 99.0f, out);
}

// The API has no probability for some hours and models
bool readRainProbability(JsonVariantConst value, uint8_t& out) {
  if (value.isNull()) {
    out = 0;
    return true;
  }
  return readRounded(value, 100.0f, out);
}

bool readTime(JsonVariantConst value, uint32_t& out) {
  if (!value.is<uint32_t>()) return false;
  out = value.as<uint32_t>();
  return out != 0;
}

// `value` in units of 1 / scale, or `unknown`
template <typename T>
T readOptional(JsonVariantConst value, float scale, float maximum, T unknown) {
  if (!value.is<float>()) return unknown;
  const float number = value.as<float>() * scale;
  return number >= 0.0f && number <= maximum ? static_cast<T>(lroundf(number)) : unknown;
}

// Calls store(index, value) for all `count` entries, with null if the array is not usable.
template <typename Store>
void forEachOptional(JsonVariantConst json, size_t count, const Store& store) {
  const JsonArrayConst values = json;
  if (values.size() != count) {
    for (size_t i = 0; i < count; ++i) store(i, JsonVariantConst());
    return;
  }
  size_t index = 0;
  for (JsonVariantConst value : values) store(index++, value);
}

bool readCurrent(JsonObjectConst json, CurrentWeather& out) {
  const JsonVariantConst isDay = json["is_day"];
  if (!isDay.is<int>()) return false;
  out.isDay = isDay.as<int>() != 0;
  return readTemperature(json["temperature_2m"], out.temperature) &&
         readTemperature(json["apparent_temperature"], out.feelsLike) &&
         readWeatherCode(json["weather_code"], out.weatherCode) &&
         readWind(json["wind_speed_10m"], out.wind);
}

// The arrays are walked with iterators because indexing a JSON array is linear.
bool readHours(JsonObjectConst json, Forecast& out) {
  const JsonArrayConst times = json["time"];
  const JsonArrayConst temperatures = json["temperature_2m"];
  const JsonArrayConst feelsLike = json["apparent_temperature"];
  const JsonArrayConst rain = json["precipitation_probability"];
  const JsonArrayConst codes = json["weather_code"];
  const JsonArrayConst winds = json["wind_speed_10m"];
  const size_t count = times.size();
  if (count == 0 || count > kMaxForecastHours || temperatures.size() != count ||
      feelsLike.size() != count || rain.size() != count || codes.size() != count ||
      winds.size() != count) {
    return false;
  }

  auto temperature = temperatures.begin();
  auto feels = feelsLike.begin();
  auto probability = rain.begin();
  auto code = codes.begin();
  auto wind = winds.begin();
  size_t index = 0;
  for (JsonVariantConst timeValue : times) {
    uint32_t time;
    if (!readTime(timeValue, time)) return false;
    if (index == 0) out.firstHour = time;
    if (time != out.firstHour + index * kSecondsPerHour) return false;

    HourForecast& hour = out.hours[index];
    if (!readTemperature(*temperature, hour.temperature) ||
        !readTemperature(*feels, hour.feelsLike) ||
        !readRainProbability(*probability, hour.rainProbability) ||
        !readWeatherCode(*code, hour.weatherCode) || !readWind(*wind, hour.wind)) {
      return false;
    }
    ++temperature;
    ++feels;
    ++probability;
    ++code;
    ++wind;
    ++index;
  }
  forEachOptional(json["relative_humidity_2m"], count, [&](size_t i, JsonVariantConst value) {
    out.hours[i].humidity = readOptional(value, 1, 100, kUnknown8);
  });
  forEachOptional(json["wind_gusts_10m"], count, [&](size_t i, JsonVariantConst value) {
    out.hours[i].gust = readOptional(value, 1, 254, kUnknown8);
  });
  forEachOptional(json["precipitation"], count, [&](size_t i, JsonVariantConst value) {
    out.hours[i].rain = readOptional(value, 10, 9999, kUnknown16);
  });
  forEachOptional(json["pressure_msl"], count, [&](size_t i, JsonVariantConst value) {
    out.hours[i].pressure = readOptional(value, 10, 11000, kUnknown16);
  });
  // The API's rain, gusts and precipitation codes cover the hour before their time. Move them
  // to the hour they describe; the last hour has no successor and keeps its own.
  for (size_t i = 0; i + 1 < count; ++i) {
    out.hours[i].rainProbability = out.hours[i + 1].rainProbability;
    out.hours[i].weatherCode = out.hours[i + 1].weatherCode;
    out.hours[i].rain = out.hours[i + 1].rain;
    out.hours[i].gust = out.hours[i + 1].gust;
  }
  out.hourCount = static_cast<uint8_t>(count);
  return true;
}

bool readDays(JsonObjectConst json, Forecast& out) {
  const JsonArrayConst times = json["time"];
  const JsonArrayConst codes = json["weather_code"];
  const JsonArrayConst highs = json["temperature_2m_max"];
  const JsonArrayConst lows = json["temperature_2m_min"];
  const size_t count = times.size();
  if (count == 0 || count > kMaxForecastDays || codes.size() != count ||
      highs.size() != count || lows.size() != count) {
    return false;
  }
  for (size_t i = 0; i < count; ++i) {
    DayForecast& day = out.days[i];
    if (!readTime(times[i], day.start) || !readWeatherCode(codes[i], day.weatherCode) ||
        !readTemperature(highs[i], day.high) || !readTemperature(lows[i], day.low)) {
      return false;
    }
    if (i > 0 && day.start <= out.days[i - 1].start) return false;
  }
  forEachOptional(json["sunrise"], count, [&](size_t i, JsonVariantConst value) {
    if (!readTime(value, out.days[i].sunrise)) out.days[i].sunrise = 0;
  });
  forEachOptional(json["sunset"], count, [&](size_t i, JsonVariantConst value) {
    if (!readTime(value, out.days[i].sunset)) out.days[i].sunset = 0;
  });
  forEachOptional(json["uv_index_max"], count, [&](size_t i, JsonVariantConst value) {
    out.days[i].uvIndex = readOptional(value, 10, 254, kUnknown8);
  });
  out.dayCount = static_cast<uint8_t>(count);
  return true;
}

// Keeps only the used fields, so the unit descriptions never reach the heap.
void buildForecastFilter(JsonDocument& filter) {
  for (const char* field : {"temperature_2m", "apparent_temperature", "weather_code", "is_day",
                            "wind_speed_10m"}) {
    filter["current"][field] = true;
  }
  for (const char* field : {"time", "temperature_2m", "apparent_temperature",
                            "precipitation_probability", "weather_code", "wind_speed_10m",
                            "relative_humidity_2m", "precipitation", "wind_gusts_10m",
                            "pressure_msl"}) {
    filter["hourly"][field] = true;
  }
  for (const char* field : {"time", "weather_code", "temperature_2m_max", "temperature_2m_min",
                            "sunrise", "sunset", "uv_index_max"}) {
    filter["daily"][field] = true;
  }
}

size_t checkedLength(int length, size_t size) {
  return length > 0 && static_cast<size_t>(length) < size ? static_cast<size_t>(length) : 0;
}

bool isUnreserved(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '-' || c == '_' || c == '.' || c == '~';
}

// Drops a UTF-8 character that was cut off at the end of a full buffer.
void trimPartialCharacter(char* text) {
  const size_t length = strlen(text);
  size_t start = length;
  while (start > 0 && (static_cast<uint8_t>(text[start - 1]) & 0xC0) == 0x80) --start;
  if (start == 0) return;
  const uint8_t lead = static_cast<uint8_t>(text[start - 1]);
  const size_t expected = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
  if (length - (start - 1) < expected) text[start - 1] = '\0';
}

bool readCoordinate(JsonVariantConst value, double limit, double& out) {
  if (!value.is<double>()) return false;
  out = value.as<double>();
  return out >= -limit && out <= limit;
}

}  // namespace

size_t buildForecastUrl(double latitude, double longitude, char* out, size_t size) {
  return checkedLength(
      snprintf(out, size,
               "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
               "&current=temperature_2m,apparent_temperature,weather_code,is_day,wind_speed_10m"
               "&hourly=temperature_2m,apparent_temperature,precipitation_probability,"
               "weather_code,wind_speed_10m,relative_humidity_2m,precipitation,wind_gusts_10m,"
               "pressure_msl"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,"
               "uv_index_max"
               "&timezone=auto&timeformat=unixtime&forecast_days=%u",
               latitude, longitude, static_cast<unsigned>(kMaxForecastDays)),
      size);
}

size_t buildGeocodingUrl(const char* place, char* out, size_t size) {
  static const char kPrefix[] = "https://geocoding-api.open-meteo.com/v1/search?name=";
  static const char kSuffix[] = "&count=1&language=en";
  static const char kHex[] = "0123456789ABCDEF";

  size_t length = sizeof(kPrefix) - 1;
  if (length >= size) return 0;
  memcpy(out, kPrefix, length);
  for (; *place != '\0'; ++place) {
    if (length + 3 >= size) return 0;
    if (isUnreserved(*place)) {
      out[length++] = *place;
    } else {
      const uint8_t byte = static_cast<uint8_t>(*place);
      out[length++] = '%';
      out[length++] = kHex[byte >> 4];
      out[length++] = kHex[byte & 0x0F];
    }
  }
  if (length + sizeof(kSuffix) > size) return 0;
  memcpy(out + length, kSuffix, sizeof(kSuffix));
  return length + sizeof(kSuffix) - 1;
}

bool parseForecast(const char* json, size_t length, uint32_t fetchedAt, Forecast& out) {
  JsonDocument filter;
  buildForecastFilter(filter);
  JsonDocument document;
  if (deserializeJson(document, json, length, DeserializationOption::Filter(filter))) return false;

  Forecast forecast{};
  forecast.fetchedAt = fetchedAt;
  if (!readCurrent(document["current"], forecast.current) ||
      !readHours(document["hourly"], forecast) || !readDays(document["daily"], forecast)) {
    return false;
  }
  const uint32_t end = forecast.firstHour + forecast.hourCount * kSecondsPerHour;
  if (fetchedAt < forecast.firstHour || fetchedAt >= end) return false;
  out = forecast;
  return true;
}

PlaceResult parsePlace(const char* json, size_t length, Place& out) {
  JsonDocument document;
  if (deserializeJson(document, json, length)) return PlaceResult::Invalid;

  // For an unknown name the API leaves `results` out and sends only its generation time
  const JsonVariantConst results = document["results"];
  if (results.isNull()) {
    return document["generationtime_ms"].is<float>() ? PlaceResult::NotFound
                                                     : PlaceResult::Invalid;
  }
  if (!results.is<JsonArrayConst>()) return PlaceResult::Invalid;
  if (results.size() == 0) return PlaceResult::NotFound;

  const JsonVariantConst first = results[0];
  const char* name = first["name"];
  const char* country = first["country"];
  Place place{};
  if (name == nullptr || name[0] == '\0' ||
      !readCoordinate(first["latitude"], 90.0, place.latitude) ||
      !readCoordinate(first["longitude"], 180.0, place.longitude)) {
    return PlaceResult::Invalid;
  }
  const bool hasCountry = country != nullptr && country[0] != '\0';
  const int labelLength = snprintf(place.label, sizeof(place.label), "%s%s%s", name,
                                   hasCountry ? ", " : "", hasCountry ? country : "");
  if (labelLength >= static_cast<int>(sizeof(place.label))) trimPartialCharacter(place.label);
  out = place;
  return PlaceResult::Found;
}
