#include "core/time_zone.h"

#include <algorithm>

namespace {

constexpr int32_t kSecondsPerDay = 86400;

// Proleptic Gregorian calendar, days since 1970-01-01.
// Algorithms: https://howardhinnant.github.io/date_algorithms.html
int64_t daysFromCivil(int year, int month, int day) {
  if (month <= 2) --year;
  const int64_t era = (year >= 0 ? year : year - 399) / 400;
  const int yearOfEra = static_cast<int>(year - era * 400);
  const int dayOfYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
  const int dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * 146097 + dayOfEra - 719468;
}

void civilFromDays(int64_t days, CivilTime& out) {
  days += 719468;
  const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const int dayOfEra = static_cast<int>(days - era * 146097);
  const int yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
  const int dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const int shiftedMonth = (5 * dayOfYear + 2) / 153;
  const int month = shiftedMonth < 10 ? shiftedMonth + 3 : shiftedMonth - 9;
  out.year = static_cast<int16_t>(yearOfEra + era * 400 + (month <= 2 ? 1 : 0));
  out.month = static_cast<uint8_t>(month);
  out.day = static_cast<uint8_t>(dayOfYear - (153 * shiftedMonth + 2) / 5 + 1);
}

int weekdayFromDays(int64_t days) {  // 0 = Sunday; 1970-01-01 was a Thursday
  return static_cast<int>(((days + 4) % 7 + 7) % 7);
}

CivilTime civilFromSeconds(int64_t seconds) {
  int64_t days = seconds / kSecondsPerDay;
  int32_t secondOfDay = static_cast<int32_t>(seconds % kSecondsPerDay);
  if (secondOfDay < 0) {
    secondOfDay += kSecondsPerDay;
    --days;
  }
  CivilTime out{};
  civilFromDays(days, out);
  out.weekday = static_cast<uint8_t>(weekdayFromDays(days));
  out.hour = static_cast<uint8_t>(secondOfDay / 3600);
  out.minute = static_cast<uint8_t>(secondOfDay / 60 % 60);
  out.second = static_cast<uint8_t>(secondOfDay % 60);
  return out;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isLetter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

bool consume(const char*& p, char expected) {
  if (*p != expected) return false;
  ++p;
  return true;
}

// The parse functions advance `p` past what they accept.

bool parseName(const char*& p) {
  const bool quoted = consume(p, '<');
  int length = 0;
  while (isLetter(*p) || (quoted && (isDigit(*p) || *p == '+' || *p == '-'))) {
    ++p;
    ++length;
  }
  return length >= 3 && (!quoted || consume(p, '>'));
}

bool parseNumber(const char*& p, int min, int max, int& out) {
  if (!isDigit(*p)) return false;
  int value = 0;
  while (isDigit(*p)) {
    value = value * 10 + (*p++ - '0');
    if (value > max) return false;
  }
  out = value;
  return value >= min;
}

// [+-]h[:mm[:ss]]
bool parseTime(const char*& p, int maxHour, int32_t& seconds) {
  const bool negative = *p == '-';
  if (*p == '-' || *p == '+') ++p;
  int hour = 0, minute = 0, second = 0;
  if (!parseNumber(p, 0, maxHour, hour)) return false;
  if (consume(p, ':')) {
    if (!parseNumber(p, 0, 59, minute)) return false;
    if (consume(p, ':') && !parseNumber(p, 0, 59, second)) return false;
  }
  seconds = hour * 3600 + minute * 60 + second;
  if (negative) seconds = -seconds;
  return true;
}

}  // namespace

// ,Mm.w.d[/time]
bool TimeZone::parseRule(const char*& p, Rule& out) {
  int month = 0, week = 0, weekday = 0;
  if (!consume(p, ',') || !consume(p, 'M') || !parseNumber(p, 1, 12, month) || !consume(p, '.') ||
      !parseNumber(p, 1, 5, week) || !consume(p, '.') || !parseNumber(p, 0, 6, weekday)) {
    return false;
  }
  out.month = static_cast<uint8_t>(month);
  out.week = static_cast<uint8_t>(week);
  out.weekday = static_cast<uint8_t>(weekday);
  // The zone database uses up to a week in either direction, more than POSIX allows
  return !consume(p, '/') || parseTime(p, 167, out.secondOfDay);
}

bool TimeZone::parse(const char* posix, TimeZone& out) {
  if (posix == nullptr) return false;
  const char* p = posix;
  TimeZone zone;

  // POSIX offsets count west of UTC
  int32_t west = 0;
  if (!parseName(p) || !parseTime(p, 24, west)) return false;
  zone.standardOffset_ = -west;

  if (*p != '\0') {
    if (!parseName(p)) return false;
    zone.hasDaylight_ = true;
    zone.daylightOffset_ = zone.standardOffset_ + 3600;
    if (*p != ',') {
      if (!parseTime(p, 24, west)) return false;
      zone.daylightOffset_ = -west;
    }
    if (!parseRule(p, zone.daylightStart_) || !parseRule(p, zone.daylightEnd_)) return false;
  }
  if (*p != '\0') return false;
  out = zone;
  return true;
}

// Local wall clock time of a changeover, as seconds since 1970-01-01 00:00 local.
int64_t TimeZone::changeover(const Rule& rule, int year) {
  const int64_t firstOfMonth = daysFromCivil(year, rule.month, 1);
  const int64_t nextMonth =
      rule.month == 12 ? daysFromCivil(year + 1, 1, 1) : daysFromCivil(year, rule.month + 1, 1);
  int64_t day = firstOfMonth + (rule.weekday - weekdayFromDays(firstOfMonth) + 7) % 7 +
                7 * (rule.week - 1);
  if (day >= nextMonth) day -= 7;  // week 5 means the last one
  return day * kSecondsPerDay + rule.secondOfDay;
}

int32_t TimeZone::offsetAt(uint32_t utc) const {
  if (!hasDaylight_) return standardOffset_;
  const int64_t now = utc;
  const int year = civilFromSeconds(now + standardOffset_).year;
  const int64_t start = changeover(daylightStart_, year) - standardOffset_;
  const int64_t end = changeover(daylightEnd_, year) - daylightOffset_;
  // In the southern hemisphere daylight saving spans the new year
  const bool daylight = start < end ? now >= start && now < end : now >= start || now < end;
  return daylight ? daylightOffset_ : standardOffset_;
}

CivilTime TimeZone::toLocal(uint32_t utc) const {
  return civilFromSeconds(static_cast<int64_t>(utc) + offsetAt(utc));
}

uint32_t TimeZone::toUtc(int year, int month, int day, int minuteOfDay) const {
  const int64_t local = (daysFromCivil(year, month, 1) + day - 1) * kSecondsPerDay +
                        static_cast<int64_t>(minuteOfDay) * 60;
  if (!hasDaylight_) return static_cast<uint32_t>(local - standardOffset_);
  // The larger offset gives the earlier instant, so a repeated hour resolves to its first pass.
  // A skipped time matches neither and moves forward by the size of the gap.
  const int32_t larger = std::max(standardOffset_, daylightOffset_);
  const int32_t smaller = std::min(standardOffset_, daylightOffset_);
  const uint32_t earlier = static_cast<uint32_t>(local - larger);
  return offsetAt(earlier) == larger ? earlier : static_cast<uint32_t>(local - smaller);
}
