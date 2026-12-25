#include <Arduino.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <GxEPD2_BW.h>
#include <SPI.h>

#include "pins.h"

using Panel = GxEPD2_579_GDEY0579T93;

static GxEPD2_BW<Panel, Panel::HEIGHT> display(
    Panel(pins::kEpdCs, pins::kEpdDc, pins::kEpdReset, pins::kEpdBusy));

static void drawHelloScreen() {
  display.setRotation(0);
  display.setFont(&FreeSansBold18pt7b);
  display.setTextColor(GxEPD_BLACK);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.setCursor(40, 120);
    display.print("WeatherStation");
    display.setCursor(40, 170);
    display.print("Version: " FIRMWARE_VERSION);
  } while (display.nextPage());
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\nWeatherStation %s\n", FIRMWARE_VERSION);
  Serial.printf("Flash: %u bytes, PSRAM: %u bytes\n", ESP.getFlashChipSize(),
                ESP.getPsramSize());

  pinMode(pins::kEpdPower, OUTPUT);
  digitalWrite(pins::kEpdPower, HIGH);
  delay(10);

  SPI.begin(pins::kEpdSck, -1, pins::kEpdMosi, pins::kEpdCs);
  display.init(115200);
  drawHelloScreen();
  display.hibernate();
  Serial.println("Display updated");
}

void loop() { delay(1000); }
