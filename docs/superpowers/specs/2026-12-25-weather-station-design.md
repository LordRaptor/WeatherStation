# Weather station firmware: design

Status: approved by the owner on 2026-12-25.

Items marked **(call)** were settled by the designer, not requested by the owner. Everything else
was requested or agreed by the owner, or is a fact about the hardware or service.

## Intent

A battery-powered e-paper display in the owner's bedroom. The first glance in the morning must
answer "how do I dress today?": the weather now and what to expect during the day. A forecast for
the next few days comes second.

## Goals

- Show current weather, today's course and the next four days.
- Fetch the weather over Wi-Fi from an online API.
- Read Wi-Fi networks, location and NTP servers from a file on the microSD card.
- Support several Wi-Fi networks and use the first one that works.
- Run a couple of months per charge.
- Never pass off an old forecast as a fresh one.

## Non-goals

- A clock. It was dropped to save battery. The date and the time of the last update are shown.
- Battery level without extra hardware. The board cannot measure it (see Constraints). An optional voltage
  divider makes it possible, see `docs/battery.md`.
- Clothing advice, on-device configuration, web interface, over-the-air updates, local sensors.
- Units other than metric, languages other than English **(call)**.

## Anti-goals

- Full-screen flashing during the night without a button press.
- Credentials in git or in the board's flash.
- An empty or frozen screen with no explanation when something fails.

## Constraints

Hardware facts come from Elecrow's V1.3 schematic and examples. The owner's board revision is unknown.

- Panel: 792x272, black/white, about 14 x 5 cm, no backlight.
- GPIO7 switches the panel's ground, GPIO42 the SD card's ground. Both are on when HIGH. GPIO42 is
  not yet in `include/pins.h`. It is not an RTC pin, so holding its level in deep sleep needs the
  digital pad hold.
- GPIO41 drives the power LED. It stays off.
- The SD card and the panel use different pins and need separate SPI peripherals.
- All five buttons are active low with external pull-ups, on RTC pins (1, 2, 4, 5, 6). The installed
  SDK supports `ESP_EXT1_WAKEUP_ANY_LOW` on the ESP32-S3, so any of them can wake the board.
- The battery is not connected to any GPIO. When it is empty the last image stays visible, unless the
  optional monitor on GPIO8 has replaced it with a message before.
- The CH340 is powered from USB only and does not load the battery.
- Battery connector: SH1.0 2-pin, 3.7 V LiPo, with on-board charging.
- Platform 6.12.0 / Arduino core 2.0.17 and `qio_opi` stay as they are.

## Approaches considered

1. **Wake, do one job, deep sleep (chosen by the owner).** Every wake is a fresh boot that handles
   its cause and sleeps again; state lives in RTC memory. Best battery life. A button press costs a
   short boot, and each fetch rejoins Wi-Fi.
2. **Keep running in light sleep.** Simpler flow and slightly faster buttons, but a permanently
   higher draw. The e-paper redraw dominates the button delay anyway.
3. **ESPHome.** Least code, but Wi-Fi settings are compiled in instead of read from SD, and it would
   replace the existing project.

## Behaviour

### Wake causes

| Cause | Action |
|---|---|
| Power-on or reset | Read config, fetch, draw |
| Timer | Read config, fetch, draw |
| Rotary up / down | Step through A, B and Details, no Wi-Fi. From the status screen: return to the last view **(call)** |
| Rotary press | Read config, fetch now, draw. Also works at night |
| Menu | Status screen, then icon page 1, icon page 2 and status again, no Wi-Fi |
| Exit | View A, no Wi-Fi |

After a button action the board stays awake about 5 seconds for further presses **(call)**. It must
not enter sleep in a way that a held or stuck button wakes it in a loop. It handles buttons for at most
2 minutes per wake. Then it sleeps, and only buttons that have been quiet can wake it before the next
timer wake **(call)**.

The chosen view persists. The first scheduled update of each day switches back to A, even if the
fetch fails. Any scheduled update closes the status screen **(call)**.

### Schedule

- By default updates run hourly from 06:00 to 23:00 inclusive. Times are local. No scheduled wakes
  or redraws happen outside that window.
- Compute the next wake from the clock after the update. A timer wake that comes less than 10 minutes
  early because of drift counts as the planned time, for the schedule and for the day shown
  **(call)**.
- When no update comes before the next morning, the update time becomes "Paused until 06:06", inverted
  and with a moon, and the headings leave out "Tomorrow" and "Today". "Offline" comes first.
- Start each update at a random 5 to 8 minutes after its slot, and keep retries away from the full
  hour. Many clients fetch at the full hour: the first two updates recorded at that moment failed (503
  and a timeout), while those in between succeeded. Manual updates start at once.
- Skip a slot whose update would start less than 10 minutes away, unless the change to tomorrow's
  weather lies between now and that slot **(call)**.
- After a failed fetch, retry after 10 and then 20 minutes, then resume the schedule. Retries stay
  inside the update window. Never retry in a tight loop **(call)**. Without a clock or after a crash
  the window is unknown, so those retries also run at night.
