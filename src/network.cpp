#include "network.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiUdp.h>
#include <esp_random.h>
#include <sys/time.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <memory>

#include "core/open_meteo.h"
#include "core/schedule.h"
#include "core/time_zone.h"
#include "debug_log.h"

extern const uint8_t kCaBundle[] asm("_binary_certs_x509_crt_bundle_bin_start");

static constexpr uint32_t kConnectMs = 10000;
static constexpr uint8_t kAttempts = 2;  // per network, a weak signal often fails only once
static constexpr uint32_t kNtpTotalMs = 5000;
static constexpr uint32_t kNtpReplyMs = 1500;
static constexpr uint32_t kHttpMs = 10000;
// No further network is tried after this. Keeps the update within the awake limit.
static constexpr uint32_t kUpdateMs = 120000;
static constexpr size_t kMaxResponse = 64 * 1024;  // a forecast is about 10 KB
static constexpr size_t kMaxUrl = 640;

// ---------------------------------------------------------------- Clock

static void setClock(time_t seconds, long microseconds) {
  const timeval now = {seconds, microseconds};
  settimeofday(&now, nullptr);
}

// One SNTP request. The SDK's client waits a random time of up to 5 s before its first request and
// only tries the next server after 15 s, which is too long to be awake.
static bool syncWithNtpServer(const char* server) {
  constexpr size_t kPacketSize = 48;
  constexpr uint32_t kSecondsFrom1900To1970 = 2208988800u;
  IPAddress address;
  if (!WiFi.hostByName(server, address)) return false;

  WiFiUDP udp;
  if (!udp.begin(static_cast<uint16_t>(49152 + esp_random() % 16384))) return false;
  uint8_t packet[kPacketSize] = {0x23};  // version 4, client
  uint8_t cookie[8];                     // comes back in the reply
  esp_fill_random(cookie, sizeof(cookie));
  memcpy(packet + 40, cookie, sizeof(cookie));
  udp.beginPacket(address, 123);
  udp.write(packet, sizeof(packet));
  const uint32_t sent = millis();
  if (!udp.endPacket()) return false;

  while (millis() - sent < kNtpReplyMs) {
    const int size = udp.parsePacket();
    if (size <= 0) {
      delay(5);
      continue;
    }
    const uint32_t roundTrip = millis() - sent;
    udp.read(packet, sizeof(packet));
    udp.flush();  // the next packet is only delivered once this one is used up
    if (size < static_cast<int>(kPacketSize)) continue;
    const bool isServer = (packet[0] & 0x07) == 4;
    const bool isSynchronized = (packet[0] >> 6) != 3 && packet[1] >= 1 && packet[1] <= 15;
    if (!isServer || !isSynchronized || memcmp(packet + 24, cookie, sizeof(cookie)) != 0) continue;

    const auto read32 = [&](size_t offset) {
      return static_cast<uint32_t>(packet[offset]) << 24 | packet[offset + 1] << 16 |
             packet[offset + 2] << 8 | packet[offset + 3];
    };
    const uint32_t milliseconds =
        static_cast<uint32_t>((static_cast<uint64_t>(read32(44)) * 1000) >> 32) + roundTrip / 2;
    // Unsigned arithmetic also gets the NTP era after 2036 right
    const uint32_t seconds = read32(40) - kSecondsFrom1900To1970 + milliseconds / 1000;
    timeval before;
    gettimeofday(&before, nullptr);
    setClock(seconds, milliseconds % 1000 * 1000L);
    LOG("NTP: %u from %s in %u ms, clock was off by %.3f s", static_cast<unsigned>(seconds), server,
        static_cast<unsigned>(roundTrip),
        static_cast<double>(before.tv_sec) - seconds + before.tv_usec / 1e6 -
            milliseconds % 1000 / 1e3);
    return true;
  }
  return false;
}

static bool syncClock(const Config& config) {
  const uint32_t start = millis();
  for (int attempt = 0; millis() - start < kNtpTotalMs; ++attempt) {
    if (syncWithNtpServer(config.ntpServers[attempt % config.ntpServerCount])) return true;
    delay(100);
  }
  LOG("NTP: no answer");
  return false;
}

// Fallback when NTP is blocked: "Fri, 09 Oct 2026 05:00:12 GMT"
static void setClockFromHeader(const String& date) {
  tm parts = {};
  if (strptime(date.c_str(), "%a, %d %b %Y %H:%M:%S", &parts) == nullptr) return;
  const time_t seconds = mktime(&parts);  // TZ is never set, so this is UTC
  if (seconds <= 0) return;
  setClock(seconds, 0);
  LOG("Clock set from the weather server");
}

