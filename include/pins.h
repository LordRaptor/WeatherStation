#pragma once

#include <cstdint>

// Pin map: Elecrow CrowPanel ESP32 5.79" E-Paper HMI
namespace pins {

// E-paper display (2x SSD1683, 792x272)
constexpr int8_t kEpdPower = 7;  // drive HIGH to power the panel
constexpr int8_t kEpdSck = 12;
constexpr int8_t kEpdMosi = 11;
constexpr int8_t kEpdCs = 45;
constexpr int8_t kEpdDc = 46;
constexpr int8_t kEpdReset = 47;
constexpr int8_t kEpdBusy = 48;

// Buttons and rotary switch
constexpr int8_t kButtonMenu = 2;
constexpr int8_t kButtonExit = 1;
constexpr int8_t kRotaryUp = 6;
constexpr int8_t kRotaryDown = 4;
constexpr int8_t kRotaryPress = 5;

// microSD card (SPI)
constexpr int8_t kSdMosi = 40;
constexpr int8_t kSdMiso = 13;
constexpr int8_t kSdSck = 39;
constexpr int8_t kSdCs = 10;
constexpr int8_t kSdPower = 42;  // drive HIGH to power the card

constexpr int8_t kPowerLed = 41;

// Optional voltage divider at the battery, on the pin header
constexpr int8_t kBattery = 8;

}  // namespace pins
