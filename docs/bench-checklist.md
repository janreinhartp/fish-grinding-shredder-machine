# Bench and commissioning checklist

Firmware: `lvgl-panel` merged to `main` on 2026-12-06 (scale low word first, Max discharge fault, `0x00FD` check).
Fill in the **Measured** column on the bench. Mark anything not measured as "not run". Never copy a value from a datasheet into this column.

Bench setup for sections 1 to 3: contactors and motors **disconnected**, one Modbus master on the bus, the hardwired e-stop wired.

## 1. N4D8B08 I/O module (slave 2)

| # | Check | How | Pass when | Measured | Date |
|---|---|---|---|---|---|
| 1.1 | Relationship register | Power up; System screen `Relay mode` | Reads `0x0000`. If not, the panel shows `I/O relay mode`; set it by hand (`docs/rs485-device-setup.md`), power-cycle | | |
| 1.2 | `0x0F` write accepted | System screen `I/O link` after boot | `OK`. If `Lost` with good wiring: the module rejects `0x0F` (a firmware task moves to `0x06`/`0x10`) | | |
| 1.3 | Contact state per command | Manual: shredder on, then off. Meter on the output terminals. Repeat for grinder and door | Record NO/NC behaviour for "on" and "off" for each channel | | |
| 1.4 | Relays on comms loss | Turn one channel on in Manual, then hold the ESP32 in reset (or unplug RS485). Time it | Record: relay drops after ___ s, or holds | | |
| 1.5 | Power-up output state | Power-cycle the module alone with a meter on one output | Record the state | | |
| 1.6 | Green and red inputs | Press each on the dashboard | Green starts only when ready; red stops; neither switches a relay by itself | | |

If 1.4 shows the relays **hold**, the hardwired circuit must drop the motors when the controller stops. Record how it does.

## 2. QLST scale (slave 1)

| # | Check | How | Pass when | Measured | Date |
|---|---|---|---|---|---|
| 2.1 | Calibration | Per `docs/rs485-device-setup.md`, cable dressed in its final position | OLED reads the known weight | | |
| 2.2 | Word order | Known weight (e.g. 1.234 kg or larger) on the pan; compare OLED with panel kg | Panel = OLED. A huge number means the word order is wrong | | |
| 2.3 | Auto-zero | Read registers 1007 (zero stabilisation time) and 1008 (auto-zero range) | Range is below the reset threshold, so an empty bin with residue is not re-zeroed; record both values | | |
| 2.4 | Stability | Load to target; watch the panel's stable indicator | Becomes stable within the Stable setting | | |

## 3. Faults

| # | Check | How | Pass when | Measured | Date |
|---|---|---|---|---|---|
| 3.1 | I/O link fault | Unplug the I/O module's RS485 during idle | Fault `I/O link`, outputs off; Clear fault grey until reconnected | | |
| 3.2 | Discharge timeout | Run a cycle with weight left on the pan (simulated stuck bin) | Fault `Discharge timeout` after Max discharge; all outputs off; door closes | | |
| 3.3 | Relay-mode fault | Set `0x00FD` to `0x0001` by hand, power-cycle | Fault `I/O relay mode`, Start blocked; clears only after setting `0x0000` and reconnecting | | |

## 4. Live run (motors connected, after 1 to 3 pass)

| # | Check | Pass when | Measured | Date |
|---|---|---|---|---|
| 4.1 | E-stop | Hardwired e-stop drops both motors with the firmware running | | |
| 4.2 | Motor direction and overloads | Correct rotation; overload trips set | | |
| 4.3 | Door timing | Door fully opens in `Door open` and closes in `Door close` | | |
| 4.4 | Max discharge tuning | Normal batch empties well inside Max discharge; record a real discharge time and the value set | | |
| 4.5 | Run-on timers | Shredder and grinder clear the chamber before stopping | | |
| 4.6 | Full fish batch | Weigh, start, grind, shred, discharge, rearm, three batches in a row | | |

## Results

Record the date, who ran it, firmware commit, and anything that failed. Update `docs/CHANGELOG.md` and the matching doc when a measured value changes a setting or pin.
