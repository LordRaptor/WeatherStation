#include "core/schedule.h"

#include <algorithm>

namespace {

constexpr uint32_t kMinimumSleep = 10 * 60;
constexpr uint32_t kFirstRetry = 10 * 60;
constexpr uint32_t kSecondRetry = 20 * 60;
constexpr uint32_t kFallback = 60 * 60;

// The earliest slot at least kMinimumSleep away, so waking early due to drift does not fetch twice.
uint32_t nextSlot(const Config& config, const TimeZone& zone, uint32_t now) {
  const CivilTime today = zone.toLocal(now);
  const int interval = config.interval > 0 ? config.interval : 60;
  for (int day = today.day; day <= today.day + 2; ++day) {
    uint32_t best = 0;
    for (int minute = config.firstUpdate; minute <= config.lastUpdate; minute += interval) {
      // Not always ascending: a slot in the hour skipped in spring moves past later ones
      const uint32_t slot = zone.toUtc(today.year, today.month, day, minute);
      if (slot >= now + kMinimumSleep && (best == 0 || slot < best)) best = slot;
    }
    if (best != 0) return best;
  }
  return now + kFallback;  // only with a config that parseConfig would reject
}

}  // namespace

uint32_t nextUpdate(const Config& config, const TimeZone& zone, uint32_t now,
                    uint8_t consecutiveFailures) {
  const uint32_t slot = nextSlot(config, zone, now);
  if (consecutiveFailures != 1 && consecutiveFailures != 2) return slot;

  const uint32_t retry = now + (consecutiveFailures == 1 ? kFirstRetry : kSecondRetry);
  const CivilTime local = zone.toLocal(retry);
  const int minuteOfDay = local.hour * 60 + local.minute;
  const bool insideWindow = minuteOfDay >= config.firstUpdate && minuteOfDay <= config.lastUpdate;
  return insideWindow ? std::min(retry, slot) : slot;
}

bool isFirstUpdateOfDay(const TimeZone& zone, uint32_t previousUpdate, uint32_t now) {
  if (previousUpdate == 0) return true;
  const CivilTime before = zone.toLocal(previousUpdate);
  const CivilTime current = zone.toLocal(now);
  if (current.year != before.year) return current.year > before.year;
  if (current.month != before.month) return current.month > before.month;
  return current.day > before.day;
}