// ---------------------------------------------------------------- HTTPS

struct Response {
  int code = 0;  // HTTP status, negative = no answer
  std::unique_ptr<char[]> body;
  size_t length = 0;
};

static void readBody(HTTPClient& http, Response& response) {
  response.body.reset(new char[kMaxResponse]);  // this size comes from PSRAM
  const int announced = http.getSize();
  const size_t expected =
      announced < 0 ? kMaxResponse : std::min(static_cast<size_t>(announced), kMaxResponse);
  WiFiClient& stream = http.getStream();
  const uint32_t start = millis();
  while (response.length < expected && millis() - start < kHttpMs) {
    const int count = stream.read(reinterpret_cast<uint8_t*>(response.body.get()) + response.length,
                                  expected - response.length);
    if (count > 0) {
      response.length += count;
    } else if (!stream.connected()) {
      break;
    } else {
      delay(5);
    }
  }
}

// With `setClock` the clock is set from the answer.
static Response get(const char* url, bool setClock) {
  const uint32_t start = millis();
  WiFiClientSecure client;
  client.setCACertBundle(kCaBundle);
  client.setHandshakeTimeout(kHttpMs / 1000);
  HTTPClient http;
  http.useHTTP10(true);  // otherwise the body arrives in chunks
  http.setConnectTimeout(kHttpMs);
  http.setTimeout(kHttpMs);
  const char* headers[] = {"Date"};
  http.collectHeaders(headers, 1);

  Response response;
  if (!http.begin(client, url)) return response;
  response.code = http.GET();
  if (response.code > 0 && setClock) setClockFromHeader(http.header("Date"));
  if (response.code == HTTP_CODE_OK) readBody(http, response);
  http.end();
  LOG("HTTPS: status %d, %u bytes in %lu ms", response.code,
      static_cast<unsigned>(response.length), millis() - start);
  return response;
}

// The certificate is verified, so an error status comes from the weather service itself and other
// networks would not help. A redirect or a body that is no weather data is treated as unreachable.
static bool isServerError(int code) { return code >= 400; }

static Failure describeHttpFailure(const Response& response, const char* what, char* error,
                                   size_t errorSize) {
  if (isServerError(response.code)) {
    snprintf(error, errorSize, "The weather server reported error %d", response.code);
    return Failure::ServerError;
  }
  if (response.code == HTTP_CODE_OK) {
    snprintf(error, errorSize, "The %s data was incomplete or invalid", what);
  } else {
    strlcpy(error, "The weather server cannot be reached", errorSize);
  }
  return Failure::ServerUnreachable;
}

// ---------------------------------------------------------------- Weather

static Failure resolvePlace(State& state, bool setClock, char* error, size_t errorSize) {
  char url[kMaxUrl];
  if (buildGeocodingUrl(state.config.place, url, sizeof(url)) == 0) {
    strlcpy(error, "location.name: too long", errorSize);
    return Failure::PlaceNotFound;
  }
  const Response response = get(url, setClock);
  PlaceResult result = PlaceResult::Invalid;
  if (response.code == HTTP_CODE_OK) {
    result = parsePlace(response.body.get(), response.length, state.place);
  }
  if (result == PlaceResult::Invalid) {
    return describeHttpFailure(response, "location", error, errorSize);
  }
  if (result == PlaceResult::NotFound) {
    snprintf(error, errorSize, "location.name: \"%s\" was not found", state.config.place);
    return Failure::PlaceNotFound;
  }
  state.hasPlace = true;
  LOG("Place resolved");
  return Failure::None;
}

static Failure fetchForecast(State& state, bool setClock, char* error, size_t errorSize) {
  const Config& config = state.config;
  char url[kMaxUrl];
  const double latitude = config.hasCoordinates ? config.latitude : state.place.latitude;
  const double longitude = config.hasCoordinates ? config.longitude : state.place.longitude;
  if (buildForecastUrl(latitude, longitude, url, sizeof(url)) == 0) {
    strlcpy(error, "The weather request is too long", errorSize);
    return Failure::ServerError;
  }
  const Response response = get(url, setClock);
  if (response.code != HTTP_CODE_OK) {
    return describeHttpFailure(response, "weather", error, errorSize);
  }
  if (!isClockSet()) {
    strlcpy(error, "No time from the NTP servers or the weather server", errorSize);
    return Failure::NoClock;
  }
  if (!parseForecast(response.body.get(), response.length, currentTime(), state.forecast)) {
    state.lastNtpSync = 0;  // a wrong clock also makes the forecast invalid, so sync next time
    return describeHttpFailure(response, "weather", error, errorSize);
  }
  return Failure::None;
}

