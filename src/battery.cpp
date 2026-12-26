#include "battery.h"

#include <Arduino.h>

#include "debug_log.h"
#include "pins.h"

static constexpr int kSamples = 32;
static constexpr int kDivider = 2;  // two equal resistors
static constexpr uint32_t kPullDownMs = 5;
static constexpr uint32_t kRecoveryMs = 100;
static constexpr float kMinRecovery = 0.75f;  // also reached with 1 MOhm and 1 uF
static constexpr float kMinMillivolts = 2500;
static constexpr float kMaxMillivolts = 4500;

static float readPin() {
  uint32_t sum = 0;
  for (int i = 0; i < kSamples; ++i) sum += analogReadMilliVolts(pins::kBattery);
  return static_cast<float>(sum) / kSamples;
}

uint16_t measureBattery(float calibration) {
  pinMode(pins::kBattery, INPUT);
  const float pin = readPin();
  // An open pin can read anything, also a voltage that looks like an empty battery. Pull it down
  // for a moment: only a divider brings the voltage back.
  pinMode(pins::kBattery, INPUT_PULLDOWN);
  delay(kPullDownMs);
  pinMode(pins::kBattery, INPUT);
  delay(kRecoveryMs);
  const float recovered = readPin();

  const float millivolts = pin * kDivider * calibration;
  const bool isConnected =
      recovered > pin * kMinRecovery && millivolts >= kMinMillivolts && millivolts <= kMaxMillivolts;
  LOG("Battery: %.0f mV at the pin, %.0f mV after the check, %.0f mV %s", pin, recovered, millivolts,
      isConnected ? "measured" : "ignored, not connected");
  return isConnected ? static_cast<uint16_t>(millivolts + 0.5f) : 0;
}
