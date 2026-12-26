#pragma once

#include <cstddef>
#include <cstdint>

// Plain data shared by all modules. Kept trivially copyable because it lives in RTC memory.

constexpr size_t kMaxNetworks = 8;
constexpr size_t kMaxNtpServers = 3;
constexpr size_t kMaxForecastDays = 6;
constexpr size_t kMaxForecastHours = kMaxForecastDays * 24 + 1;  // +1: a day can have 25 hours

struct WifiNetwork {
  char ssid[33];
  char password[65];  // empty = open network
  bool hidden;
};

struct Config {
  WifiNetwork networks[kMaxNetworks];
  uint8_t networkCount;

  bool hasCoordinates;  // coordinates take precedence over the place name
  double latitude;
  double longitude;
  char place[64];

  char timezone[64];  // POSIX rule
  char ntpServers[kMaxNtpServers][64];
  uint8_t ntpServerCount;

  // Minutes since local midnight, except the interval
  uint16_t firstUpdate;
  uint16_t lastUpdate;
  uint16_t interval;
  uint16_t showTomorrowFrom;

  bool hasBatteryMonitor;    // a voltage divider is connected
  float batteryCalibration;  // factor for the measured voltage
};

// Temperatures are in tenths of a degree Celsius, times are UTC epoch seconds.
struct CurrentWeather {
  int16_t temperature;
  int16_t feelsLike;
  uint8_t weatherCode;  // WMO code
  uint8_t wind;         // km/h
  bool isDay;
};

// The values for the details screen are optional.
constexpr uint8_t kUnknown8 = UINT8_MAX;
constexpr uint16_t kUnknown16 = UINT16_MAX;

// Describes the hour that starts at firstHour + index * 3600. Rain, gusts and weather code cover
// that hour (the API reports them at its end), the other values are those at its start.
struct HourForecast {
  int16_t temperature;
  int16_t feelsLike;
  uint8_t rainProbability;  // percent
  uint8_t weatherCode;
  uint8_t wind;
  uint8_t humidity;   // percent, or kUnknown8
  uint8_t gust;       // km/h, or kUnknown8
  uint16_t rain;      // or melted snow, tenths of a millimetre, or kUnknown16
  uint16_t pressure;  // at sea level, tenths of a hectopascal, or kUnknown16
};

struct DayForecast {
  // Local midnight by the UTC offset at the time of the request. After a daylight saving change it
  // is an hour off, so take the date from start + 12 h.
  uint32_t start;
  int16_t high;
  int16_t low;
  uint8_t weatherCode;
  uint8_t uvIndex;  // maximum in tenths, or kUnknown8
  uint32_t sunrise;  // 0 = unknown or none
  uint32_t sunset;
};

struct Forecast {
  uint32_t fetchedAt;  // 0 = no forecast
  CurrentWeather current;
  uint32_t firstHour;  // time of hours[0], one entry per hour from there
  uint8_t hourCount;
  uint8_t dayCount;
  HourForecast hours[kMaxForecastHours];
  DayForecast days[kMaxForecastDays];
};

static_assert(sizeof(Config) + sizeof(Forecast) < 4096, "must fit in RTC memory");
