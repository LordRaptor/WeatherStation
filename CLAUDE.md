# WeatherStation

Arduino C++ firmware, PlatformIO env `crowpanel_579`. Target: Elecrow CrowPanel 5.79" e-paper (ESP32-S3-WROOM-1-N8R8, CH340 serial).

- Build `pio run`; flash `pio run -t upload`; serial 115200. No tests; verify = clean build, plus serial output on hardware.
- Pins: `include/pins.h` only. GPIO7 must be HIGH before display init (missing from vendor wiki).
- Display: GxEPD2 `GxEPD2_579_GDEY0579T93`, 792x272 B/W.
- Keep `qio_opi` (octal PSRAM). Platform 6.12.0 = Arduino core 2.0.17; vendor targets 2.0.x, so don't move to core 3.x casually.
- `FIRMWARE_VERSION`: injected into `src/` by `scripts/version.py` from env var, default `dev`. Never hardcode versions.
- Conventional Commits required: on push to `main`, CI runs semantic-release (`fix`/`feat`/`!` publish a GitHub release). Never tag or bump `package.json` manually.
- `package.json` is release tooling only; needs Node >=26.13.
- Renaming the env: also update `.releaserc.json` and `.github/workflows/ci.yml`.
- `No module named 'intelhex'`: run `package-postinstall.py` with PlatformIO's penv Python from inside `~/.platformio/packages/tool-esptoolpy`.
- Secrets: `include/secrets.h` (gitignored; CI builds without it).
