#pragma once

#include <cstddef>
#include <cstdint>

#include "core/types.h"

struct Place {
  double latitude;
  double longitude;
  char label[64];  // "Berlin, Germany"
};

enum class PlaceResult { Found, NotFound, Invalid };

// Return the length, or 0 if `out` is too small.
size_t buildForecastUrl(double latitude, double longitude, char* out, size_t size);
size_t buildGeocodingUrl(const char* place, char* out, size_t size);

// Leave `out` untouched unless the response is complete and valid. A forecast must also cover the
// time `fetchedAt`.
bool parseForecast(const char* json, size_t length, uint32_t fetchedAt, Forecast& out);
PlaceResult parsePlace(const char* json, size_t length, Place& out);
