#include "core/views.h"

#include <algorithm>
#include <cstdio>

namespace {

constexpr uint32_t kSecondsPerHour = 3600;
constexpr uint32_t kMaxCurrentAge = 2 * kSecondsPerHour;
constexpr uint8_t kWetProbability = 50;
constexpr int kLastRainHour = 22;

// The hourly data does not say whether it is dark, so stale data uses fixed hours.
constexpr int kDaylightFirstHour = 7;
constexpr int kDaylightEndHour = 20;

constexpr int kPartCount = 4;
constexpr int kNightLowEndHour = 12;  // shown before this
constexpr int kPartBounds[kPartCount + 1] = {6, 11, 14, 18, 22};  // end exclusive

const char* const kWeekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* const kMonths[] = {"January",   "February", "March",    "April",
                               "May",       "June",     "July",     "August",
                               "September", "October",  "November", "December"};

// Tenths to whole degrees, half away from zero. `count` averages a sum.
int16_t toDegrees(int32_t tenths, int32_t count = 1) {
  const int32_t divisor = 10 * count;
  const int32_t half = tenths < 0 ? -divisor / 2 : divisor / 2;
  return static_cast<int16_t>((tenths + half) / divisor);
}

// Icons are declared in order of severity, night versions last.
Icon moreSevere(Icon a, Icon b) { return std::max(a, b); }

// The API applies the UTC offset of the moment of the request to all days. After a daylight saving
// change a day therefore starts an hour off local midnight, but its middle is always on the right
// date.
CivilTime dateOf(const TimeZone& zone, const DayForecast& day) {
  return zone.toLocal(day.start + 12 * kSecondsPerHour);
}

int findDay(const Forecast& forecast, const TimeZone& zone, const CivilTime& date) {
  for (int i = 0; i < forecast.dayCount; ++i) {
    const CivilTime day = dateOf(zone, forecast.days[i]);
    if (day.day == date.day && day.month == date.month && day.year == date.year) return i;
  }
  return -1;
}

// Index into the hours, -1 if not covered.
int findHour(const Forecast& forecast, uint32_t utc) {
  if (utc < forecast.firstHour) return -1;
  const uint32_t index = (utc - forecast.firstHour) / kSecondsPerHour;
  return index < forecast.hourCount ? static_cast<int>(index) : -1;
}

const char* rainKind(uint8_t weatherCode) {
  const Icon icon = iconFor(weatherCode);
  if (icon == Icon::FreezingRain) return "Freezing rain";
  return icon == Icon::Snow || icon == Icon::HeavySnow ? "Snow" : "Rain";
}

// The daily weather code can hide freezing rain behind snow or a thunderstorm.
bool hasFreezingRain(const Forecast& forecast, const TimeZone& zone, const CivilTime& date) {
  const uint32_t end = zone.toUtc(date.year, date.month, date.day + 1, 0);
  for (uint32_t utc = zone.toUtc(date.year, date.month, date.day, 0); utc < end;
       utc += kSecondsPerHour) {
    const int index = findHour(forecast, utc);
    if (index >= 0 && iconFor(forecast.hours[index].weatherCode) == Icon::FreezingRain) return true;
  }
  return false;
}

// Considers the hours from index `first` to index `last` inclusive. Freezing rain comes before any
// other rain.
void writeRainLine(const Forecast& forecast, const TimeZone& zone, int first, int last,
                   bool startsNow, WeatherView& view) {
  const auto isFreezing = [&](int i) {
    return forecast.hours[i].rainProbability >= kWetProbability &&
           iconFor(forecast.hours[i].weatherCode) == Icon::FreezingRain;
  };
  bool freezing = false;
  for (int i = first; i <= last; ++i) freezing = freezing || isFreezing(i);
  const auto isWet = [&](int i) {
    return freezing ? isFreezing(i) : forecast.hours[i].rainProbability >= kWetProbability;
  };
  const auto hourOf = [&](int i) {
    return static_cast<unsigned>(zone.toLocal(forecast.firstHour + i * kSecondsPerHour).hour);
  };

  int wet = first;
  while (wet <= last && !isWet(wet)) ++wet;
  if (wet > last) {
    snprintf(view.rainLine, sizeof(view.rainLine), "No rain expected");
    return;
  }

  const char* kind = rainKind(forecast.hours[wet].weatherCode);
  if (!startsNow || wet > first) {
    snprintf(view.rainLine, sizeof(view.rainLine), "%s from %02u:00", kind, hourOf(wet));
    return;
  }

  int dry = first;
  while (dry <= last && isWet(dry)) ++dry;
  if (dry > last) {
    snprintf(view.rainLine, sizeof(view.rainLine), "%s all day", kind);
  } else {
    snprintf(view.rainLine, sizeof(view.rainLine), "%s until %02u:00", kind, hourOf(dry));
  }
}

// True if no update comes before the next morning. The image must then stay right after midnight.
// Compared with the last fetch, so that a button press late in the night does not end the pause.
bool isPaused(const Forecast& forecast, const Config& config, const TimeZone& zone, uint32_t now,
              uint32_t nextUpdate) {
  constexpr uint32_t kTolerance = 15 * 60;  // for the random delay and a skipped slot
  if (nextUpdate <= now) return false;
  const CivilTime today = zone.toLocal(now);
  const bool isBeforeFirst = today.hour * 60 + today.minute < config.firstUpdate;
  const bool isNextDay = nextUpdate >= zone.toUtc(today.year, today.month, today.day + 1, 0);
  return (isBeforeFirst || isNextDay) &&
         nextUpdate > forecast.fetchedAt + config.interval * 60 + kTolerance;
}

// Fills the members about the age of the data, which both views have.
template <typename View>
void writeUpdated(const Forecast& forecast, const Config& config, const TimeZone& zone,
                  uint32_t now, uint32_t nextUpdate, bool lastFetchFailed, View& view) {
  const uint32_t shownUntil = std::max(now, nextUpdate);
  view.offline = lastFetchFailed && shownUntil > forecast.fetchedAt + kMaxCurrentAge;
  view.paused = isPaused(forecast, config, zone, now, nextUpdate);
  const bool showsNext = view.paused && !view.offline;
  const CivilTime time = zone.toLocal(showsNext ? nextUpdate : forecast.fetchedAt);
  const unsigned hour = time.hour;
  const unsigned minute = time.minute;
  if (view.offline) {
    snprintf(view.updated, sizeof(view.updated), "Offline, data from %s %02u:%02u",
             kWeekdays[time.weekday], hour, minute);
  } else {
    snprintf(view.updated, sizeof(view.updated), "%s %02u:%02u",
             showsNext ? "Paused until" : "Updated", hour, minute);
  }
}

template <typename View>
void writeFailedUpdate(const Forecast& forecast, const TimeZone& zone, View& view) {
  if (view.offline) return;  // says more
  view.offline = true;
  const CivilTime time = zone.toLocal(forecast.fetchedAt);
  snprintf(view.updated, sizeof(view.updated), "Update failed, data %02u:%02u",
           static_cast<unsigned>(time.hour), static_cast<unsigned>(time.minute));
}

// The clock can be slightly behind the time of the fetch after a sync
bool isCurrentStale(const Forecast& forecast, uint32_t now) {
  return now > forecast.fetchedAt && now - forecast.fetchedAt > kMaxCurrentAge;
}

PartOfDay summarize(const HourForecast* const* hours, int count) {
  PartOfDay part{Icon::Clear, 0, 0, false};
  int32_t sum = 0;
  for (int i = 0; i < count; ++i) {
    sum += hours[i]->temperature;
    part.rainProbability = std::max(part.rainProbability, hours[i]->rainProbability);
    part.icon = moreSevere(part.icon, iconFor(hours[i]->weatherCode));
  }
  part.temperature = toDegrees(sum, count);
  return part;
}

}  // namespace

