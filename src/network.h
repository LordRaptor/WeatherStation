#pragma once

#include <cstddef>

#include "state.h"

// Joins the first configured network through which the weather server can be reached, sets the
// clock if a sync is due and fetches the forecast. The radio is off again afterwards. Updates the
// forecast, place, network and NTP time in `state` as far as it gets, and describes a failure in
// `error`. Otherwise reuses the last access point, but compares all of them once a day, after a
// failure and with `compareAccessPoints`.
Failure updateFromNetwork(State& state, bool compareAccessPoints, char* error, size_t errorSize);
