#include "core/schedule.h"

#include <algorithm>

namespace {

constexpr uint32_t kMinimumSleep = 10 * 60;
constexpr uint32_t kFirstRetry = 10 * 60;
constexpr uint32_t kSecondRetry = 20 * 60;
constexpr uint32_t kFallback = 60 * 60;
constexpr uint32_t kMinimumDelay = 5 * 60;  // of a wake after its slot
constexpr uint32_t kMaximumDelay = 8 * 60;
constexpr uint32_t kHour = 60 * 60;
constexpr uint32_t kBeforeHour = 60;

// The earliest slot whose delayed wake is at least kMinimumSleep away, because an update just before
// replaces it. The exception is a slot that brings the change to tomorrow's weather.
uint32_t nextSlot(const Config& config, const TimeZone& zone, uint32_t now, uint32_t delay) {
  const CivilTime today = zone.toLocal(now);
  const int interval = config.interval > 0 ? config.interval : 60;
  for (int day = today.day; day <= today.day + 2; ++day) {
    uint32_t best = 0;
    const uint32_t change = zone.toUtc(today.year, today.month, day, config.showTomorrowFrom);
    for (int minute = config.firstUpdate; minute <= config.lastUpdate; minute += interval) {
      // Not always ascending: a slot in the hour skipped in spring moves past later ones
      const uint32_t slot = zone.toUtc(today.year, today.month, day, minute);
      const bool bringsChange = now < change && change <= slot;
      if (slot + delay < now + kMinimumSleep && !bringsChange) continue;
      if (best == 0 || slot < best) best = slot;
    }
    if (best != 0) return best;
  }
  return now + kFallback;  // only with a config that parseConfig would reject
}

// Moves a wake close to a full hour to `delay` after it
uint32_t avoidFullHour(uint32_t wake, uint32_t delay) {
  const uint32_t hour = (wake + kBeforeHour) / kHour * kHour;
  return wake < hour + kMinimumDelay ? hour + delay : wake;
}

}  // namespace

uint32_t nextUpdate(const Config& config, const TimeZone& zone, uint32_t now,
                    uint8_t consecutiveFailures, uint32_t random) {
  const uint32_t delay = kMinimumDelay + random % (kMaximumDelay - kMinimumDelay);
  const uint32_t slot = avoidFullHour(nextSlot(config, zone, now, delay) + delay, delay);
  if (consecutiveFailures != 1 && consecutiveFailures != 2) return slot;

  const uint32_t retry = now + (consecutiveFailures == 1 ? kFirstRetry : kSecondRetry);
  const CivilTime local = zone.toLocal(retry);
  const int minuteOfDay = local.hour * 60 + local.minute;
  const bool insideWindow = minuteOfDay >= config.firstUpdate && minuteOfDay <= config.lastUpdate;
  return insideWindow ? std::min(avoidFullHour(retry, delay), slot) : slot;
}

uint32_t effectiveTime(uint32_t planned, uint32_t now) {
  return planned > now && planned - now < kMinimumSleep ? planned : now;
}

uint8_t countFailures(uint8_t previous, bool failed, bool isScheduled, bool isFirstOfDay) {
  if (!failed) return 0;
  if (!isScheduled) return previous;
  if (isFirstOfDay) return 1;
  return previous < UINT8_MAX ? previous + 1 : previous;
}

bool isFirstUpdateOfDay(const TimeZone& zone, uint32_t previousUpdate, uint32_t now) {
  if (previousUpdate == 0) return true;
  const CivilTime before = zone.toLocal(previousUpdate);
  const CivilTime current = zone.toLocal(now);
  if (current.year != before.year) return current.year > before.year;
  if (current.month != before.month) return current.month > before.month;
  return current.day > before.day;
}

bool isNtpSyncDue(const TimeZone& zone, uint32_t lastSync, bool isClockSet, uint32_t now) {
  if (!isClockSet || lastSync == 0) return true;
  const CivilTime last = zone.toLocal(lastSync);
  const CivilTime current = zone.toLocal(now);
  // A later date also counts: the clock was corrected backwards since
  return last.day != current.day || last.month != current.month || last.year != current.year;
}