Icon iconFor(uint8_t weatherCode, bool isDay) {
  switch (weatherCode) {
    case 0:
    case 1:
      return isDay ? Icon::Clear : Icon::ClearNight;
    case 2:
      return isDay ? Icon::PartlyCloudy : Icon::PartlyCloudyNight;
    case 45:
    case 48:
      return Icon::Fog;
    case 51:
    case 53:
    case 55:
      return Icon::Drizzle;
    case 56:
    case 57:
    case 66:
    case 67:
      return Icon::FreezingRain;
    case 61:
    case 63:
      return Icon::Rain;
    case 65:
    case 82:
      return Icon::HeavyRain;
    case 71:
    case 73:
    case 77:
    case 85:
      return Icon::Snow;
    case 75:
    case 86:
      return Icon::HeavySnow;
    case 80:
    case 81:
      return isDay ? Icon::Showers : Icon::ShowersNight;
    case 95:
      return Icon::Thunder;
    case 96:
    case 99:
      return Icon::Hail;
    default:
      return Icon::Overcast;
  }
}

bool buildWeatherView(const Forecast& forecast, const Config& config, const TimeZone& zone,
                      uint32_t now, uint32_t nextUpdate, bool lastFetchFailed, WeatherView& out) {
  if (forecast.fetchedAt == 0) return false;
  const int currentHour = findHour(forecast, now);
  if (currentHour < 0) return false;

  WeatherView view{};
  const CivilTime today = zone.toLocal(now);
  view.tomorrow = today.hour * 60 + today.minute >= config.showTomorrowFrom;
  const auto utcOfShownDay = [&](int hour) {
    return zone.toUtc(today.year, today.month, today.day + (view.tomorrow ? 1 : 0), hour * 60);
  };
  const CivilTime shown = zone.toLocal(utcOfShownDay(12));
  const int shownDay = findDay(forecast, zone, shown);
  if (shownDay < 0) return false;

  // Hours 06 to 22 of the shown day: the parts of the day, the chart and the rain line
  constexpr int kFirstHour = kPartBounds[0];
  constexpr int kHourCount = kLastRainHour - kFirstHour + 1;
  static_assert(kFirstHour <= kChartFirstHour &&
                    kChartFirstHour + kChartHours == kFirstHour + kHourCount,
                "the chart must lie within these hours");
  const HourForecast* hours[kHourCount];
  for (int i = 0; i < kHourCount; ++i) {
    const int index = findHour(forecast, utcOfShownDay(kFirstHour + i));
    if (index < 0) return false;
    hours[i] = &forecast.hours[index];
  }

  snprintf(view.date, sizeof(view.date), "%s %u %s", kWeekdays[today.weekday],
           static_cast<unsigned>(today.day), kMonths[today.month - 1]);
  writeUpdated(forecast, config, zone, now, nextUpdate, lastFetchFailed, view);
  if (view.tomorrow) {
    snprintf(view.heading, sizeof(view.heading), "%s%s %u %s", view.paused ? "" : "Tomorrow, ",
             kWeekdays[shown.weekday], static_cast<unsigned>(shown.day), kMonths[shown.month - 1]);
  }

  if (isCurrentStale(forecast, now)) {
    const HourForecast& hour = forecast.hours[currentHour];
    const bool isDay = today.hour >= kDaylightFirstHour && today.hour < kDaylightEndHour;
    view.icon = iconFor(hour.weatherCode, isDay);
    view.temperature = toDegrees(hour.temperature);
    view.feelsLike = toDegrees(hour.feelsLike);
    view.wind = hour.wind;
  } else {
    view.icon = iconFor(forecast.current.weatherCode, forecast.current.isDay);
    view.temperature = toDegrees(forecast.current.temperature);
    view.feelsLike = toDegrees(forecast.current.feelsLike);
    view.wind = forecast.current.wind;
  }

  const int lastRainHour = findHour(forecast, utcOfShownDay(kLastRainHour));
  if (view.tomorrow) {
    writeRainLine(forecast, zone, findHour(forecast, utcOfShownDay(kFirstHour)), lastRainHour,
                  false, view);
  } else {
    writeRainLine(forecast, zone, currentHour, std::max(currentHour, lastRainHour), true, view);
  }

  for (int i = 0; i < kChartHours; ++i) {
    const HourForecast& hour = *hours[kChartFirstHour - kFirstHour + i];
    view.hourTemperatures[i] = toDegrees(hour.temperature);
    view.hourRain[i] = hour.rainProbability;
  }
  const auto range =
      std::minmax_element(view.hourTemperatures, view.hourTemperatures + kChartHours);
  view.low = *range.first;
  view.high = *range.second;

  // For the roads in the morning. The forecast can start after midnight, so take the hours it has.
  if (!view.tomorrow && today.hour < kNightLowEndHour) {
    const int last = findHour(forecast, utcOfShownDay(kChartFirstHour));
    const int first = std::max(findHour(forecast, utcOfShownDay(0)), 0);
    int16_t lowest = forecast.hours[first].temperature;
    for (int i = first; i <= last; ++i) lowest = std::min(lowest, forecast.hours[i].temperature);
    view.hasNightLow = true;
    view.nightLow = toDegrees(lowest);
  }
  const int chartIndex = std::min(std::max(today.hour - kChartFirstHour, -1), kChartHours);
  view.currentHourIndex = static_cast<int8_t>(view.tomorrow ? -1 : chartIndex);

  for (int i = 0; i < kPartCount; ++i) {
    const int first = kPartBounds[i];
    const int end = kPartBounds[i + 1];
    view.parts[i] = summarize(&hours[first - kFirstHour], end - first);
    view.parts[i].isCurrent = !view.tomorrow && today.hour >= first && today.hour < end;
  }

  constexpr int kMaxColumns = sizeof(view.days) / sizeof(view.days[0]);
  for (int i = shownDay + 1; i < forecast.dayCount && view.dayCount < kMaxColumns; ++i) {
    const DayForecast& day = forecast.days[i];
    DayColumn& column = view.days[view.dayCount++];
    const CivilTime date = dateOf(zone, day);
    snprintf(column.label, sizeof(column.label), "%s", kWeekdays[date.weekday]);
    column.icon =
        hasFreezingRain(forecast, zone, date) ? Icon::FreezingRain : iconFor(day.weatherCode);
    column.high = toDegrees(day.high);
    column.low = toDegrees(day.low);
  }

  out = view;
  return true;
}