- Failures are counted anew from the first scheduled update of each day. A failed fetch started with
  the rotary press does not count and keeps the planned wake **(call)**.

### Today and tomorrow

From 20:00 (configurable) both views show tomorrow, headed for example "Tomorrow, Sat 10 October".
The "now" values stay current. High and low refer to the day shown, 07-22h like the chart, and
are labelled as such. The four-day list starts with the day after the day shown and keeps whole-day
values.

After midnight the display keeps the previous evening's image until the first update. Its explicit
date keeps it unambiguous. A button press at night redraws it as "today" **(call)**.

### Clock

- The internal RTC runs through deep sleep and drifts only slightly: about 12 ms in 23 minutes were
  measured. Sync over NTP once a day: an update syncs if the clock is unset or the last successful
  sync was not on the current local date, so normally the first update of the day. All other updates
  skip NTP, also those started with the rotary press.
- NTP servers come from the config; default `pool.ntp.org`. Wait at most about 5 seconds.
- If a due sync fails, set the clock from the `Date` header of the weather response, so that it does
  not drift where NTP is blocked **(call)**. Without either, keep the RTC time. This does not count as
  a sync: NTP is tried again at every update until it succeeds, and the status screen shows the last
  real sync.
- Local time uses a POSIX time zone rule from the config, so daylight saving changes work offline
  **(call)**. The API only returns a fixed offset.

### Wi-Fi

- Reconnect to the last access point that worked, by its address and channel. A connection by name
  can end up at a weak repeater although the router is near.
- Scan at the first update of the day, at updates started by the user (who may have moved the device)
  and if the last access point fails. Then try the visible networks in file order, each through its
  strongest access point, followed by networks marked `hidden` **(call)**.
- A network "works" if it connects and the weather server is reachable through it. If not, go on to
  the next one. An HTTP error from the server itself (such as 429 or 5xx) does not trigger a
  switch **(call)**.
- About 10 seconds per connection attempt, up to 8 networks **(call)**.
- With a weak signal a scan can miss the network, and joining it or reaching the server can fail once.
  So if nothing worked, scan again; each network gets up to two attempts per update.
- The status screen shows the signal strength of the last successful update, as bars and in dBm.
- If an update started by the user fails, the label with the time of the update says so.
- Use `WiFi.persistent(false)` so credentials are not stored in flash.

### Weather data

Provider: Open-Meteo, no key. One HTTPS request per update, with `timezone=auto`,
`timeformat=unixtime`, `forecast_days=6` and km/h, Celsius, mm.

- `current`: temperature, apparent temperature, weather code, is_day, wind speed
- `hourly`: temperature, apparent temperature, precipitation probability, weather code, wind speed,
  humidity, precipitation, wind gusts, sea level pressure
- `daily`: weather code, minimum and maximum temperature, sunrise, sunset, highest UV index

A similar request measured 2.3 KB. This one carries 144 hourly entries and will be larger. Responses
are chunked under HTTP/1.1; HTTP/1.0 returned an unchunked body. Verify the server certificate with
a CA bundle rather than one pinned certificate. Keep the provider behind one small interface so it
can be replaced. Validate the response before replacing the stored forecast. A forecast that does not
cover the current time is rejected, and the update counts as failed.

The licence (CC BY 4.0) is credited with a link in the README. The owner does not want a credit on
the display.

### Stored state

RTC memory (8 KB, lost on power loss) holds the compacted forecast, the current view, the last good
config, the last working network, resolved coordinates, timestamps and the last error. The forecast
covers all 6 days, so an offline device can still show today from yesterday's data.

### Failures

- **Fetch fails, forecast stored:** keep showing it. Take "now" from the stored hourly forecast for
  the current hour. When the last fetch failed and the data will be more than 2 hours old by the
  next planned wake, replace "Updated 07:00" with an inverted "Offline, data from Fri 07:00"
  **(call)**. Age alone does not trigger it, so a button press at night does not look like a fault. If the stored data no longer covers the day, treat it as
  no forecast.
- **No forecast stored:** show a plain message: which step failed and what to do.
- **SD card unreadable:** use the config in RTC memory if there is one, and note it on the status
  screen. Otherwise show a message.
- **Config invalid:** always show a message naming the field and the problem, never a password.
- Every message screen says that a rotary press retries.

## Screens

Reference: `2026-12-25-weather-station-layouts.png`. Sizes and proportions guide the result; exact
pixels are the builder's.

- **A, day curve (main).** Left: date, icon, temperature, feels-like, high/low, wind, update time.
  Middle: temperature line and rain probability bars for 07-22h, with a rain line on top. Right: next
  four days. When today is shown, the current hour is highlighted on the axis, and past hours are
  faded to a dotted line and hollow bars. A dotted line marks 100% rain probability.
  Until noon the left column also shows the night's low (00:00 to 07:00), inverted at 3° or below
  because roads may be icy. The evening view does not show it.
- **B, parts of the day.** Left: now. Right: Morning, Midday, Afternoon, Evening, each with icon,
  temperature and rain chance. Bottom: date, update time, next four days. The current part's label is
  inverted when today is shown **(call)**.
