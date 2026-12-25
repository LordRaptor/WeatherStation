#pragma once

#include <cstdint>

#include "core/time_zone.h"
#include "core/types.h"

// UTC time of the next scheduled wake. `consecutiveFailures` counts failed fetches, 0 = success.
uint32_t nextUpdate(const Config& config, const TimeZone& zone, uint32_t now,
                    uint8_t consecutiveFailures);

// True when `now` is on a later local date than `previousUpdate` (0 = never updated).
bool isFirstUpdateOfDay(const TimeZone& zone, uint32_t previousUpdate, uint32_t now);
