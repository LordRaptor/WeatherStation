# WeatherStation

Arduino firmware for the [Elecrow CrowPanel ESP32 5.79" E-Paper HMI](https://www.elecrow.com/wiki/CrowPanel_ESP32_E-paper_5.79-inch_HMI_Display.html)
(ESP32-S3-WROOM-1-N8R8, 792x272), built with PlatformIO.

## Development

```sh
pio run                # build
pio run -t upload      # flash over USB-C
pio device monitor     # serial output at 115200 baud
```

If the upload cannot connect, hold BOOT, tap RST, release BOOT and retry.
Pin assignments are in `include/pins.h`.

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

Flash offsets for the release files: `bootloader.bin` at `0x0`, `partitions.bin` at `0x8000`,
`firmware.bin` at `0x10000`.