static Failure updateThroughCurrentNetwork(State& state, char* error, size_t errorSize) {
  TimeZone zone;
  TimeZone::parse(state.config.timezone, zone);
  bool isSyncDue = isNtpSyncDue(zone, state.lastNtpSync, isClockSet(), currentTime());
  if (isSyncDue && syncClock(state.config)) {
    state.lastNtpSync = currentTime();
    isSyncDue = false;
  }
  // If NTP failed, the weather server sets the clock. That is no sync, so NTP stays due.
  if (!state.config.hasCoordinates && !state.hasPlace) {
    const Failure failure = resolvePlace(state, isSyncDue, error, errorSize);
    if (failure != Failure::None) return failure;
  }
  return fetchForecast(state, isSyncDue, error, errorSize);
}

// ---------------------------------------------------------------- Wi-Fi

enum class Join { Connected, Absent, Failed };

struct AccessPoint {
  int32_t channel = 0;  // 0 = unknown
  uint8_t bssid[6] = {};
};

static Join join(const WifiNetwork& network, const AccessPoint& accessPoint, bool stopIfAbsent) {
  const uint32_t start = millis();
  // The status of the previous network lingers until its disconnect event has been handled
  WiFi.disconnect();
  while (WiFi.status() == WL_CONNECTED && millis() - start < 1000) delay(10);

  const bool isKnown = accessPoint.channel != 0;
  WiFi.begin(network.ssid, network.password[0] != '\0' ? network.password : nullptr,
             accessPoint.channel, isKnown ? accessPoint.bssid : nullptr);
  Join result = Join::Failed;
  while (millis() - start < kConnectMs) {
    const wl_status_t status = WiFi.status();
    if (status == WL_CONNECTED) {
      result = Join::Connected;
      break;
    }
    if (stopIfAbsent && status == WL_NO_SSID_AVAIL) {
      result = Join::Absent;
      break;
    }
    delay(20);
  }
  LOG("Wi-Fi: %s after %lu ms", result == Join::Connected ? "connected" : "failed",
      millis() - start);
  return result;
}

// Tries the networks one by one and keeps track of the outcome.
class NetworkSearch {
 public:
  NetworkSearch(State& state, char* error, size_t errorSize)
      : state_(state), config_(state.config), error_(error), errorSize_(errorSize) {}

  Failure run(bool compareAccessPoints) {
    strlcpy(error_, "None of the Wi-Fi networks could be joined", errorSize_);
    if (!compareAccessPoints && tryLastAccessPoint()) return failure_;
    hasScanned_ = true;
    if (tryVisibleNetworks()) return failure_;
    if (hasAttemptsLeft() && tryVisibleNetworks()) return failure_;
    for (int i = 0; i < config_.networkCount; ++i) {
      if (config_.networks[i].hidden && tryNetwork(i)) break;
    }
    return failure_;
  }

 private:
  // The functions return true when the search is over.

  // Several access points can share a name, for example a router and its repeater. A connection by
  // name takes the first one found, however weak it is.
  bool tryLastAccessPoint() {
    if (state_.network[0] == '\0' || state_.channel == 0) return false;
    AccessPoint accessPoint;
    accessPoint.channel = state_.channel;
    memcpy(accessPoint.bssid, state_.bssid, sizeof(accessPoint.bssid));
    for (int i = 0; i < config_.networkCount; ++i) {
      if (strcmp(config_.networks[i].ssid, state_.network) == 0) {
        return tryNetwork(i, accessPoint, true);
      }
    }
    return false;
  }

