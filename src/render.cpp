#include "render.h"

#include <Arduino.h>
#include <esp_rom_crc.h>

#include "core/schedule.h"
#include "core/time_zone.h"
#include "core/views.h"
#include "debug_log.h"
#include "panel.h"
#include "state.h"
#include "ui/screens.h"

static const char* const kWeekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// "Fri 9 Oct 07:00"
static void formatTime(const TimeZone& zone, uint32_t utc, char* out, size_t size) {
  const CivilTime time = zone.toLocal(utc);
  snprintf(out, size, "%s %d %s %02d:%02d", kWeekdays[time.weekday % 7], time.day,
           kMonths[(time.month + 11) % 12], time.hour, time.minute);
}

static void formatTimeOrNever(const TimeZone& zone, uint32_t utc, char* out, size_t size) {
  if (utc == 0) {
    strlcpy(out, "Never", size);
  } else {
    formatTime(zone, utc, out, size);
  }
}

static void renderStatus(Canvas& canvas, const TimeZone& zone) {
  StatusView view = {};
  strlcpy(view.network, state.network[0] != '\0' ? state.network : "None yet",
          sizeof(view.network));
  if (state.hasConfig && state.config.hasCoordinates) {
    snprintf(view.place, sizeof(view.place), "%.4f, %.4f", state.config.latitude,
             state.config.longitude);
  } else {
    strlcpy(view.place, state.hasPlace ? state.place.label : "Not resolved yet",
            sizeof(view.place));
  }
  formatTimeOrNever(zone, state.forecast.fetchedAt, view.lastUpdate, sizeof(view.lastUpdate));
  formatTimeOrNever(zone, state.lastNtpSync, view.lastNtpSync, sizeof(view.lastNtpSync));
  if (isClockSet()) {
    formatTime(zone, state.nextWake, view.nextUpdate, sizeof(view.nextUpdate));
  } else {
    const uint32_t now = currentTime();
    const uint32_t minutes = state.nextWake > now ? (state.nextWake - now + 59) / 60 : 0;
    snprintf(view.nextUpdate, sizeof(view.nextUpdate), "In %u min",
             static_cast<unsigned>(minutes));
  }
  if (state.lastError[0] == '\0') {
    strlcpy(view.lastError, "None", sizeof(view.lastError));
  } else {
    char when[24] = "";
    if (state.lastErrorAt != 0) formatTime(zone, state.lastErrorAt, when, sizeof(when));
    strlcpy(view.lastError, when, sizeof(view.lastError));
    if (when[0] != '\0') strlcat(view.lastError, ": ", sizeof(view.lastError));
    strlcat(view.lastError, state.lastError, sizeof(view.lastError));
  }
  strlcpy(view.note, state.note, sizeof(view.note));
  strlcpy(view.version, FIRMWARE_VERSION, sizeof(view.version));
  drawStatus(canvas, view);
}

static const char* messageTitle(Failure failure) {
  switch (failure) {
    case Failure::NoCard:
      return "No SD card";
    case Failure::NoConfigFile:
      return "No configuration";
    case Failure::ConfigInvalid:
      return "Problem in config.json";
    case Failure::PlaceNotFound:
      return "Location not found";
    case Failure::NoNetwork:
      return "No Wi-Fi connection";
    case Failure::ServerUnreachable:
    case Failure::ServerError:
      return "No weather data";
    case Failure::NoClock:
      return "Time unknown";
    case Failure::Crashed:
      return "Something went wrong";
    case Failure::None:
      break;
  }
  return "Weather data is out of date";
}

static const char* messageAdvice(Failure failure) {
  switch (failure) {
    case Failure::NoCard:
      return "Insert a card with config.json in its root folder.";
    case Failure::NoConfigFile:
      return "Copy config.json to the root folder of the card.";
    case Failure::ConfigInvalid:
    case Failure::PlaceNotFound:
      return "Correct the file on the SD card.";
    case Failure::NoNetwork:
      return "Check the names and passwords in config.json.";
    case Failure::ServerUnreachable:
    case Failure::NoClock:
      return "Check the internet connection.";
    case Failure::ServerError:
    case Failure::Crashed:
      return "This is usually temporary.";
    case Failure::None:
      break;
  }
  return "";
}

static void renderMessage(Canvas& canvas) {
  MessageView view = {};
  strlcpy(view.title, messageTitle(state.failure), sizeof(view.title));
  if (state.failure == Failure::None) {
    strlcpy(view.detail, "The stored forecast does not cover the current time.",
            sizeof(view.detail));
  } else {
    snprintf(view.detail, sizeof(view.detail), "%s. %s", state.lastError,
             messageAdvice(state.failure));
  }
  LOG("Message: %s / %s", view.title, view.detail);
  drawMessage(canvas, view);
}

// A mistake in the file must not go unnoticed, even if there is a forecast to show
static bool needsMessage() {
  return state.failure == Failure::ConfigInvalid || state.failure == Failure::PlaceNotFound;
}

static bool renderWeather(Canvas& canvas, const TimeZone& zone) {
  // After an early wake the view already belongs to the slot, also when a button redraws it
  const uint32_t now = effectiveTime(state.lastScheduledUpdate, currentTime());
  const bool failed = state.failure != Failure::None;
  if (needsMessage() || !state.hasConfig || !isClockSet() || state.forecast.fetchedAt == 0) {
    return false;
  }
  if (state.screen == Screen::Details) {
    static DetailsView details;
    if (!buildDetailsView(state.forecast, state.config, zone, now, state.nextWake, failed,
                          details)) {
      return false;
    }
    drawDetails(canvas, details);
    return true;
  }
  static WeatherView view;
  if (!buildWeatherView(state.forecast, state.config, zone, now, state.nextWake, failed, view)) {
    return false;
  }
  if (state.screen == Screen::DayParts) {
    drawDayParts(canvas, view);
  } else {
    drawDayCurve(canvas, view);
  }
  return true;
}

void renderScreen(bool force) {
  static Canvas canvas;  // 27 KB
  TimeZone zone;
  if (state.hasConfig) TimeZone::parse(state.config.timezone, zone);

  if (state.overlay == Overlay::Status) {
    renderStatus(canvas, zone);
  } else if (state.overlay != Overlay::None) {
    drawIconPage(canvas, state.overlay == Overlay::Icons1 ? 0 : 1);
  } else if (!renderWeather(canvas, zone)) {
    renderMessage(canvas);
  }

  const uint32_t crc =
      esp_rom_crc32_le(0, canvas.data(), Canvas::kWidth / 8 * Canvas::kHeight) | 1;  // never 0
  if (!force && crc == state.drawnCrc) {
    LOG("The panel already shows this");
    return;
  }
  state.drawnCrc = 0;
  showOnPanel(canvas);
  state.drawnCrc = crc;
}