bool buildDetailsView(const Forecast& forecast, const Config& config, const TimeZone& zone,
                      uint32_t now, uint32_t nextUpdate, bool lastFetchFailed, DetailsView& out) {
  if (forecast.fetchedAt == 0) return false;
  const int current = findHour(forecast, now);
  const CivilTime today = zone.toLocal(now);
  const auto utcOf = [&](int hour) {
    return zone.toUtc(today.year, today.month, today.day, hour * 60);
  };
  const int day = findDay(forecast, zone, today);
  if (current < 0 || day < 0 || findHour(forecast, utcOf(DetailsView::kHours - 1)) < 0) {
    return false;
  }

  DetailsView view{};
  writeUpdated(forecast, config, zone, now, nextUpdate, lastFetchFailed, view);
  snprintf(view.heading, sizeof(view.heading), "%s%s %u %s", view.paused ? "" : "Today, ",
           kWeekdays[today.weekday], static_cast<unsigned>(today.day), kMonths[today.month - 1]);
  view.currentHour = static_cast<int8_t>(today.hour);

  view.hasHumidity = view.hasRain = true;
  uint32_t totalRain = 0;
  int gust = -1;
  for (int i = 0; i < DetailsView::kHours; ++i) {
    // After a daylight saving change the forecast can start after midnight
    const int index = std::max(findHour(forecast, utcOf(i)), 0);
    const HourForecast& hour = forecast.hours[index];
    view.temperatures[i] = hour.temperature;
    view.feelsLike[i] = hour.feelsLike;
    view.humidity[i] = hour.humidity;
    view.hasHumidity = view.hasHumidity && hour.humidity != kUnknown8;
    // The hour that is repeated in autumn is one bar with the rain of both
    const uint32_t end = i + 1 < DetailsView::kHours
                             ? utcOf(i + 1)
                             : zone.toUtc(today.year, today.month, today.day + 1, 0);
    for (uint32_t utc = utcOf(i); utc < end; utc += kSecondsPerHour) {
      const int part = findHour(forecast, utc);
      if (part < 0) continue;
      if (forecast.hours[part].rain == kUnknown16) {
        view.hasRain = false;
      } else {
        view.rain[i] += forecast.hours[part].rain;
      }
      if (forecast.hours[part].gust != kUnknown8) {
        gust = std::max<int>(gust, forecast.hours[part].gust);
      }
    }
    totalRain += view.rain[i];
  }

  const auto temperatures =
      std::minmax_element(view.temperatures, view.temperatures + DetailsView::kHours);
  const auto feels = std::minmax_element(view.feelsLike, view.feelsLike + DetailsView::kHours);
  snprintf(view.temperatureLine, sizeof(view.temperatureLine),
           "Temperature %d° to %d°, dots = feels like %d° to %d°", toDegrees(*temperatures.first),
           toDegrees(*temperatures.second), toDegrees(*feels.first), toDegrees(*feels.second));
  if (view.hasHumidity) {
    const auto range = std::minmax_element(view.humidity, view.humidity + DetailsView::kHours);
    snprintf(view.humidityLine, sizeof(view.humidityLine), "Humidity %u%% to %u%%", *range.first,
             *range.second);
  } else {
    snprintf(view.humidityLine, sizeof(view.humidityLine), "Humidity unknown");
  }
  const uint16_t* wettest = std::max_element(view.rain, view.rain + DetailsView::kHours);
  if (!view.hasRain) {
    snprintf(view.rainLine, sizeof(view.rainLine), "Rain unknown");
  } else if (totalRain == 0) {
    snprintf(view.rainLine, sizeof(view.rainLine), "Rain or snow 0 mm");
  } else {
    snprintf(view.rainLine, sizeof(view.rainLine), "Rain or snow %u.%u mm, most at %02d:00",
             static_cast<unsigned>(totalRain / 10), static_cast<unsigned>(totalRain % 10),
             static_cast<int>(wettest - view.rain));
  }

  int row = 0;
  const auto next = [&](const char* label) -> char* {
    view.rows[row].label = label;
    char* value = view.rows[row++].value;
    snprintf(value, sizeof(view.rows[0].value), "-");
    return value;
  };
  constexpr size_t kSize = sizeof(view.rows[0].value);
  const HourForecast& hour = forecast.hours[current];
  char* value = next("Humidity");
  if (hour.humidity != kUnknown8) snprintf(value, kSize, "%u%%", hour.humidity);
  value = next("Pressure");
  if (hour.pressure != kUnknown16) snprintf(value, kSize, "%u hPa", (hour.pressure + 5) / 10);
  value = next("Trend");
  const uint16_t before = forecast.hours[std::max(current - 3, 0)].pressure;
  if (hour.pressure != kUnknown16 && before != kUnknown16) {
    const int change = hour.pressure - before;
    snprintf(value, kSize, "%s", change >= 10 ? "rising" : change <= -10 ? "falling" : "steady");
  }
  value = next("Wind");
  snprintf(value, kSize, "%u km/h",
           isCurrentStale(forecast, now) ? hour.wind : forecast.current.wind);
  value = next("Max gust");
  if (gust >= 0) snprintf(value, kSize, "%d km/h", gust);
  value = next("Max UV");
  const DayForecast& shown = forecast.days[day];
  if (shown.uvIndex != kUnknown8) {
    snprintf(value, kSize, "%u.%u", shown.uvIndex / 10, shown.uvIndex % 10);
  }
  const auto writeTime = [&](char* text, uint32_t utc) {
    if (utc == 0) return;
    const CivilTime time = zone.toLocal(utc);
    snprintf(text, kSize, "%02u:%02u", static_cast<unsigned>(time.hour),
             static_cast<unsigned>(time.minute));
  };
  writeTime(next("Sunrise"), shown.sunrise);
  writeTime(next("Sunset"), shown.sunset);
  out = view;
  return true;
}

void showFailedUpdate(const Forecast& forecast, const TimeZone& zone, WeatherView& view) {
  writeFailedUpdate(forecast, zone, view);
}

void showFailedUpdate(const Forecast& forecast, const TimeZone& zone, DetailsView& view) {
  writeFailedUpdate(forecast, zone, view);
}
