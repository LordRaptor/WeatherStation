#pragma once

#include <cstddef>

#include "core/types.h"

struct ConfigResult {
  bool ok;
  char error[96];  // names the field and the problem, never contains a password
};

// Parses and validates config.json. Leaves `out` untouched on failure.
ConfigResult parseConfig(const char* json, size_t length, Config& out);
