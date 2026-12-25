#include <Arduino.h>
#include <esp_sleep.h>

#include "buttons.h"
#include "core/schedule.h"
#include "core/time_zone.h"
#include "crash_dump.h"
#include "debug_log.h"
#include "network.h"
#include "power.h"
#include "render.h"
#include "sd_config.h"
#include "state.h"

// Every wake is a fresh boot that handles its cause and sleeps again, so loop() is never reached.

SET_LOOP_TASK_STACK_SIZE(16 * 1024);  // TLS and JSON parsing need more than the default 8 KB

static constexpr uint32_t kButtonWindowMs = 5000;
static constexpr uint32_t kStuckButtonMs = 10000;

static void reportFailure(Failure failure, const char* error) {
  state.failure = failure;
  if (state.failureCount < UINT8_MAX) ++state.failureCount;
  state.lastErrorAt = isClockSet() ? currentTime() : 0;
  strlcpy(state.lastError, error, sizeof(state.lastError));
  LOG("Update failed (%u in a row): %s", state.failureCount, error);
}

static bool isSameLocation(const Config& a, const Config& b) {
  if (a.hasCoordinates != b.hasCoordinates) return false;
  if (a.hasCoordinates) return a.latitude == b.latitude && a.longitude == b.longitude;
  return strcmp(a.place, b.place) == 0;
}

// Returns false if there is no usable config; the failure is then reported.
static bool loadConfig() {
  static Config config;  // 1 KB
  char error[sizeof(state.lastError)] = "";
  const SdResult result = readSdConfig(config, error, sizeof(error));
  state.note[0] = '\0';
  switch (result) {
    case SdResult::Ok:
      if (state.hasConfig && !isSameLocation(config, state.config)) {
        state.hasPlace = false;
        state.forecast.fetchedAt = 0;  // belongs to another place
      }
      state.config = config;
      state.hasConfig = true;
      return true;
    case SdResult::Invalid:
      reportFailure(Failure::ConfigInvalid, error);
      return false;
    case SdResult::NoCard:
    case SdResult::NoFile:
      break;
  }
  if (state.hasConfig) {
    strlcpy(state.note,
            result == SdResult::NoCard ? "SD card not readable, using the stored settings"
                                       : "No config.json on the card, using the stored settings",
            sizeof(state.note));
    return true;
  }
  reportFailure(result == SdResult::NoCard ? Failure::NoCard : Failure::NoConfigFile, error);
  return false;
}

static void scheduleNextWake() {
  const uint32_t now = currentTime();
  TimeZone zone;
  if (!isClockSet() || !state.hasConfig || !TimeZone::parse(state.config.timezone, zone)) {
    state.nextWake = now + retryDelay(state.failureCount);
    return;
  }
  // Retrying soon does not help against a mistake in the config
  const bool needsUser =
      state.failure == Failure::ConfigInvalid || state.failure == Failure::PlaceNotFound;
  state.nextWake = nextUpdate(state.config, zone, now, needsUser ? 0 : state.failureCount);
}

static void updateWeather(bool isScheduled) {
  if (loadConfig()) {
    char error[sizeof(state.lastError)] = "";
    const Failure failure = updateFromNetwork(state, error, sizeof(error));
    if (failure == Failure::None) {
      state.failure = Failure::None;
      state.failureCount = 0;
    } else {
      reportFailure(failure, error);
    }
  }
  scheduleNextWake();

  state.statusShown = false;
  TimeZone zone;
  if (isScheduled && isClockSet() && state.hasConfig &&
      TimeZone::parse(state.config.timezone, zone)) {
    if (isFirstUpdateOfDay(zone, state.lastScheduledUpdate, currentTime())) {
      state.screen = Screen::DayCurve;
    }
    state.lastScheduledUpdate = currentTime();
  }
}

// For all buttons except the rotary press, which starts an update
static void changeScreen(Button button) {
  switch (button) {
    case Button::Menu:
      state.statusShown = true;
      break;
    case Button::Exit:
      state.statusShown = false;
      state.screen = Screen::DayCurve;
      break;
    case Button::Up:
    case Button::Down:
      if (state.statusShown) {
        state.statusShown = false;
      } else {
        state.screen =
            state.screen == Screen::DayCurve ? Screen::DayParts : Screen::DayCurve;
      }
      break;
    case Button::Press:
      break;
  }
}

static void sleepUntilNextWake() {
  const uint32_t now = currentTime();
  enterDeepSleep(state.nextWake > now ? state.nextWake - now : 0);
}

// A crash or brownout must not become a reboot loop that drains the battery
static void sleepAfterCrash() {
  const uint32_t count = crashCount();
  LOG("Crash or brownout number %u, reset reason %d", static_cast<unsigned>(count),
      esp_reset_reason());
  strlcpy(state.lastError,
          esp_reset_reason() == ESP_RST_BROWNOUT ? "Restarted after a voltage drop"
                                                 : "Restarted after an internal error",
          sizeof(state.lastError));
  state.lastErrorAt = isClockSet() ? currentTime() : 0;
  state.failure = Failure::Crashed;
  state.nextWake = currentTime() + retryDelay(count);
  // One crash is retried quietly. After the second the old image needs an explanation, but only
  // once, as drawing may be what fails. A low battery cannot afford a refresh.
  if (count == 2 && esp_reset_reason() != ESP_RST_BROWNOUT) renderScreen(true);
  waitForRelease(kStuckButtonMs);
  enterDeepSleep(retryDelay(count), true);
}

void setup() {
  beginPower();
#if DEBUG
  Serial.begin(115200);
#endif
  LOG("WeatherStation %s, reset reason %d, wake cause %d", FIRMWARE_VERSION, esp_reset_reason(),
      esp_sleep_get_wakeup_cause());
  beginButtons();
  eraseCrashDump();
  initState();
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP && crashCount() > 0) sleepAfterCrash();

  // Without a button this is power-on, a reset or the timer
  bool updateDue = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT1 ||
                   (state.failure == Failure::Crashed && !state.hasConfig);
  bool isScheduled = updateDue;
  bool redraw = true;
  bool force = false;        // the user asked for an update and must see that it happened
  uint32_t updatedAt = 0;    // millis()
  uint32_t windowStart = 0;  // of the time for further presses
  uint32_t windowLength = 0;

  while (true) {
    extendAwakeLimit();
    if (updateDue) {
      force = force || !isScheduled;
      updateWeather(isScheduled);
      updateDue = false;
      updatedAt = millis();
      redraw = true;
    }

    // Before drawing, only take what has piled up, so several presses cost one refresh
    const uint32_t elapsed = millis() - windowStart;
    const uint32_t wait = redraw || elapsed >= windowLength ? 0 : windowLength - elapsed;
    ButtonPress press;
    if (nextPress(press, wait)) {
      windowLength = kButtonWindowMs;
      if (press.button != Button::Press) {
        changeScreen(press.button);
        redraw = true;
      } else if (updatedAt == 0 || press.time > updatedAt) {  // ignore impatient repeats
        updateDue = true;
        isScheduled = false;
      }
    } else if (redraw) {
      renderScreen(force);
      redraw = force = false;
      windowStart = millis();
    } else if (waitForRelease(kStuckButtonMs)) {
      break;
    }
  }
  sleepUntilNextWake();
}

void loop() {}
