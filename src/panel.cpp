#include "panel.h"

#include <Arduino.h>
#include <GxEPD2_EPD.h>
#include <SPI.h>
#include <gdey/GxEPD2_579_GDEY0579T93.h>

#include "debug_log.h"
#include "pins.h"

using Driver = GxEPD2_579_GDEY0579T93;

static_assert(Canvas::kWidth == Driver::WIDTH && Canvas::kHeight == Driver::HEIGHT,
              "the canvas is sent as it is");

static constexpr uint32_t kPowerUpMs = 10;
static constexpr uint16_t kResetMs = 10;

void showOnPanel(const Canvas& canvas, const Canvas* previous) {
  const uint32_t start = millis();
  digitalWrite(pins::kEpdPower, HIGH);
  delay(kPowerUpMs);

  static Driver driver(pins::kEpdCs, pins::kEpdDc, pins::kEpdReset, pins::kEpdBusy);
  SPI.begin(pins::kEpdSck, -1, pins::kEpdMosi, pins::kEpdCs);
  // `initial` = false: otherwise the driver first clears the screen with a refresh of its own
  driver.init(0, false, kResetMs, false);
  // The controller's memory has the canvas format: rows of 99 bytes, MSB first, 1 = white
  if (previous != nullptr) {
    driver.writeImageToPrevious(previous->data(), 0, 0, Canvas::kWidth, Canvas::kHeight);
    driver.writeImage(canvas.data(), 0, 0, Canvas::kWidth, Canvas::kHeight);
  } else {
    driver.writeImageForFullRefresh(canvas.data(), 0, 0, Canvas::kWidth, Canvas::kHeight);
  }
  driver.refresh(previous != nullptr);
  driver.hibernate();
  LOG("Panel refreshed in %lu ms (%s)", millis() - start, previous != nullptr ? "fast" : "full");
}
