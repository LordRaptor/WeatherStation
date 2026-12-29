# Battery and battery monitor

Notes for adding a battery and measuring its charge. **No battery or divider has been connected yet.**
The EREMIT 606090 (4000 mAh) is ordered.
The firmware supports the divider, but has only been tested with simulated voltages.

Facts marked (S) come from [Elecrow's V1.3 schematic and board files][elecrow]. Other board
revisions may differ, so check with a multimeter. Values marked (R) are rules of thumb.

## What the board does

- The battery socket takes a 2-pin plug with 1.0 mm pitch (JST SH, "SH1.0"). + and - are printed
  next to it (S).
- USB charges the battery through a 4054 charger with a 2 kΩ resistor, which gives about 500 mA (S).
- A step-down converter makes 3.3 V from the battery (S). Its output drops when the battery gets
  close to 3.3 V, so treat about 3.4 V as empty (R).
- The battery voltage is not connected to the ESP32 or to the pin header (S). Test pad P5 carries it,
  but it cannot be reached with the plastic shell on. The divider therefore goes on the battery cable.

## Choosing a battery

| | Look for |
|---|---|
| Type | Single LiPo cell, 3.7 V nominal, **4.2 V** full. Not 4.35 V "LiHV", not LiFePO4, not two cells in series |
| Protection | Built-in protection circuit against deep discharge, overcharge and short circuits |
| Capacity | 2000 mAh is the assumption behind the two-month target. At least 1000 mAh, so that 500 mA is a gentle charge (R) |
| Charge current | The data sheet must allow at least 500 mA |
| Discharge current | At least 1 A, for the peaks of the Wi-Fi (R) |
| Plug | JST PH (2.0 mm) is common and easy to adapt, see below |
| Size | Measure the space in or behind the case first. Leave some room, as LiPo cells can swell |

**Ordered: the EREMIT 606090 with 4000 mAh.** Two candidates met these points according to their data
sheets. Both have a protection circuit and a
JST PH plug, are charged to 4.2 V and allow 2 A for charging and for the output.

| | [EREMIT 606090][eremit-4000] | [EREMIT 654060][eremit-2000] |
|---|---|---|
| Capacity | 4000 mAh | 2000 mAh |
| Size | up to 92 x 60 x 6.2 mm | 62.1 x 40 x 6.4 mm |
| Runtime at 1.1 mA on average | about 4 months | about 2 months |
| Full charge at 500 mA (R) | 8 to 10 hours | 4 to 5 hours |
| Layout, see [Enclosure](#enclosure) | A | B |

EREMIT ships to private customers in Germany only; others can give a German delivery address.
Alternatives with a protection circuit and a PH plug are the PKCELL LP803860 (2000 mAh) and LP785060
(2500 mAh) from TinyTronics, which lists Luxembourg. Neither was in stock in December 2026.

## Connectors

Do not solder to the cell. Build an adapter instead, which also holds the divider. The
[PCB](#pcb) below does both:

1. A socket that fits the plug of the battery, for example JST PH 2.0 mm.
2. An SH1.0 2-pin plug with wires already attached. The contacts are too small to crimp comfortably.
3. Check the pitch: 1.25 mm plugs look similar to SH1.0 and do not fit.

**Polarity is not standardised**, neither for PH nor for SH1.0, and wire colours can be wrong.
[One owner][forum-battery] got SH1.0 plugs wired the wrong way round. Reversed polarity can destroy
the board.

## Voltage divider

![Schematic of the divider](images/battery-divider.svg)

| Part | Value | Notes |
|---|---|---|
| R1, R2 | 470 kΩ | Equal values from 330 kΩ to 1 MΩ work. Pick two that measure about the same |
| C1 | 100 nF ceramic | 10 nF to 1 µF works. Not electrolytic: its leakage can be as large as the divider current |

- The divider halves the voltage: 4.2 V becomes 2.1 V, well within the range of the ADC.
- It draws 4.2 V / 940 kΩ = 4.5 µA, about 7 mAh in two months.
- C1 supplies the short current pulse the ADC takes for a sample. The voltage settles within about
  0.1 s, and the divider stays connected during sleep.
- Only one wire goes to the header, to **IO8**. The ground is shared through the battery socket.
- IO8 and IO9 are the best free pins. Both belong to ADC1, which works while Wi-Fi is on. IO3 does
  too, but the chip reads it at startup. The other free pins are on ADC2, which Wi-Fi uses.

### PCB

The KiCad project is in [`kicad/Battery Voltage Divider`](../kicad/Battery%20Voltage%20Divider). The board
is 31 x 23 mm and has not been made yet.

| Connection | For |
|---|---|
| J1, JST PH 2.0 mm | Battery. **Pin 1 is -, pin 2 is +** |
| `BAT+`, `BAT-` next to J1 | The same as J1, for a battery with another plug |
| `BAT+`, `BAT-` on the other side | Wires of the SH1.0 plug to the CrowPanel |
| `SENSE` | Wire to IO8 |

Before ordering it:

- Measure the polarity at the plug of the battery and compare it with J1.
- Hold the PH socket against a 1:1 print. J1 is drawn for an angled socket (`S2B-PH-K`); a straight one
  needs the footprint `B2B-PH-K`.

Use a plastic screw, or one with a small head and no metal washer, in the mounting hole. The + track
runs close to it, and the back is connected to -.

### Assembly and checks

Work without battery and USB connected.

1. Solder R1 from + to the middle point, R2 and C1 from the middle point to -, and a wire from the
   middle point for IO8. Insulate everything, as a short circuit of a LiPo is a fire hazard.
2. Without a battery, measure the resistance between + and -. It should be about 940 kΩ and never
   close to 0.
3. Connect the battery to the adapter, **but not to the board**. Check that + and - at the SH1.0 plug
   match the marks on the board, and that the IO8 wire carries half the battery voltage. A
   multimeter with 10 MΩ input shows about 2% less. If it carries the full voltage, do not connect
   it.
4. Unplug the battery, connect the IO8 wire and the SH1.0 plug to the board, then the battery.

## Enclosure

A 3D printed enclosure for the wall is planned. It holds the board, the divider and, behind the board,
the battery. USB-C, the SD card and the buttons stay accessible.

- Elecrow's repository has a 3D model of the board: `3D file/CrowPanel ESP32 5.79” E-paper HMI Display.stp`.
- **Keep the battery away from the antenna**, as its foil blocks Wi-Fi. The antenna is on the long edge
  with the USB-C and battery sockets, about 79 to 97 mm from the short edge with the rotary switch (S).
  Leave at least 15 mm free around it (R), also of wires and the divider.
- Leave about 1 mm around the battery and in front of it for swelling (R). Nothing sharp, no screws
  or solder joints may press on it. Hold it with a frame or thin foam tape, not by clamping.
- Leave openings for USB-C, the SD card, Menu, Exit and the rotary switch. The two small buttons on the
  opposite long edge are only Boot and Reset (S).
- Keep the plugs reachable, so the battery can be disconnected and the divider measured for the
  calibration. Relieve the wires of the SH1.0 plug, which is fragile.

### Two layouts

**Layout A is planned**, as it fits the ordered battery. The board is 168 x 57 mm (S), drawn from its component side, with positions
from the board files.

![Battery positions](images/battery-layouts.svg)

| | A: 4000 mAh, shifted up | B: 2000 mAh, within the outline |
|---|---|---|
| Battery | EREMIT 606090 | EREMIT 654060 |
| Height | About 26 mm more than the board | Nothing extra |
| Distance to the antenna | About 15 mm | About 15 mm |
| Pin header | **Behind the battery.** Needs a flat connection to IO8, such as a soldered wire, or more depth | Free |
| Runtime | More reserve while the consumption is unknown | Meets the target if the estimate holds |

### Test the position first

A piece of cardboard wrapped in aluminium foil can stand in for the battery:

1. Press the rotary switch, then Menu, and note the signal in dBm. Repeat this three or four times, as
   the value fluctuates.
2. Cut the cardboard to the size of the battery and tape it to the back of the plastic shell in the
   planned position. Keep the foil away from the pin header and all other contacts.
3. Measure again in the same way, ideally at the final place on the wall, which can also weaken the
   signal.

A loss of up to about 3 dB is fine (R). For comparison, try it right behind the antenna.

## From voltage to charge

Typical values for a LiPo cell at rest (R). They vary with the cell and the temperature.

| Voltage | 4.20 | 4.00 | 3.87 | 3.79 | 3.74 | 3.68 | 3.45 |
|---|---|---|---|---|---|---|---|
| Charge | 100% | 80% | 60% | 40% | 20% | 10% | 5% |

Between 60% and 20% the voltage changes by only 0.13 V, so 20 mV can mean 5 to 10 percentage points.
Steps of 10% are therefore enough.

Two 5% resistors can shift the result by up to about 0.2 V. That error is a constant factor, so one
comparison with a multimeter removes it.

## Firmware

Off by default. Switch it on in `config.json` once the divider is connected:

```json
"battery": { "monitor": true, "calibration": 1.0 }
```

- The voltage is measured at every update before Wi-Fi starts, as its current pulls the voltage down.
- The status screen shows for example "About 70%, 3.92 V", or "No voltage on IO8" if the divider does not
  seem to be connected. In that case there are no warnings and updates go on.
- Below 3.7 V the weather views show a battery symbol, until 3.76 V is reached again.
- Below 3.4 V updates stop and a message asks for charging, until 3.6 V is reached again. The board
  still wakes at the planned times to check, but without Wi-Fi. Protection circuits often cut off only
  at about 2.4 V, which is hard on the cell.
- While USB charges the battery, the voltage and so the percentage read too high.

**Calibration:** with `calibration` at 1.0 and without USB, press the rotary switch, open the status
screen and measure the battery with a multimeter. Enter multimeter / status screen, for example
3.95 / 3.87 = 1.021.

## Next steps

Open as of 29 December 2026:

- [x] Measure the sleep current through the pin header with a lab supply: 0.69 mA, see [below](#sleep-current).
- [ ] Battery: measure the polarity at its plug and compare it with J1.
- [ ] Connectors: check that the PH sockets fit J1 and are angled, and that the SH1.0 plugs have 2 pins.
      The shop does not state either. According to it, the plugs have 10 cm wires (AWG28), so the PCB
      must sit close to the battery socket of the board.
- [ ] PCB: run DRC again, as the logo was added after the last known run, then order it.
- [ ] Test the Wi-Fi signal with a foil-covered cardboard of 92 x 60 mm, see
      [Test the position first](#test-the-position-first).
- [ ] Build the divider and go through [Assembly and checks](#assembly-and-checks).
- [ ] Set `battery.monitor` in `config.json` and calibrate, see [Firmware](#firmware).
- [ ] Repeat the sleep current measurement at the battery, and do the [other checks](#other-checks-with-a-battery).
- [ ] Design the enclosure for layout A.

## Sleep current

This decides the battery life. Measured on 29 December 2026 with a lab supply and a multimeter on the
pin header, with USB and battery unplugged:

| Supply | Sleep current |
|---|---|
| 3.3 V | **692 µA** |
| 3.2 V | 663 µA |

This is within the budget of about 0.8 mA for two months on 2000 mAh. It does not include the
losses of the converter, so the value at the battery is still to be measured. As the converter steps
the voltage down, it takes less current from the battery than it delivers, which offsets part of the
losses. Calculated for 3.7 V: about 0.7 mA at 90% efficiency, 0.8 mA at 80% and 0.9 mA at 70%.

Estimated battery life with 80% usable capacity and 0.1 mA on average for the updates (R). Beyond about
six months, self-discharge shortens it.

| Sleep current | 2000 mAh | 4000 mAh |
|---|---|---|
| 0.1 mA | 11 months | 22 months |
| 0.5 mA | 4 months | 7 months |
| **0.7 mA** (as measured) | almost 3 months | 5.5 months |
| 1 mA | 2 months | 4 months |
| 2 mA | 1 month | 2 months |

With 0.25 mA for the updates, as the design assumed, 0.7 mA gives about 2.3 and 4.6 months.

### Where it may go

Part of it is probably a leak to the unpowered USB side. The level shifter of the serial lines (Q7, Q8)
has 5.6 kΩ pull-ups on both sides (S), so current can flow from 3.3 V through R32/R33, the transistors'
body diodes and R34/R35 to the USB supply rail. Calculated, not measured: 0.2 to 0.5 mA, and about 1.8 V on that rail.
This would also happen on battery.

Not tried yet: taking out the SD card during sleep. If the current drops, the card is still partly powered.

### Measuring it

The updates need several hundred mA for a moment, too much for the mA range of many multimeters. In a
test without the bridge, the board did not start and drew a steady 28 mA. A wire in parallel with the
meter therefore bridges it and is only removed once the board sleeps:

```
Supply + ──┬──[ multimeter, mA ]──┬── board +
           └──── bridge/switch ───┘
Supply - ──────────────────────────── board -
```

**Unplug USB and leave it unplugged.** Never connect a meter in a current range directly across + and -.

| Supply | Connect to | Setting |
|---|---|---|
| Lab supply, no SH1.0 plug needed | `3V3` and `GND` of the pin header, **battery unplugged** | **3.2 V, never above 3.6 V**, limit 1 A |
| Lab supply or battery | SH1.0 plug | 3.9 V, limit 1 A |

The pin header connects directly to the 3.3 V rail (S) and bypasses the voltage converter. Current can
flow backwards through the converter to the battery socket, where it would feed a connected battery
without a charge controller. 3.2 V stays below the 3.32 V the converter regulates to (S), so the two do
not work against each other.

Nothing protects these pins against a wrong voltage or polarity. Check the pins first with USB plugged
in: a meter should show about +3.3 V between them. Then unplug USB, set and check the voltage of the
supply, and connect with the output off.

1. Close the bridge and switch on. The board updates and goes to sleep. Wait about a minute.
2. Open the bridge and read the current in the mA range. Do not press any button.
3. Only below about 0.3 mA: close the bridge, switch to the µA range and open it again. At higher
   currents the meter drops too much voltage there. If the screen refreshes, the board has restarted.
4. Close the bridge before the next update, 5 to 8 minutes past the hour, and before disconnecting.

Above 1 mA, look for the cause.

### Over USB

A USB power meter cannot show the sleep current, because USB also powers the serial chip (CH340) and
the charger (S). Without a battery it showed:

| State | Current at 5 V |
|---|---|
| Asleep | about 6.7 mA |
| Average over 48 hours, including updates | about 6.1 mA (292 mAh) |
| Awake, updating | 50 to 90 mA |
| RESET held | about 49 mA |

The 0.69 mA from the pin header correspond to only about 0.5 mA of this. Holding RESET does not help to
find the rest: it draws more than sleep, probably because the pins that the firmware holds during sleep
are released.

## Other checks with a battery

- **Voltage on the USB side** while on battery. With the shell on, plug a USB-A to USB-C cable into
  the board only and measure between the two outer contacts of the free USB-A plug, without shorting
  them. It should be close to 0 V. [One owner][forum-charging] measured about 2 V, which fits the leak
  [described above](#where-it-may-go).
- **Charging** with the charger you want to use. The same owner found that a USB-C PD charger did not
  charge if the battery was connected first; a USB-A to USB-C cable worked.

## Alternative: fuel gauge module

A MAX17048 module (for example [from Adafruit][adafruit]) reports voltage and charge over I2C. It
also works from the voltage alone, so for a board that rests between updates it offers little more
than the divider. It needs four wires (3.3 V, GND, SDA, SCL) and the battery. The chip draws about
3 to 4 µA in hibernate ([data sheet][max17048]). Disable the power LED of the module, on Adafruit's by
cutting a jumper, because it would drain the battery.

[elecrow]: https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792
[forum-battery]: https://forum.elecrow.com/discussion/1063/dis08792e-crowpanel-esp32-5-79-e-paper-hmi-display-powering-with-an-external-battery
[forum-charging]: https://forum.elecrow.com/discussion/27970/crowpanel-esp32-5-79inch-e-paper-display-usb-c-charging-and-usb-serial-not-working-when-battery
[eremit-4000]: https://www.eremit.de/p/eremit-3-7v-4-000mah-high-cap
[eremit-2000]: https://www.eremit.de/p/eremit-3-7v-2000mah-lipo-akku-654060
[adafruit]: https://learn.adafruit.com/adafruit-max17048-lipoly-liion-fuel-gauge-and-battery-monitor
[max17048]: https://www.mouser.com/datasheet/2/609/MAX17048_MAX17049-3126952.pdf