- **Details.** For curiosity, not for the first glance. Always today, 00-24h: curves for temperature,
  feels-like (dotted) and humidity, bars for the amount of rain or melted snow, current hour
  highlighted. Right: humidity, pressure and its trend over 3 hours, wind, strongest gust, highest UV
  index, sunrise, sunset. All values beyond those of A and B are optional in the response; missing
  ones show as "-" or "unknown" and never make the update fail.
- **Status.** Connected network, resolved place, last update, last NTP sync, last error, next update,
  firmware version.
- **Icon pages.** All icons with their names, on two numbered pages.

In tomorrow mode the heading and the rain line must both fit in A, and B needs room for the heading.

Rules **(call)**:

- Rain line: a wet hour has at least 50% rain probability. Consider the rest of the day shown, up to
  22h. Text: "Rain from 15:00", "Rain until 11:00" if it is wet now, or "No rain expected". Say
  "Snow" when the weather code of the first wet hour is snow. Freezing rain or drizzle comes before
  other rain: "Freezing rain from 16:00".
- Parts of the day: Morning 06-11, Midday 11-14, Afternoon 14-18, Evening 18-22 (end exclusive).
  Temperature is the rounded average, rain the highest probability, icon the most severe code.
- Icons: clear, partly cloudy, overcast, fog, drizzle, showers, rain, heavy rain, snow, heavy snow,
  thunderstorm, hail, freezing rain or drizzle; night versions of clear, partly cloudy and showers for
  "now". Freezing rain is the most severe, also for a day whose own code says otherwise.
- The degree sign must render. The bundled Adafruit GFX fonts do not contain it.
- Use a full refresh for updates and for every sixth screen switch in a row. Other switches use a fast
  refresh; its very faint ghosting was judged acceptable on the real panel. It needs the old image,
  which is drawn again from the stored state after a wake and must match the stored checksum.

## Configuration

`/config.json` in the root of the SD card. The repository contains `config.example.json`;
`config.json` is ignored by git.

```json
{
  "wifi": [
    { "ssid": "Home", "password": "change-me" },
    { "ssid": "Phone hotspot", "password": "change-me", "hidden": true }
  ],
  "location": { "name": "Berlin" },
  "timezone": "CET-1CEST,M3.5.0,M10.5.0/3",
  "ntp_servers": ["pool.ntp.org"],
  "schedule": {
    "first_update": "06:00",
    "last_update": "23:00",
    "interval_minutes": 60,
    "show_tomorrow_from": "20:00"
  }
}
```

- Required: at least one network, a location and a time zone. The rest has the defaults shown.
- `location` takes a `name`, or `latitude` and `longitude`, which take precedence. A name is resolved
  through Open-Meteo's geocoding once and again when it changes. The first match is used, and the
  status screen shows place and country so a wrong match is noticeable **(call)**.
- Open networks omit `password`. Up to 3 NTP servers. Minimum interval 15 minutes **(call)**.
- Unknown keys are ignored. There is no API key field because the provider needs none.
- The file is read on every fetch, so edits apply at the next update or rotary press. The card is
  powered off otherwise.

## Power

Target: two months on 2000 mAh. This capacity is an assumption **(call)**.
With 80% usable capacity that allows an average of about 1.1 mA. A fetch estimated at 10 s and 120 mA,
18 times a day, averages about 0.25 mA. That leaves roughly 0.8 mA for deep sleep.

The owner has no battery yet, so development runs on USB power and the two-month target stays unproven
until a battery is there. USB also powers the CH340, so the sleep current must be measured at the
battery connector. This is a follow-up step and does not block the build.

Until then, build for low power anyway: in sleep, the SD card, LED and radio are off and the panel is
hibernated. Log the awake time of every wake on serial, so the active share can be checked over USB.
Keep the sleep preparation in one place, so changes after the measurement (such as also cutting panel
power) stay small. If the sleep current exceeds the budget, find the cause or bring the numbers back to
the owner.

## Code structure and testing

- Keep decision logic free of hardware calls: config validation, API parsing, schedule, today or
  tomorrow, rain line, parts of the day, staleness.
- Test that logic with PlatformIO's `native` environment and run the tests in CI. The firmware
  environment stays the default for `pio run`. The owner's PC has no `gcc` on its PATH, so local test runs need
  a compiler first.
- Verify on hardware: SD read, network fallback, offline behaviour, every button, evening and morning
  transitions. Sleep current follows once there is a battery.

## Debug output

A `DEBUG` build flag switches serial output on or off. The default build and releases are silent; the
`crowpanel_579_debug` environment sets `DEBUG=1`. Passwords are never logged.

## Repository changes

- `include/pins.h`: add SD power (42) and LED (41).
- `.gitignore`, `CLAUDE.md`: replace `include/secrets.h` with the SD config; document tests.
- `README.md`: SD setup, config reference with common time zone strings, buttons, battery connector,
  Open-Meteo credit.

## Left to the builder

Module layout, JSON and font libraries, icon drawing, exact pixel positions, RTC data format, timeouts
within the limits above, and how the CA bundle is produced.
