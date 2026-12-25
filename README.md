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