  bool tryVisibleNetworks() {
    WiFi.disconnect();
    const int found = WiFi.scanNetworks();
    LOG("Wi-Fi: scan found %d networks", found);
#if DEBUG
    for (int k = 0; k < found; ++k) {
      int index = 0;  // names of other networks are nobody's business
      for (int i = 0; i < config_.networkCount; ++i) {
        if (WiFi.SSID(k) == config_.networks[i].ssid) index = i + 1;
      }
      LOG("Wi-Fi:   network %d, access point ..%02X:%02X, channel %d, %d dBm", index,
          WiFi.BSSID(k)[4], WiFi.BSSID(k)[5], WiFi.channel(k), WiFi.RSSI(k));
    }
#endif
    bool isOver = false;
    for (int i = 0; i < config_.networkCount && !isOver; ++i) {
      int best = -1;
      for (int k = 0; k < found; ++k) {
        if (WiFi.SSID(k) == config_.networks[i].ssid &&
            (best < 0 || WiFi.RSSI(k) > WiFi.RSSI(best))) {
          best = k;
        }
      }
      if (best >= 0) {
        AccessPoint accessPoint;
        accessPoint.channel = WiFi.channel(best);
        memcpy(accessPoint.bssid, WiFi.BSSID(best), sizeof(accessPoint.bssid));
        LOG("Wi-Fi: network %d is on channel %d with %d dBm", i + 1, accessPoint.channel,
            WiFi.RSSI(best));
        isOver = tryNetwork(i, accessPoint);
      } else if (found < 0 && !config_.networks[i].hidden) {
        isOver = tryNetwork(i);  // the scan itself failed
      }
    }
    WiFi.scanDelete();
    return isOver;
  }

  // Also true for networks that were not seen: a scan can miss one with a weak signal.
  bool hasAttemptsLeft() const {
    for (int i = 0; i < config_.networkCount; ++i) {
      if (attempts_[i] < kAttempts) return true;
    }
    return false;
  }

  bool tryNetwork(int index, const AccessPoint& accessPoint = AccessPoint(),
                  bool stopIfAbsent = false) {
    if (attempts_[index] >= kAttempts) return false;
    if (millis() - start_ > kUpdateMs) return true;
    LOG("Wi-Fi: trying network %d", index + 1);
    const Join joined = join(config_.networks[index], accessPoint, stopIfAbsent);
    if (joined != Join::Absent) ++attempts_[index];  // if only missed, the scan may still find it
    if (joined != Join::Connected) return false;

    const int8_t signal = WiFi.RSSI();
    const uint8_t channel = WiFi.channel();
    uint8_t bssid[sizeof(state_.bssid)] = {};
    if (const uint8_t* current = WiFi.BSSID()) memcpy(bssid, current, sizeof(bssid));
    LOG("Wi-Fi: signal %d dBm from access point ..%02X:%02X", signal, bssid[4], bssid[5]);
    failure_ = updateThroughCurrentNetwork(state_, error_, errorSize_);
    if (failure_ == Failure::ServerUnreachable) return false;
    strlcpy(state_.network, config_.networks[index].ssid, sizeof(state_.network));
    state_.signal = signal;
    state_.channel = channel;
    memcpy(state_.bssid, bssid, sizeof(state_.bssid));
    if (hasScanned_) state_.lastScan = currentTime();
    return true;
  }

  State& state_;
  const Config& config_;
  char* const error_;
  const size_t errorSize_;
  const uint32_t start_ = millis();
  uint8_t attempts_[kMaxNetworks] = {};
  bool hasScanned_ = false;
  Failure failure_ = Failure::NoNetwork;
};

Failure updateFromNetwork(State& state, bool compareAccessPoints, char* error, size_t errorSize) {
  WiFi.persistent(false);  // before anything else, or the credentials end up in flash
  WiFi.mode(WIFI_STA);
#if DEBUG
  static bool isLogging = false;  // once per boot
  if (!isLogging) {
    WiFi.onEvent(
        [](arduino_event_id_t, arduino_event_info_t info) {
          LOG("Wi-Fi: disconnected, reason %u", info.wifi_sta_disconnected.reason);
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent(
        [](arduino_event_id_t, arduino_event_info_t info) {
          LOG("Wi-Fi: associated on channel %u", info.wifi_sta_connected.channel);
        },
        ARDUINO_EVENT_WIFI_STA_CONNECTED);
    isLogging = true;
  }
#endif
  TimeZone zone;
  TimeZone::parse(state.config.timezone, zone);
  // The same once-a-day rule as for the clock
  if (isNtpSyncDue(zone, state.lastScan, isClockSet(), currentTime())) compareAccessPoints = true;
  const Failure failure = NetworkSearch(state, error, errorSize).run(compareAccessPoints);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  LOG("Free heap: %u bytes, lowest %u; free stack: %u bytes", ESP.getFreeHeap(),
      ESP.getMinFreeHeap(), uxTaskGetStackHighWaterMark(nullptr));
  return failure;
}
