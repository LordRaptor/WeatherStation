#include "buttons.h"

#include <Arduino.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <freertos/queue.h>

#include "debug_log.h"
#include "pins.h"

static constexpr uint32_t kDebounceMs = 40;
static constexpr uint32_t kQuietMs = 10000;  // longer than the gaps of a button that keeps us awake
static constexpr int kButtonCount = 5;
static constexpr int8_t kButtonPins[kButtonCount] = {  // in the order of Button
    pins::kButtonMenu, pins::kButtonExit, pins::kRotaryUp, pins::kRotaryDown, pins::kRotaryPress};

static QueueHandle_t presses;
static volatile uint32_t lastEdge[kButtonCount];
static volatile bool wasDown[kButtonCount];  // at the last edge, so the settled level after bounce
static volatile bool isArmed[kButtonCount];  // was up before the current bounce, not yet counted

// Runs on both edges, so that contact bounce on release does not count as another press. The first
// edge of a press may already read HIGH again. The press then counts at a later edge of the bounce;
// the last one always reads the settled level.
static void IRAM_ATTR onEdge(void* argument) {
  const int index = reinterpret_cast<intptr_t>(argument);
  const uint32_t now = millis();
  const bool isDown = digitalRead(kButtonPins[index]) == LOW;
  if (now - lastEdge[index] >= kDebounceMs) isArmed[index] = !wasDown[index];
  lastEdge[index] = now;
  wasDown[index] = isDown;
  if (!isDown || !isArmed[index]) return;
  isArmed[index] = false;

  const ButtonPress press = {static_cast<Button>(index), now};
  BaseType_t higherPriorityTaskWoken = pdFALSE;
  xQueueSendFromISR(presses, &press, &higherPriorityTaskWoken);
  if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
}

static bool isDown(int index) { return digitalRead(kButtonPins[index]) == LOW; }

static uint32_t msSinceEdge(int index) {
  const uint32_t edge = lastEdge[index];  // read first, the interrupt may move it past millis()
  return millis() - edge;
}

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
    // An edge from here on runs the interrupt afterwards, which corrects the level
    noInterrupts();
    wasDown[i] = isDown(i);
    interrupts();
  }
}

bool nextPress(ButtonPress& press, uint32_t timeoutMs) {
  if (xQueueReceive(presses, &press, pdMS_TO_TICKS(timeoutMs)) != pdTRUE) return false;
  LOG("Button %d pressed at %u ms", static_cast<int>(press.button),
      static_cast<unsigned>(press.time));
  return true;
}

ButtonState waitForRelease(uint32_t timeoutMs) {
  const uint32_t start = millis();
  while (true) {
    if (isPressWaiting()) return ButtonState::Pressed;
    bool isSettled = true;
    for (int i = 0; i < kButtonCount; ++i) {
      if (isDown(i) || msSinceEdge(i) < kDebounceMs) isSettled = false;
    }
    if (isSettled) return ButtonState::Released;
    if (millis() - start >= timeoutMs) return ButtonState::Stuck;
    delay(10);
  }
}

uint64_t wakeButtonMask(bool onlyQuiet) {
  uint64_t mask = 0;
  for (int i = 0; i < kButtonCount; ++i) {
    if (isDown(i) || (onlyQuiet && msSinceEdge(i) < kQuietMs)) {
      LOG("Button %d is down or chatters, it cannot wake the board", i);
    } else {
      mask |= 1ULL << kButtonPins[i];
    }
  }
  return mask;
}

bool isPressWaiting() { return uxQueueMessagesWaiting(presses) > 0; }
