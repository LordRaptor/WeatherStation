#pragma once

#include <cstdint>

#include "core/time_zone.h"
#include "core/types.h"

constexpr int kChartFirstHour = 7;
constexpr int kChartHours = 16;  // 07..22 local

enum class Icon : uint8_t {
  Clear,
  PartlyCloudy,
  Overcast,
  Fog,
  Drizzle,
  Showers,
  Rain,
  HeavyRain,
  Snow,
  HeavySnow,
  Thunder,
  Hail,
  FreezingRain,  // the most dangerous one
  ClearNight,
  PartlyCloudyNight,
  ShowersNight
};

Icon iconFor(uint8_t weatherCode, bool isDay = true);

// Temperatures in views are whole degrees Celsius.
struct DayColumn {
  char label[4];  // "Sat"
  Icon icon;
  int16_t high;
  int16_t low;
};

struct PartOfDay {
  Icon icon;
  int16_t temperature;
  uint8_t rainProbability;
  bool isCurrent;
};

struct WeatherView {
  bool tomorrow;     // chart, parts, high and low show tomorrow
  char date[24];     // today: "Fri 9 October"
  char heading[40];  // "Tomorrow, Sat 10 October", empty for today. Without "Tomorrow" when paused
  Icon icon;
  int16_t temperature;
  int16_t feelsLike;
  int16_t wind;
  int16_t high;  // of the hours in the chart
  int16_t low;
  bool hasNightLow;  // only in the morning
  int16_t nightLow;  // from 00:00 to 07:00
  char rainLine[32];  // "Rain from 15:00"
  bool offline;      // `updated` is a warning
  bool paused;       // no updates until the morning
  bool batteryLow;   // set by the caller
  char updated[40];  // "Updated 07:00", "Offline, data from Fri 07:00" or "Paused until 06:06"
  int16_t hourTemperatures[kChartHours];
  uint8_t hourRain[kChartHours];
  int8_t currentHourIndex;  // into the chart, -1 = before it, kChartHours = after it
  PartOfDay parts[4];       // Morning, Midday, Afternoon, Evening
  DayColumn days[4];
  uint8_t dayCount;
};

// All numbers for today from midnight to midnight, also while the other views show tomorrow.
struct DetailsView {
  static constexpr int kHours = 24;
  static constexpr int kRows = 8;
  char heading[40];  // "Today, Fri 9 October", without "Today" when paused
  bool offline;
  bool paused;
  bool batteryLow;   // set by the caller
  char updated[40];  // as in WeatherView
  int8_t currentHour;
  int16_t temperatures[kHours];  // tenths of a degree, like feelsLike
  int16_t feelsLike[kHours];
  char temperatureLine[64];
  bool hasHumidity;
  uint8_t humidity[kHours];
  char humidityLine[32];
  bool hasRain;
  uint16_t rain[kHours];  // tenths of a millimetre
  char rainLine[48];
  struct {
    const char* label;
    char value[16];
  } rows[kRows];
};

// Replaces the text about the age of the data after an update by the user has failed. Otherwise it
// would look as if the button did not work.
void showFailedUpdate(const Forecast& forecast, const TimeZone& zone, WeatherView& view);
void showFailedUpdate(const Forecast& forecast, const TimeZone& zone, DetailsView& view);

// `nextUpdate` is the time of the next planned update, until which the view stays on the display.
// Returns false if the forecast does not cover both `now` and the day to show.
bool buildWeatherView(const Forecast& forecast, const Config& config, const TimeZone& zone,
                      uint32_t now, uint32_t nextUpdate, bool lastFetchFailed, WeatherView& out);

// Like buildWeatherView. Unknown values become "-".
bool buildDetailsView(const Forecast& forecast, const Config& config, const TimeZone& zone,
                      uint32_t now, uint32_t nextUpdate, bool lastFetchFailed, DetailsView& out);
