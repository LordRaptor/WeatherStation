#pragma once

#include <cstdint>

#include "core/open_meteo.h"
#include "core/types.h"

enum class Screen : uint8_t { DayCurve, DayParts, Details };

// Covers the screen until a button or an update closes it. Menu steps through them.
enum class Overlay : uint8_t { None, Status, Icons1, Icons2 };

// Outcome of the last update
enum class Failure : uint8_t {
  None,
  NoCard,
  NoConfigFile,
  ConfigInvalid,
  PlaceNotFound,
  NoNetwork,
  ServerUnreachable,
  ServerError,
  BatteryEmpty,
  NoClock,
  Crashed
};

// Everything that has to survive deep sleep. Times are UTC epoch seconds, 0 = never.
struct State {
  uint32_t magic;
  uint32_t layout;

  Config config;  // last valid one
  bool hasConfig;

  Forecast forecast;  // fetchedAt 0 = none
  Place place;        // resolved from config.place
  bool hasPlace;
  char network[33];  // last one that worked
  int8_t signal;     // its strength in dBm at that time, 0 = unknown
  uint8_t bssid[6];  // the access point of `network` that was used
  uint8_t channel;   // of the access point, 0 = unknown
  uint32_t lastScan;  // when the access points were last compared

  Screen screen;
  Overlay overlay;    // covers `screen`
  uint32_t drawnCrc;  // of the image on the panel, 0 = unknown
  uint8_t fastRefreshes;  // since the last full one

  uint16_t battery;  // millivolts, 0 = unknown
  bool isBatteryLow;
  bool isBatteryEmpty;

  uint32_t lastScheduledUpdate;  // its slot, if the wake came early
  uint32_t lastNtpSync;
  uint32_t nextWake;

  Failure failure;
  bool userUpdateFailed;  // the last update was started by the user and failed
  uint8_t failureCount;  // scheduled updates in a row, since the first one of the day
  uint32_t lastErrorAt;  // 0 = clock was not set
  char lastError[96];    // of `failure`, or an earlier one if that is None
  char note[64];
};

extern State state;

// Clears the state unless it is intact after deep sleep.
void initState();

uint32_t currentTime();
bool isClockSet();
