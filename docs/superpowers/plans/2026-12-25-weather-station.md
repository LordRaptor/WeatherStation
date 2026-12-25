# Weather Station Firmware Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A deep-sleeping e-paper weather display configured from the SD card.

**Architecture:** All decisions and all drawing live in two hardware-free libraries, `lib/core` and `lib/ui`, tested on the host. `src/` holds thin device adapters and a wake handler that does one job and sleeps. State is kept in RTC memory.

**Tech Stack:** PlatformIO, Arduino core 2.0.17, C++17, ArduinoJson 7, GxEPD2 1.6.9, Unity.

**Spec:** `docs/superpowers/specs/2026-12-25-weather-station-design.md`

## Global Constraints

- Platform `espressif32@6.12.0`, `qio_opi`, `default_8MB.csv` unchanged. `pio run` builds only `crowpanel_579`.
- `lib/core` and `lib/ui` include no Arduino or ESP headers and must build for ESP32 and host, without warnings under `-Wall -Wextra`.
- Never print or display a password. Never write credentials to flash (`WiFi.persistent(false)`).
- Never open, print or commit `local/config.json`.
- Serial output only through `LOG(...)`, which compiles to nothing when `DEBUG` is 0.
- Units metric, texts English. Style: 2 spaces, Google-like naming as in `src/main.cpp` (`kConstant`, `camelCase` functions).
- Commits: Conventional Commits, ending with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.
- Parallel tasks use separate build directories (`PLATFORMIO_BUILD_DIR`), touch only their own files and leave committing to the coordinator.

## Review Focus

1. `config.json` saved by Windows Notepad with a UTF-8 BOM: must parse. (Task 2)
2. A Wi-Fi network with a login page returns HTML instead of JSON: treat the network as not working and try the next. (Tasks 3, 5)
3. Null values in the API response, or a truncated one: rejected or defaulted, and the stored forecast survives. (Task 3)
4. Winter values such as "-12° / -18°" and "-12°" as main temperature: must not overlap or leave the screen. (Task 4)
5. Non-ASCII place names such as "München": encoded in the URL and drawn correctly. (Tasks 3, 4)

---

### Task 1: Scaffolding and shared types

**Files:** Modify `platformio.ini`, `.github/workflows/ci.yml`, `include/pins.h`. Create `lib/core/src/core/types.h`.

- [ ] `platformio.ini`: add `env:crowpanel_579_debug` (extends the firmware env, `-DDEBUG=1`) and `env:native` (`platform = native`, `test_framework = unity`, `-std=gnu++17`). ArduinoJson `^7` in both.
- [ ] CI: run `pio test -e native` and build both firmware environments.
- [ ] `pins.h`: `kSdPower = 42` (HIGH = on), `kPowerLed = 41`.
- [ ] `types.h` defines `Config`, `WifiNetwork`, `Forecast`, `HourForecast`, `DayForecast`, `CurrentWeather`; see the file for the exact fields. `sizeof(Config) + sizeof(Forecast) < 4096`.
- [ ] Verify: both firmware builds succeed. Commit.

### Task 2: Time zone, configuration, schedule

**Files:** Create in `lib/core/src/core/`: `time_zone.{h,cpp}`, `config.{h,cpp}`, `schedule.{h,cpp}`. Tests: `test/test_time_zone`, `test/test_config`, `test/test_schedule`.

**Produces:**

```cpp
struct CivilTime { int16_t year; uint8_t month, day, weekday /*0=Sunday*/, hour, minute, second; };
class TimeZone {
 public:
  static bool parse(const char* posix, TimeZone& out);  // std/dst names incl. <+03>, Mm.w.d rules, /time
  int32_t offsetAt(uint32_t utc) const;                 // seconds east of UTC
  CivilTime toLocal(uint32_t utc) const;
  uint32_t toUtc(int year, int month, int day, int minuteOfDay) const;  // day may overflow the month
};
struct ConfigResult { bool ok; char error[96]; };       // error names the field, never a password
ConfigResult parseConfig(const char* json, size_t length, Config& out);  // out untouched on failure
uint32_t nextUpdate(const Config&, const TimeZone&, uint32_t now, uint8_t consecutiveFailures);
bool isFirstUpdateOfDay(const TimeZone&, uint32_t previousUpdate, uint32_t now);  // previous 0 = true
```

