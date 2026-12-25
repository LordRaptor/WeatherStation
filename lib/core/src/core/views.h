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
  char heading[40];  // "Tomorrow, Sat 10 October", empty for today
  Icon icon;
  int16_t temperature;
  int16_t feelsLike;
  int16_t wind;
  int16_t high;  // of the hours in the chart
  int16_t low;
  bool hasNightLow;  // only in the morning
  int16_t nightLow;  // from 00:00 to 07:00
  char rainLine[32];  // "Rain from 15:00"
  bool offline;
  char updated[40];  // "Updated 07:00" or "Offline, data from Fri 07:00"
  int16_t hourTemperatures[kChartHours];
  uint8_t hourRain[kChartHours];
  int8_t currentHourIndex;  // into the chart, -1 = before it, kChartHours = after it
  PartOfDay parts[4];       // Morning, Midday, Afternoon, Evening
  DayColumn days[4];
  uint8_t dayCount;
};

// `nextUpdate` is the time of the next planned update, until which the view stays on the display.
// Returns false if the forecast does not cover both `now` and the day to show.
bool buildWeatherView(const Forecast& forecast, const Config& config, const TimeZone& zone,
                      uint32_t now, uint32_t nextUpdate, bool lastFetchFailed, WeatherView& out);
