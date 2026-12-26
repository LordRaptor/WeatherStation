# WeatherStation

Weather display firmware for the [Elecrow CrowPanel ESP32 5.79" E-Paper HMI](https://www.elecrow.com/wiki/CrowPanel_ESP32_E-paper_5.79-inch_HMI_Display.html)
(ESP32-S3-WROOM-1-N8R8, 792x272), built with PlatformIO. It fetches the forecast over Wi-Fi,
draws it and goes back to deep sleep until the next update or button press.

There are three weather views, shown here with sample data. Units are metric.

**Day curve** (default): the weather now, temperature and chance of rain from 07:00 to 22:00, and
the next four days. The high and low on the left cover the same hours; those of the next days cover
the whole day. Until noon it also shows the lowest temperature between 00:00 and 07:00, white on black
at 3° or below because roads may be icy.

![Day curve view](docs/images/a-today.png)

**Parts of the day**: average temperature and highest chance of rain for morning (06-11), midday
(11-14), afternoon (14-18) and evening (18-22).

![Parts of the day view](docs/images/b-today.png)

**Details**: today from midnight to midnight, also in the evening. Temperature, feels-like, humidity
and the amount of rain or melted snow for every hour, plus air pressure, wind, UV index, sunrise and
sunset. Hours gone by are estimates for the location, not measurements.

![Details view](docs/images/details.png)

## Setup

1. Flash the firmware, see [Development](#development).
2. Copy `config.example.json` to the root of a FAT32 microSD card and name it `config.json`.
3. Enter your Wi-Fi networks, location and time zone. The file contains your passwords in plain
   text, so do not commit it.
4. Insert the card and press the rotary switch.

If something is wrong, the display says what. The card is read on every update, so changes apply at
the next one, or at once with a press of the rotary switch. Leave the card inserted: without it the
device uses the settings from the last read, but loses them on a reset or power loss.

## Configuration

`wifi`, `location` and `timezone` are required. Unknown fields are ignored. The file may be up to
16 KB.

| Field | Default | Description |
| --- | --- | --- |
| `wifi` | required | List of 1 to 8 networks |
| `wifi[].ssid` | required | Network name, up to 32 bytes |
| `wifi[].password` | none | 8 to 63 characters, or a 64-digit hex key. Omit it for open networks |
| `wifi[].hidden` | `false` | `true` if the network does not broadcast its name |
| `location.name` | none | Place name, up to 63 bytes |
| `location.latitude` | none | -90 to 90 |
| `location.longitude` | none | -180 to 180 |
| `timezone` | required | POSIX time zone rule, up to 63 characters, see below |
| `ntp_servers` | `["pool.ntp.org"]` | Up to 3 host names, each up to 63 characters |
| `schedule.first_update` | `"06:00"` | First update of the day, local time |
| `schedule.last_update` | `"23:00"` | No scheduled updates after this. Must not be before `first_update` |
| `schedule.interval_minutes` | `60` | 15 to 1440, counted from `first_update` |
| `schedule.show_tomorrow_from` | `"20:00"` | From this time the views show tomorrow |
| `battery.monitor` | `false` | `true` if the voltage divider from [docs/battery.md](docs/battery.md) is connected |
| `battery.calibration` | `1.0` | 0.8 to 1.25, corrects the measured voltage |

Times are 24-hour, `"00:00"` to `"23:59"`.

**Clock:** the time comes from the NTP servers once a day, normally at the first update. If they do
not answer, the weather server's time is used and NTP is tried again at the next update. The status
screen shows the last successful NTP sync.

**Wi-Fi:** the ESP32-S3 only supports 2.4 GHz; 5 GHz networks do not work. The last network that
worked is tried first, then the visible ones in the order of the list, then the hidden ones. If the
weather server cannot be reached through a network, the next one is tried.

**Location:** give a name, or both coordinates. Coordinates take precedence. For a name, the first
search result is used. Check the place and country on the status screen, and use coordinates if it
picked the wrong one.

**Time zone:** names like `Europe/Berlin` do not work. Common rules:

| Region | `timezone` |
| --- | --- |
| UTC | `UTC0` |
| UK | `GMT0BST,M3.5.0/1,M10.5.0` |
| Central Europe | `CET-1CEST,M3.5.0,M10.5.0/3` |
| Finland, Greece, Romania | `EET-2EEST,M3.5.0/3,M10.5.0/4` |
| India | `IST-5:30` |
| Japan | `JST-9` |
| Sydney, Melbourne | `AEST-10AEDT,M10.1.0,M4.1.0/3` |
| US Eastern | `EST5EDT,M3.2.0,M11.1.0` |
| US Central | `CST6CDT,M3.2.0,M11.1.0` |
| US Mountain | `MST7MDT,M3.2.0,M11.1.0` |
| US Pacific | `PST8PDT,M3.2.0,M11.1.0` |

Other zones are in the [posix_tz_db list](https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv).

## Use

| Button | Action |
| --- | --- |
| Rotary up / down | Step through the three views, or leave the status screen or icon pages |
| Rotary press | Read the card, update now and redraw |
| Menu | Status screen: network and signal strength, place, last and next update, clock sync, battery, last error, version. Press again for two pages that explain the weather icons |
| Exit | Day curve |

Only the rotary press uses Wi-Fi. The chosen view stays until the first scheduled update of the
next day, which returns to the day curve. Every update closes the status screen
and icon pages.

**Evening:** from `show_tomorrow_from` the chart, parts of the day, high/low and rain line show
tomorrow, under a "Tomorrow, ..." heading. The current weather stays. The display changes at the
first update or button press after that time. After midnight it keeps the evening's image until the
first update; a button press redraws it for the new day.

**Refresh:** switching screens uses a fast refresh without flicker (about 1 s). It can leave very faint
traces, so every sixth switch in a row and every update use a full refresh (about 2 s).

**Night:** the last update of the day replaces the update time with "Paused until 06:06", the time of
the next update. The headings then leave out "Tomorrow" and "Today", so they stay right after
midnight. The buttons work as always.

**Update times:** each scheduled update starts 5 to 8 minutes after its time, for example at 07:06:20
instead of 07:00, because the weather server is often overloaded at the full hour. The rotary switch
updates at once.

**Weak Wi-Fi:** each update tries a network up to twice. If an update you started still fails, the
update time changes to "Update failed, data 22:08". The status screen shows the signal of the last
successful update. With one bar (below -75 dBm), a place closer to the router is worth a try.
If a router and repeaters share a name, the strongest one is chosen once a day and whenever you press
the rotary switch, so press it after moving the device.

**Offline:** after a failed update the device tries again after 10 minutes, then after another 20,
then at the regular times. Retries stay between `first_update` and `last_update`, except while the
time is unknown or after a crash: then they also run at night. A failed update that you started with
the rotary switch does not change the planned times. The last forecast stays on the display. If it
will be more than 2 hours old by the next planned update, the update time changes to "Offline, data
from ...". Once it is that old, the current weather comes from the hourly forecast. When the stored
forecast no longer covers the day, a message with the last error replaces it. The forecast is lost
when the device is reset or loses power.

## Battery

The board runs from USB-C or a 3.7 V LiPo battery, which it charges over USB. Use a battery with a
protection circuit and an SH1.0 2-pin plug.

**Check the polarity before connecting it.** The battery's + and - wires must match the connector
on the board. Plugs are not wired consistently, and reversed polarity can destroy the board.

The board cannot measure the battery by itself. Without an added voltage divider there is no battery
level, and when the battery is empty, the last image stays on the display; check the date and update
time. Battery life has not been measured yet.

With the divider and `battery.monitor`, the status screen shows charge and voltage. Below about 3.7 V a
battery symbol appears on the weather views. Below 3.4 V updates stop and a message asks you to charge
the battery. They resume at a planned update or a press of the rotary switch, once it has 3.6 V.

[Battery and battery monitor](docs/battery.md) has notes on choosing a battery and connectors, and on
building and calibrating the divider. [Hardware notes](docs/hardware.md) list dimensions and connectors.

## Development

```sh
pio run                # build
pio run -t upload      # flash over USB-C
```

If the upload cannot connect, hold BOOT, tap RST, release BOOT and retry.
Pin assignments are in `include/pins.h`.

The default build prints nothing of its own on the serial port. The debug environment builds the
same firmware with `DEBUG=1`, which turns on log output:

```sh
pio run -e crowpanel_579_debug -t upload
pio device monitor     # 115200 baud
```

### Tests

`lib/core` (configuration, schedule, weather data) and `lib/ui` (drawing) do not depend on the
hardware and are tested on the computer. This needs `g++` on the `PATH`. The MinGW
compiler that comes with CLion (`bin/mingw/bin`) works.

```sh
pio test -e native
```

The UI tests write every screen to `.pio/previews` as PBM files. `python scripts/preview_screens.py`
converts them to PNG (needs `pip install pillow`).

### Generated files

- **Fonts** (`lib/ui/src/ui/fonts.h` and `fonts.cpp`): run
  `python scripts/generate_fonts.py <folder>` with the folder that contains the Liberation Sans
  2.1.5 TTF files. The download link is in the script. Needs `pip install freetype-py`.
- **Logo on the status screen** (`lib/ui/src/ui/logo.h` and `logo.cpp`): run
  `python scripts/generate_logo.py <png>` with the black 1024 px PNG of the logo. Needs
  `pip install pillow`.
- **Root certificates for HTTPS** (`certs/x509_crt_bundle.bin`): run
  `python scripts/update_ca_bundle.py` to download Mozilla's current list and rebuild the bundle.

## Releases

Every push and pull request is built by GitHub Actions. On `main`,
[semantic-release](https://semantic-release.gitbook.io/) derives the version from
[Conventional Commits](https://www.conventionalcommits.org/) and publishes a GitHub release
with the binaries:

| Commit | Release |
| --- | --- |
| `fix: ...` | patch |
| `feat: ...` | minor |
| `feat!: ...` or a `BREAKING CHANGE:` footer | major |
| `docs:`, `chore:`, `ci:`, ... | none |

The status screen shows the version. Local builds take it from git: `1.1.0` is that release,
`1.1.0-3-gabc1234` is 3 commits later, and `-dirty` means uncommitted changes.

Flash offsets for the release files: `bootloader.bin` at `0x0`, `partitions.bin` at `0x8000`,
`firmware.bin` at `0x10000`.

## Factory reset

This restores the Elecrow demo firmware the board ships with, using the
[files published by Elecrow](https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792/tree/4a33ac04974dae81318609f7c5449a82e291a239/factory_firmware).
It erases everything on the board, including saved settings.

The commands are for PowerShell and use the esptool that PlatformIO installs on the first
`pio run`. Download the files:

```powershell
$base = "https://raw.githubusercontent.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792/4a33ac04974dae81318609f7c5449a82e291a239/factory_firmware/Epaper-5.79(E)%20Inch"
$dir  = "$env:TEMP\crowpanel-factory"
New-Item -ItemType Directory -Force $dir | Out-Null
foreach ($f in "main.ino.bootloader.bin", "main.ino.partitions.bin", "boot_app0.bin", "main.ino.bin") {
    Invoke-WebRequest -UseBasicParsing "$base/$f" -OutFile "$dir\$f"
}
```

Then, in the same window, erase and flash the board. Replace `COM4` with your port
(`pio device list`):

```powershell
$port = "COM4"
$py   = "$HOME\.platformio\penv\Scripts\python.exe"
$esp  = "$HOME\.platformio\packages\tool-esptoolpy\esptool.py"
& $py $esp --chip esp32s3 --port $port erase_flash
& $py $esp --chip esp32s3 --port $port --baud 921600 write_flash `
    0x0     "$dir\main.ino.bootloader.bin" `
    0x8000  "$dir\main.ino.partitions.bin" `
    0xe000  "$dir\boot_app0.bin" `
    0x10000 "$dir\main.ino.bin"
```

If the board does not connect, hold BOOT, tap RST, release BOOT and retry. To return to
WeatherStation, run `pio run -t upload`.

## Credits

- Weather and geocoding data by [Open-Meteo.com](https://open-meteo.com/), licensed under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The firmware rounds and summarises it.
- The bitmap fonts are derived from
  [Liberation Sans](https://github.com/liberationfonts/liberation-fonts), licensed under the SIL Open
  Font License 1.1, see [fonts-LICENSE.txt](lib/ui/src/ui/fonts-LICENSE.txt).

## License

Copyright 2026 Christopher Schank. Licensed under the [Apache License 2.0](LICENSE), except for
the third-party parts listed under [Credits](#credits).

The firmware links [GxEPD2](https://github.com/ZinggJM/GxEPD2), which is licensed under the GPL
3.0. The compiled binaries, including those in the releases, are therefore covered by the GPL 3.0
as a whole.