- [ ] Time zone tests: Berlin summer/winter offsets on both sides of both 2026 changeovers (2026-03-29 01:00 UTC, 2026-10-25 01:00 UTC); New York `EST5EDT,M3.2.0,M11.1.0`; southern hemisphere `AEST-10AEDT,M10.1.0,M4.1.0/3`; `<+0530>-5:30`; `UTC0`; rejects empty, `Europe/Berlin`, trailing garbage; `toUtc` round trip and month overflow.
- [ ] Config tests: `config.example.json` content; defaults; BOM; coordinates override name; open network; `hidden`; errors for missing wifi, location and timezone, bad JSON, bad time `25:00`, interval below 15, last before first, password shorter than 8, more than 8 networks, more than 3 NTP servers, coordinates out of range, over-long strings. One test asserts the password never appears in `error`.
- [ ] Schedule tests (Berlin, defaults): 07:00:30 → 08:00; 06:58 → 08:00 (slot under 10 minutes away is skipped); 23:00:30 → 06:00 next day; 03:00 → 06:00; failure 1 → +10 min; failure 2 → +20 min, never later than the next regular slot; failure 3 → regular; failure 1 at 22:55 → 06:00 next day unless the retry is still inside the window; the night of each changeover still gives 06:00 local.
- [ ] Red, green for each module.

### Task 3: Weather data and view models

**Files:** Create in `lib/core/src/core/`: `open_meteo.{h,cpp}`, `views.{h,cpp}`. Tests: `test/test_open_meteo`, `test/test_views`.

**Consumes:** `types.h`, `time_zone.h` from Task 2 (its header is fixed above).

**Produces:**

```cpp
size_t buildForecastUrl(double latitude, double longitude, char* out, size_t size);
size_t buildGeocodingUrl(const char* place, char* out, size_t size);  // percent-encoded, count=1
bool parseForecast(const char* json, size_t length, uint32_t fetchedAt, Forecast& out);  // out untouched on failure
struct Place { double latitude, longitude; char label[64]; };         // "Berlin, Germany"
enum class PlaceResult { Found, NotFound, Invalid };
PlaceResult parsePlace(const char* json, size_t length, Place& out);

enum class Icon : uint8_t { Clear, PartlyCloudy, Overcast, Fog, Drizzle, Rain, Snow, Thunder, ClearNight, PartlyCloudyNight };
Icon iconFor(uint8_t wmoCode, bool isDay = true);
struct DayColumn { char label[4]; Icon icon; int16_t high, low; };
struct PartOfDay { Icon icon; int16_t temperature; uint8_t rainProbability; bool isCurrent; };
struct WeatherView {
  bool tomorrow;                 // the chart, parts and high/low show tomorrow
  char date[24];                 // today, "Fri 9 October"
  char heading[40];              // "Tomorrow, Sat 10 October", empty for today
  Icon icon; int16_t temperature, feelsLike, wind, high, low;
  char rainLine[32];
  bool offline; char updated[40];  // "Updated 07:00" or "Offline, data from Fri 07:00"
  int16_t hourTemperatures[16]; uint8_t hourRain[16];  // 07..22 local
  int8_t currentHourIndex;       // 0..15, -1 = no marker
  PartOfDay parts[4]; DayColumn days[4]; uint8_t dayCount;
};
bool buildWeatherView(const Forecast&, const Config&, const TimeZone&, uint32_t now, bool lastFetchFailed, WeatherView& out);  // false = data does not cover the shown day or now
```

- [ ] Parser tests with a real recorded Berlin response as fixture, plus: null rain probability → 0; null temperature, truncated JSON, HTML and API error JSON → false with `out` unchanged; geocoding "München", empty result → `NotFound`.
- [ ] View tests: every rule in the spec's "Rules", "Today and tomorrow" and "Failures" sections, each with its own named test; 19:59 vs 20:00; rounding of negative temperatures; `offline` needs both a failed fetch and data older than 2 hours; "now" from the hourly data once older than 2 hours; data from yesterday still shows today; six-day-old data → false; a changeover day.
- [ ] Red, green.

### Task 4: Canvas, fonts, icons, screens

**Files:** Create in `lib/ui/src/ui/`: `canvas.{h,cpp}`, `fonts.{h,cpp}` (generated), `icons.{h,cpp}`, `screens.{h,cpp}`; `scripts/generate_fonts.py`; `scripts/preview_screens.py` (PBM to PNG). Test: `test/test_ui`.

**Consumes:** `core/views.h` as defined in Task 3.

**Produces:**

```cpp
class Canvas {  // 792x272, 1 bit, row-major, MSB first, 1 = white, 99 bytes per row
 public:
  static constexpr int kWidth = 792, kHeight = 272;
  const uint8_t* data() const;
};
struct StatusView { char network[33], place[64], lastUpdate[32], lastNtpSync[32], nextUpdate[32], lastError[96], note[64], version[32]; };
struct MessageView { char title[48]; char detail[160]; };  // the screen adds "Press the rotary switch to retry"
void drawDayCurve(Canvas&, const WeatherView&);
void drawDayParts(Canvas&, const WeatherView&);
void drawStatus(Canvas&, const StatusView&);
void drawMessage(Canvas&, const MessageView&);
```

