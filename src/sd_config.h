#pragma once

#include <cstddef>

#include "core/types.h"

enum class SdResult { Ok, NoCard, NoFile, Invalid };

// Reads /config.json from the SD card, which is only powered during the call. Leaves `out`
// untouched on failure. `error` is set for every result except Ok and never contains a password.
SdResult readSdConfig(Config& out, char* error, size_t errorSize);
