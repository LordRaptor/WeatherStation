#include "buttons.h"

#include <Arduino.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <freertos/queue.h>

#include "debug_log.h"
#include "pins.h"

static constexpr uint32_t kDebounceMs = 40;
static constexpr int kButtonCount = 5;
static constexpr int8_t kButtonPins[kButtonCount] = {  // in the order of Button
    pins::kButtonMenu, pins::kButtonExit, pins::kRotaryUp, pins::kRotaryDown, pins::kRotaryPress};

static QueueHandle_t presses;
static volatile uint32_t lastEdge[kButtonCount];

// Runs on both edges, so that contact bounce on release does not count as another press
static void IRAM_ATTR onEdge(void* argument) {
  const int index = reinterpret_cast<intptr_t>(argument);
  const uint32_t now = millis();
  const bool settled = now - lastEdge[index] >= kDebounceMs;
  lastEdge[index] = now;
  if (!settled || digitalRead(kButtonPins[index]) != LOW) return;

  const ButtonPress press = {static_cast<Button>(index), now};
  BaseType_t higherPriorityTaskWoken = pdFALSE;
  xQueueSendFromISR(presses, &press, &higherPriorityTaskWoken);
  if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
}

static bool isDown(int index) { return digitalRead(kButtonPins[index]) == LOW; }

void beginButtons() {
  presses = xQueueCreate(16, sizeof(ButtonPress));
  const uint64_t wakePins = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1
                                ? esp_sleep_get_ext1_wakeup_status()
                                : 0;
  for (int i = 0; i < kButtonCount; ++i) {
    const int8_t pin = kButtonPins[i];
    // Sleep left the pin locked and switched to the RTC controller
    rtc_gpio_hold_dis(static_cast<gpio_num_t>(pin));
    rtc_gpio_deinit(static_cast<gpio_num_t>(pin));
    pinMode(pin, INPUT);
    if (wakePins & (1ULL << pin)) {
      const ButtonPress press = {static_cast<Button>(i), millis()};
      xQueueSend(presses, &press, 0);
    }
    lastEdge[i] = millis();
    attachInterruptArg(pin, onEdge, reinterpret_cast<void*>(static_cast<intptr_t>(i)), CHANGE);
  }
}

bool nextPress(ButtonPress& press, uint32_t timeoutMs) {
  if (xQueueReceive(presses, &press, pdMS_TO_TICKS(timeoutMs)) != pdTRUE) return false;
  LOG("Button %d pressed at %u ms", static_cast<int>(press.button),
      static_cast<unsigned>(press.time));
  return true;
}

bool waitForRelease(uint32_t timeoutMs) {
  const uint32_t start = millis();
  bool down = true;
  while (down && millis() - start < timeoutMs) {
    if (uxQueueMessagesWaiting(presses) > 0) return false;
    down = false;
    for (int i = 0; i < kButtonCount; ++i) {
      if (isDown(i) || millis() - lastEdge[i] < kDebounceMs) down = true;
    }
    if (down) delay(10);
  }
  return uxQueueMessagesWaiting(presses) == 0;
}

uint64_t releasedButtonMask() {
  uint64_t mask = 0;
  for (int i = 0; i < kButtonCount; ++i) {
    if (isDown(i)) {
      LOG("Button %d is stuck, it cannot wake the board", i);
    } else {
      mask |= 1ULL << kButtonPins[i];
    }
  }
  return mask;
}