- [ ] Fonts: an open-licensed Arial-like face (Arimo or Liberation Sans), regular and bold, only the sizes used, Latin-1 plus replacement glyph; licence file next to the generated code. UTF-8 decoding in text drawing.
- [ ] Layout follows the reference PNG and the spec's "Screens" section. No credit on the display.
- [ ] Tests write PBM files to `.pio/previews/` for: both views today, tomorrow, offline, extreme cold ("-12°", "-12° / -18°"), heat ("38°"), 100% rain; status with "München, Germany"; messages with the longest texts. Assertions: text extents of neighbouring blocks do not overlap at the extremes, nothing is clipped, canvas edges are blank.
- [ ] Inspect every preview as an image and fix what looks wrong.

### Task 5: Device layer and wake handler

**Files:** Create in `src/`: `debug_log.h`, `state.{h,cpp}`, `sd_config.{h,cpp}`, `network.{h,cpp}`, `panel.{h,cpp}`, `power.{h,cpp}`; rewrite `src/main.cpp`; CA bundle plus `scripts/update_ca_bundle.py`.

**Consumes:** everything above.

- [ ] `state`: one `RTC_DATA_ATTR` struct with magic/version: config, forecast, view, last network, resolved place and its name, timestamps, failure count, last error.
- [ ] `sd_config`: power on, mount on HSPI at 20 MHz with a 4 MHz fallback, read at most 16 KB, unmount, power off. Distinguish no card, no file and invalid content.
- [ ] `network`: last network, then scan and file order, then hidden ones; 10 s each; per network NTP (5 s), geocoding if needed, forecast; next network on connection failure or a non-API body; no switch on 429/5xx. HTTPS with the CA bundle, HTTP/1.0, 10 s timeout. `Date` header as clock fallback. Radio off afterwards.
- [ ] `panel`: GPIO7 on, push the canvas, full refresh for updates, hibernate.
- [ ] `power`: LED off, SD off, pad holds, wait for button release (a button stuck for 10 s is left out of the wake mask), timer plus EXT1 any-low wake, awake time logged.
- [ ] `main`: the spec's wake table, 5 s window for further presses, first update of the day resets to view A.
- [ ] Verify on the board (debug build, COM4): missing config shows the message, no reset loops, sleeps and wakes by timer.

### Task 6: Documentation

**Files:** Modify `README.md`, `CLAUDE.md`.

- [ ] README: SD card setup, config reference with common time zone strings, buttons, debug build, tests, battery connector and polarity, Open-Meteo credit and font licence. CLAUDE.md: SD config replaces `secrets.h`, `DEBUG`, native tests, GPIO42, module layout.

### Task 7: End-to-end check and merge

- [ ] With the owner's config on the card: real fetch, second fetch after timer wake, NTP sync, memory headroom, awake time.
- [ ] Fresh reviewer on the whole branch; fix confirmed findings; merge through PRs with green CI.

## Progress (paused 2026-12-25)

Tasks 1 to 6 are done, plus the owner's logo on the status screen. The code runs on the board with the
owner's config. An independent review found the points below. Fix them (test first in `lib/core`), then
repeat the board check, open the PR, merge with green CI.

- [ ] 1. An early timer wake (NTP says 19:59:45) shows today, skips the 20:00 slot and switches to tomorrow at 21:00. If the slot that caused the wake is under 10 minutes ahead, use the slot time as "now" for the view, `nextUpdate` and first update of the day. Also, `nextUpdate` must not skip a near slot when `showTomorrowFrom` lies in (now, slot].
- [ ] 2. With NTP blocked, the `Date` header is used only while the clock is unset, so the clock drifts for months. Use it whenever NTP failed. Reject a forecast that does not cover the current time before it replaces the stored one.
- [ ] 3. `failureCount` carries over from evening to morning and counts manual presses. Reset it at the first scheduled update of the day; a failed manual fetch does not count and keeps the planned wake.
- [ ] 4. Data can be almost 3 hours old without the offline label. After a failed fetch, judge the age at the next planned wake.
- [ ] 5. A chattering button keeps the board awake without limit. Cap button time at 2 minutes per wake, then sleep without that button.
- [ ] 6. Lost presses: `src/buttons.cpp` drops a press if the pin has bounced back HIGH when the first edge is handled; `src/power.cpp` treats a press just before sleep as a stuck button.
- [ ] README: without a clock or after a crash, retries also run at night.
- [ ] Board: measure clock drift over a sleep, confirm the release build is silent on serial.
- [ ] Owner: try all five buttons, including rotary down from sleep; check the evening switch and the first morning update.
- [ ] Once there is a battery: measure the sleep current.
