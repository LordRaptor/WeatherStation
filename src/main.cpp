#include <Arduino.h>
#include <esp_sleep.h>

#include <algorithm>

#include "battery.h"
#include "buttons.h"
#include "core/battery.h"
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
static constexpr uint32_t kButtonLimitMs = 120000;  // per wake

static bool isSameLocation(const Config& a, const Config& b) {
  if (a.hasCoordinates != b.hasCoordinates) return false;
  if (a.hasCoordinates) return a.latitude == b.latitude && a.longitude == b.longitude;
  return strcmp(a.place, b.place) == 0;
}

// Returns why there is no usable config, or None.
static Failure loadConfig(char* error, size_t errorSize) {
  static Config config;  // 1 KB
  const SdResult result = readSdConfig(config, error, errorSize);
  state.note[0] = '\0';
  switch (result) {
    case SdResult::Ok:
      if (state.hasConfig && !isSameLocation(config, state.config)) {
        state.hasPlace = false;
        state.forecast.fetchedAt = 0;  // belongs to another place
      }
      state.config = config;
      state.hasConfig = true;
      return Failure::None;
    case SdResult::Invalid:
      return Failure::ConfigInvalid;
    case SdResult::NoCard:
    case SdResult::NoFile:
      break;
  }
  if (state.hasConfig) {
    strlcpy(state.note,
            result == SdResult::NoCard ? "SD card not readable, using the stored settings"
                                       : "No config.json on the card, using the stored settings",
            sizeof(state.note));
    return Failure::None;
  }
  return result == SdResult::NoCard ? Failure::NoCard : Failure::NoConfigFile;
}

// Returns whether there is enough charge for an update.
static bool checkBattery(char* error, size_t errorSize) {
  state.battery =
      state.config.hasBatteryMonitor ? measureBattery(state.config.batteryCalibration) : 0;
  state.isBatteryLow = isBatteryLow(state.battery, state.isBatteryLow);
  state.isBatteryEmpty = isBatteryEmpty(state.battery, state.isBatteryEmpty);
  if (!state.isBatteryEmpty) return true;
  // Without the voltage, so that the same message is not drawn again at every try
  strlcpy(error, "The battery voltage is too low", errorSize);
  return false;
}

static void scheduleNextWake(const TimeZone* zone, bool isScheduled) {
  const bool failed = state.failure != Failure::None;
  if (zone == nullptr) {
    if (isScheduled || !failed) state.nextWake = currentTime() + retryDelay(state.failureCount);
    return;
  }
  // Retrying soon does not help against a mistake in the config
  const bool needsUser = state.failure == Failure::ConfigInvalid ||
                         state.failure == Failure::PlaceNotFound ||
                         state.failure == Failure::BatteryEmpty;
  const uint32_t now = effectiveTime(state.lastScheduledUpdate, currentTime());
  const uint32_t next = nextUpdate(state.config, *zone, now,
                                   needsUser || !isScheduled ? 0 : state.failureCount, esp_random());
  // A failed update by the user must not put off a planned retry
  state.nextWake = failed && !isScheduled ? std::min(state.nextWake, next) : next;
}

static void updateWeather(bool isScheduled) {
  char error[sizeof(state.lastError)] = "";
  state.failure = loadConfig(error, sizeof(error));
  if (state.failure == Failure::None && !checkBattery(error, sizeof(error))) {
    state.failure = Failure::BatteryEmpty;
  }
  if (state.failure == Failure::None) {
    // The user may have moved the device
    state.failure = updateFromNetwork(state, !isScheduled, error, sizeof(error));
  }
  const bool failed = state.failure != Failure::None;
  state.userUpdateFailed = failed && !isScheduled;

  TimeZone zone;
  const bool hasSchedule =
      isClockSet() && state.hasConfig && TimeZone::parse(state.config.timezone, zone);
  bool isFirstOfDay = false;
  if (isScheduled && hasSchedule) {
    const bool isTimer = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
    const uint32_t slot = effectiveTime(isTimer ? state.nextWake : 0, currentTime());
    isFirstOfDay = isFirstUpdateOfDay(zone, state.lastScheduledUpdate, slot);
    state.lastScheduledUpdate = slot;
    if (isFirstOfDay) state.screen = Screen::DayCurve;
  }

  // Waiting for the charger must not use up the quick retries
  state.failureCount = countFailures(state.failureCount, failed && !state.isBatteryEmpty,
                                     isScheduled, isFirstOfDay);
  if (failed) {
    state.lastErrorAt = isClockSet() ? currentTime() : 0;
    strlcpy(state.lastError, error, sizeof(state.lastError));
    LOG("Update failed (%u scheduled ones in a row): %s", state.failureCount, error);
  }
  scheduleNextWake(hasSchedule ? &zone : nullptr, isScheduled);
  state.overlay = Overlay::None;
}

