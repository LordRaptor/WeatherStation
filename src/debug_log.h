#pragma once

#include <Arduino.h>

#ifndef DEBUG
#define DEBUG 0
#endif

// Serial output of debug builds, with the time since boot in ms. Never pass a password.
// With DEBUG 0 the arguments are still type-checked, but no code or text ends up in the firmware.
#define LOG(format, ...)                                                    \
  do {                                                                      \
    if (DEBUG) Serial.printf("[%6lu] " format "\n", millis(), ##__VA_ARGS__); \
  } while (0)
