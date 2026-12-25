#include "sd_config.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

#include <memory>

#include "core/config.h"
#include "debug_log.h"
#include "pins.h"

static constexpr char kPath[] = "/config.json";
static constexpr size_t kMaxFileSize = 16 * 1024;
static constexpr uint32_t kSpiSpeeds[] = {20000000, 4000000};
static constexpr uint32_t kPowerUpMs = 20;

static bool mountCard(SPIClass& spi) {
  for (const uint32_t speed : kSpiSpeeds) {
    if (SD.begin(pins::kSdCs, spi, speed)) return true;
    LOG("SD: no mount at %u Hz", static_cast<unsigned>(speed));
  }
  return false;
}

static SdResult readFile(Config& out, char* error, size_t errorSize) {
  File file = SD.open(kPath);
  if (!file || file.isDirectory()) {
    strlcpy(error, "config.json not found on the SD card", errorSize);
    return SdResult::NoFile;
  }
  const size_t size = file.size();
  if (size > kMaxFileSize) {
    strlcpy(error, "config.json: larger than 16 KB", errorSize);
    return SdResult::Invalid;
  }

  const std::unique_ptr<char[]> json(new char[size + 1]);
  if (file.read(reinterpret_cast<uint8_t*>(json.get()), size) != size) {
    strlcpy(error, "SD card: cannot read config.json", errorSize);
    return SdResult::NoCard;
  }
  const ConfigResult result = parseConfig(json.get(), size, out);
  if (result.ok) return SdResult::Ok;
  strlcpy(error, result.error, errorSize);
  return SdResult::Invalid;
}

SdResult readSdConfig(Config& out, char* error, size_t errorSize) {
  digitalWrite(pins::kSdPower, HIGH);
  delay(kPowerUpMs);

  SPIClass spi(HSPI);
  spi.begin(pins::kSdSck, pins::kSdMiso, pins::kSdMosi, pins::kSdCs);
  SdResult result = SdResult::NoCard;
  if (mountCard(spi)) {
    result = readFile(out, error, errorSize);
    SD.end();
  } else {
    strlcpy(error, "SD card missing or not readable", errorSize);
  }
  spi.end();

  // Power is cut on the ground side, so a driven pin would keep feeding the card
  for (const int8_t pin : {pins::kSdSck, pins::kSdMiso, pins::kSdMosi, pins::kSdCs}) {
    pinMode(pin, INPUT);
  }
  digitalWrite(pins::kSdPower, LOW);
  LOG("SD: %s", result == SdResult::Ok ? "config read" : error);
  return result;
}