// For all buttons except the rotary press, which starts an update
static void changeScreen(Button button) {
  switch (button) {
    case Button::Menu:
      state.overlay = state.overlay == Overlay::Icons2
                          ? Overlay::Status
                          : static_cast<Overlay>(static_cast<int>(state.overlay) + 1);
      break;
    case Button::Exit:
      state.overlay = Overlay::None;
      state.screen = Screen::DayCurve;
      break;
    case Button::Up:
    case Button::Down:
      if (state.overlay != Overlay::None) {
        state.overlay = Overlay::None;
      } else {
        constexpr int kScreens = 3;
        const int step = button == Button::Down ? 1 : kScreens - 1;
        state.screen = static_cast<Screen>((static_cast<int>(state.screen) + step) % kScreens);
      }
      break;
    case Button::Press:
      break;
  }
}

[[noreturn]] static void sleepUntilNextWake(uint64_t wakeButtons) {
  const uint32_t now = currentTime();
  enterDeepSleep(state.nextWake > now ? state.nextWake - now : 0, wakeButtons);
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
  if (count == 2 && esp_reset_reason() != ESP_RST_BROWNOUT) renderScreen(true, true);
  const bool isStuck = waitForRelease(kStuckButtonMs) == ButtonState::Stuck;
  enterDeepSleep(retryDelay(count), wakeButtonMask(isStuck), true);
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
  bool clean = false;        // full refresh after an update, fast ones for the other buttons
  bool force = false;        // the user asked for an update and must see that it happened
  uint32_t updatedAt = 0;    // millis()
  uint32_t windowStart = 0;  // of the time for further presses
  uint32_t windowLength = 0;
  uint32_t buttonStart = 0;  // of the time limit for buttons

  if (!updateDue) recallScreen();

  while (true) {
    extendAwakeLimit();
    if (updateDue) {
      force = force || !isScheduled;
      updateWeather(isScheduled);
      updateDue = false;
      updatedAt = millis();
      if (isScheduled) buttonStart = updatedAt;
      redraw = clean = true;
    }

    // Before drawing, only take what has piled up, so several presses cost one refresh
    const uint32_t elapsed = millis() - windowStart;
    const uint32_t wait = redraw || elapsed >= windowLength ? 0 : windowLength - elapsed;
    // Without a limit a chattering button would keep the board awake
    const bool isOverLimit = millis() - buttonStart >= kButtonLimitMs;
    ButtonPress press;
    if (!isOverLimit && nextPress(press, wait)) {
      windowLength = kButtonWindowMs;
      if (press.button != Button::Press) {
        changeScreen(press.button);
        redraw = true;
      } else if (updatedAt == 0 || press.time > updatedAt) {  // ignore impatient repeats
        updateDue = true;
        isScheduled = false;
      }
    } else if (redraw) {
      renderScreen(force, clean);
      redraw = force = clean = false;
      windowStart = millis();
    } else {
      const ButtonState buttons =
          isOverLimit ? ButtonState::Stuck : waitForRelease(kStuckButtonMs);
      if (buttons == ButtonState::Pressed) continue;
      // First the mask, then the queue: a press before the mask is in the queue, a later one finds
      // its button in the mask and wakes the board
      const uint64_t wakeButtons = wakeButtonMask(buttons == ButtonState::Stuck);
      if (isOverLimit || !isPressWaiting()) sleepUntilNextWake(wakeButtons);
    }
  }
}

void loop() {}
