#include "power.h"

#include <Arduino.h>
#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_timer.h>

#include <algorithm>

#include "buttons.h"
#include "debug_log.h"
#include "pins.h"

static constexpr uint64_t kAwakeLimitUs = 5 * 60 * 1000000ULL;  // the longest update is under 4
static constexpr uint32_t kMinSleep = 5;
static constexpr uint32_t kMaxSleep = 3 * 24 * 3600;
static constexpr uint32_t kCrashMagic = 0x43525348;

struct HeldPin {
  int8_t pin;
  uint8_t level;
};

// Output pins that need a defined level while the chip sleeps
static constexpr HeldPin kHeldPins[] = {
    {pins::kSdPower, LOW},
    {pins::kPowerLed, LOW},
    {pins::kEpdPower, HIGH},  // the hibernated panel needs its ground
    {pins::kEpdReset, HIGH},  // a low level would wake it
};

// Unlike RTC_DATA_ATTR this survives a crash. It holds garbage after power-on.
RTC_NOINIT_ATTR static uint32_t crashMagic;
RTC_NOINIT_ATTR static uint32_t crashes;

static esp_timer_handle_t awakeTimer;

static bool wasCrash(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
    case ESP_RST_EXT:
    case ESP_RST_SW:
    case ESP_RST_DEEPSLEEP:
      return false;
    default:
      return true;
  }
}

void beginPower() {
  for (const HeldPin& held : kHeldPins) {
    // Set the level before the release, so the pin never floats
    pinMode(held.pin, OUTPUT);
    digitalWrite(held.pin, held.level);
    gpio_hold_dis(static_cast<gpio_num_t>(held.pin));
  }
  gpio_deep_sleep_hold_dis();

  if (crashMagic != kCrashMagic) {
    crashMagic = kCrashMagic;
    crashes = 0;
  }
  const esp_reset_reason_t reason = esp_reset_reason();
  if (wasCrash(reason)) {
    ++crashes;
  } else if (reason != ESP_RST_DEEPSLEEP) {
    crashes = 0;
  }

  esp_timer_create_args_t arguments = {};
  arguments.callback = [](void*) { abort(); };
  arguments.name = "awake";
  esp_timer_create(&arguments, &awakeTimer);
  extendAwakeLimit();
}

void extendAwakeLimit() {
  esp_timer_stop(awakeTimer);
  esp_timer_start_once(awakeTimer, kAwakeLimitUs);
}

uint32_t crashCount() { return crashes; }

uint32_t retryDelay(uint32_t failures) {
  if (failures <= 1) return 10 * 60;
  return failures == 2 ? 20 * 60 : 60 * 60;
}

void enterDeepSleep(uint32_t seconds, bool crashed) {
  if (WiFi.getMode() != WIFI_OFF) WiFi.mode(WIFI_OFF);
  if (!crashed) crashes = 0;

  // A button that is still down would wake the board at once, over and over
  const uint64_t buttons = releasedButtonMask();
  if (buttons != 0) esp_sleep_enable_ext1_wakeup(buttons, ESP_EXT1_WAKEUP_ANY_LOW);
  seconds = std::min(std::max(seconds, kMinSleep), kMaxSleep);
  esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);

  for (const HeldPin& held : kHeldPins) {
    digitalWrite(held.pin, held.level);
    gpio_hold_en(static_cast<gpio_num_t>(held.pin));
  }
  gpio_deep_sleep_hold_en();

  LOG("Awake for %lu ms, sleeping for %u s", millis(), static_cast<unsigned>(seconds));
  if (DEBUG) Serial.flush();
  esp_deep_sleep_start();
}
