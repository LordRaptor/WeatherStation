# WeatherStation

Arduino C++ firmware, PlatformIO env `crowpanel_579`. Target: Elecrow CrowPanel 5.79" e-paper (ESP32-S3-WROOM-1-N8R8, CH340 serial).

- Build `pio run`; flash `pio run -t upload`; serial 115200. Verify = clean build, host tests, plus serial output on hardware.
- Host tests: `pio test -e native` (needs `g++` on PATH). UI tests write screens to `.pio/previews`; `scripts/preview_screens.py` converts them to PNG.
- Serial output only via `LOG()` (`src/debug_log.h`), silent unless `DEBUG=1`: `pio run -e crowpanel_579_debug -t upload`. Never log passwords.
- Layout: `lib/core` (config, time zone, schedule, Open-Meteo parsing, view models) and `lib/ui` (canvas, fonts, icons, screens) must stay free of Arduino/ESP headers. `src/` = device code; each wake is a fresh boot, handled in `setup()`, then deep sleep. State survives in RTC memory (`src/state.h`).
- Pins: `include/pins.h` only. GPIO7 must be HIGH before display init (missing from vendor wiki). GPIO42 HIGH powers the SD card.
- Display: GxEPD2 `GxEPD2_579_GDEY0579T93`, 792x272 B/W.
- Keep `qio_opi` (octal PSRAM). Platform 6.12.0 = Arduino core 2.0.17; vendor targets 2.0.x, so don't move to core 3.x casually.
- `FIRMWARE_VERSION`: injected into `src/` by `scripts/version.py` from the env var (releases) or `git describe` (local builds), `dev` without tags. Never hardcode versions.
- Conventional Commits required: on push to `main`, CI runs semantic-release (`fix`/`feat`/`!` publish a GitHub release). Never tag or bump `package.json` manually.
- `package.json` is release tooling only; needs Node >=26.13.
- Renaming the env: also update `.releaserc.json` and `.github/workflows/ci.yml`.
- `No module named 'intelhex'`: run `package-postinstall.py` with PlatformIO's penv Python from inside `~/.platformio/packages/tool-esptoolpy`.
- Open-Meteo reports hourly rain probability and weather code for the preceding hour; the parser shifts them. See `HourForecast` in `lib/core/src/core/types.h`.
- Generated, don't edit: `lib/ui/src/ui/fonts.{h,cpp}` (`scripts/generate_fonts.py`), `lib/ui/src/ui/logo.{h,cpp}` (`scripts/generate_logo.py`), `certs/x509_crt_bundle.bin` (`scripts/update_ca_bundle.py`).
- Settings and Wi-Fi credentials come from `/config.json` on the SD card (template: `config.example.json`). `local/config.json` holds real credentials: never read, print or commit it.
