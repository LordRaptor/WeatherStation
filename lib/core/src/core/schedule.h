#pragma once

#include <cstdint>

#include "core/time_zone.h"
#include "core/types.h"

// UTC time of the next scheduled wake. `consecutiveFailures` counts failed fetches, 0 = success.
// Many clients fetch at the full hour and overload the server, so any `random` number delays each
// slot by 5 to 8 minutes, and no wake falls close to a full hour.
uint32_t nextUpdate(const Config& config, const TimeZone& zone, uint32_t now,
                    uint8_t consecutiveFailures, uint32_t random);

// A wake can come early because the clock drifts. Up to 10 minutes before the `planned` time this
// returns the planned time, so that the update counts for its slot, otherwise `now`.
uint32_t effectiveTime(uint32_t planned, uint32_t now);

// Number of failed updates in a row after another update. Only scheduled ones count, and every day
// starts anew.
uint8_t countFailures(uint8_t previous, bool failed, bool isScheduled, bool isFirstOfDay);

// True when `now` is on a later local date than `previousUpdate` (0 = never updated).
bool isFirstUpdateOfDay(const TimeZone& zone, uint32_t previousUpdate, uint32_t now);

// The clock is synced once a day. True unless it is set and the last successful NTP sync
// (0 = never) was on the local date of `now`.
bool isNtpSyncDue(const TimeZone& zone, uint32_t lastSync, bool isClockSet, uint32_t now);
