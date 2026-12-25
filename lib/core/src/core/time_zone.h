#pragma once

#include <cstdint>

struct CivilTime {
  int16_t year;
  uint8_t month;    // 1..12
  uint8_t day;      // 1..31
  uint8_t weekday;  // 0 = Sunday
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
};

// Local time from a POSIX TZ rule such as "CET-1CEST,M3.5.0,M10.5.0/3".
class TimeZone {
 public:
  // Accepts std/dst names (also "<+03>") and Mm.w.d rules. Leaves `out` untouched on failure.
  static bool parse(const char* posix, TimeZone& out);

  int32_t offsetAt(uint32_t utc) const;  // seconds east of UTC
  CivilTime toLocal(uint32_t utc) const;
  // `day` may overflow the month, so "tomorrow" is day + 1.
  uint32_t toUtc(int year, int month, int day, int minuteOfDay) const;

 private:
  struct Rule {
    uint8_t month = 0;
    uint8_t week = 0;
    uint8_t weekday = 0;
    int32_t secondOfDay = 7200;
  };

  static bool parseRule(const char*& p, Rule& out);
  static int64_t changeover(const Rule& rule, int year);

  int32_t standardOffset_ = 0;
  int32_t daylightOffset_ = 0;
  bool hasDaylight_ = false;
  Rule daylightStart_;
  Rule daylightEnd_;
};
