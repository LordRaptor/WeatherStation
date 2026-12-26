# CrowPanel 5.79" hardware notes

Taken from Elecrow's STEP model and V1.3 board files, not measured on a real unit. Other
board revisions may differ, so check key sizes with calipers before making an enclosure.
Pin assignments are in [`include/pins.h`](../include/pins.h).

## Battery terminal

| | |
| --- | --- |
| Battery | One 3.7 V Li-ion/LiPo cell (4.2 V full). **Never connect 5 V.** |
| Connector | SH1.0, 2-pin; +/- marked on the board |
| Charging | From USB-C, about 500 mA (4054-type charger, 2 kΩ PROG resistor) |
| Regulator | RY3420 buck, 2.5-5.5 V input, about 3.3 V output |
| Usable range | About 3.4-4.2 V; below that the 3.3 V rail sags with the battery |

- Use a cell with built-in protection, ideally 1000 mAh or more. The schematic shows no
  low-voltage cutoff or reverse-polarity protection.
- Check polarity with a multimeter; SH1.0 battery leads are not wired consistently.
- The battery is not wired to any ESP32 pin. Firmware can only read its level through an added
  voltage divider, see [Battery and battery monitor](battery.md).
- The "2.2-3.7 V" in Elecrow's specs is listed as the display voltage, not the battery range.
- No published deep-sleep current found.

## Dimensions (mm)

| Part | Size |
| --- | --- |
| Complete unit with housing | 168.2 x 57.2 x 9.1 |
| Including rotary switch and rear buttons | 170.6 x 57.2 x 9.6 |
| Bare PCB | 167.9 x 56.9 x 1.6, corner radius about 2 |
| Visible display area | 139.0 x 47.74 (position in the frame not confirmed) |
| Corner mounting holes (4) | 3.2 diameter, 159.5 x 48.5 apart |
| Middle mounting holes (2) | 3.2 diameter, 100 apart, on the horizontal centreline |

The model has M2.5 standoffs at all six holes.

### Openings

Seen from the front with USB-C at the bottom, measured from the centre of the unit.

| Part | Position |
| --- | --- |
| USB-C | bottom edge, 36 left |
| Battery connector | bottom edge, 52 left |
| microSD | bottom edge, 38 right |
| Rotary switch | right edge, centred; sticks out 2.4 |
| MENU / EXIT | right edge, 12.6 above / below centre |
| BOOT / RESET | rear, near the top, 40.5 / 54.2 left |
| GPIO header (2x10, 2.54 pitch) | rear, near the top, centred |

Keep metal and the battery away from the ESP32 antenna.

## Sources

- [STEP model](https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792/tree/master/3D%20file)
- [Schematics and PCB files](https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792/tree/master/Eagle_SCH%26PCB/CrowPanel-ESP32-Display-5.79E-Inch) (Eagle; V1.0 also as PDF)
- [Elecrow wiki](https://www.elecrow.com/wiki/CrowPanel_ESP32_E-paper_5.79-inch_HMI_Display.html)
- [RY3420 regulator](https://www.lcsc.com/product-detail/C370754.html)
- [TP4054 charger datasheet](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/6128/TP4054-5272.pdf) (same family; exact part not named)
- [Community enclosure and stand](https://www.elecrow.com/sharepj/portrait-desktop-enclosure-stand-for-crowpanel-579-esp32-1539.html) (non-commercial licence, no mention of battery space)
