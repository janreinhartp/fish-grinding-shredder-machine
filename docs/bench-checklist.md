# Bench and commissioning checklist

Firmware: `lvgl-panel` merged to `main` on 2026-12-06 (scale low word first, Max discharge fault, `0x00FD` check).
Fill in the **Measured** column on the bench. Mark anything not measured as "not run". Never copy a value from a datasheet into this column.

Bench setup for sections 1 to 3: contactors and motors **disconnected**, one Modbus master on the bus, the hardwired e-stop wired.

## Bus probe (read-only)

Use this when check 1.2 stays Lost and the scale still answers. `CONFIG_BUS_PROBE` is off by default. `idf.py -B build/idf build` is the normal firmware: the Modbus task runs, and the probe does not.

With the probe on, the Modbus task is not started. The probe is the only master. Every 2 seconds it sends two function `0x03` reads on UART 1 (GPIO 15 TX, GPIO 16 RX, GPIO 17 direction) and waits 200 ms. It never sends function `0x05`, `0x06`, `0x0F`, or `0x10`.

| Slave | Frame |
|---|---|
| Scale, slave 1 | `01 03 00 00 00 02 C4 0B` |
| N4D8B08, slave 2 | `02 03 00 FD 00 01 15 C9` |

The send uses the normal transmit path: the bytes go out, the receiver buffer is flushed, then the 200 ms window starts. The console tag is `probe`. `t` is milliseconds since boot.

```text
send t=<ms> tx=01 03 00 00 00 02 C4 0B
rx t=<ms> n=<count> crc=<valid|invalid|none> result=<OK|TIMEOUT|CRC_BAD|SHORT>
rx bytes=<hex>
```

`TIMEOUT` is zero bytes. `SHORT` is 1 to 4 bytes. `CRC_BAD` is 5 or more bytes and the Modbus CRC does not match. `OK` is 5 or more bytes and the CRC matches. The CRC covers every byte in the window. A second line `rx bytes +16` (then `+32`, and so on) continues a capture longer than 16 bytes. `write=fail` means the UART did not take the frame, so there is no `rx` line.

Build the probe from an ESP-IDF 6.1 shell at the repository root. Its sdkconfig is separate, so the normal image stays off. Flash only after the owner approves.

```powershell
idf.py -B build/probe "-DSDKCONFIG=build/probe/sdkconfig" "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults" set-target esp32s3
```

In `build/probe/sdkconfig`, replace `# CONFIG_BUS_PROBE is not set` with `CONFIG_BUS_PROBE=y`. Then:

```powershell
idf.py -B build/probe "-DSDKCONFIG=build/probe/sdkconfig" build
idf.py -B build/probe "-DSDKCONFIG=build/probe/sdkconfig" -p COMx monitor
```

Quote the `-D` arguments. PowerShell otherwise splits `sdkconfig.defaults` at the dot.

Scale `result=OK` and N4D8B08 `result=TIMEOUT` means slave 2 sent nothing in the window. N4D8B08 `result=OK` means slave 2 answered the read; compare the logged bytes with a stored value of 0, which replies `02 03 02 00 00 FC 44`.

## 1. N4D8B08 I/O module (slave 2)

| # | Check | How | Pass when | Measured | Date |
|---|---|---|---|---|---|
| 1.1 | Relationship register | Power up; System screen `Relay mode` | Reads `0x0000` after the boot unlink. If not, the panel shows `I/O relay mode`. Manual set (`docs/rs485-device-setup.md`) is the fallback, then power-cycle or reconnect | | |
| 1.2 | `0x06` write accepted | System screen `I/O link` after boot, then Manual on and off for one channel. Meter the relay | `I/O link` reads `OK`, and the relay contact for open and close is recorded in 1.3 | | |
| 1.3 | Contact state per command | Manual: shredder on, then off. Meter on the output terminals. Repeat for grinder and door | Record NO/NC behaviour for "on" and "off" for each channel | | |
| 1.4 | Relays on comms loss | Turn one channel on in Manual, then hold the ESP32 in reset (or unplug RS485). Time it | Record: relay drops after ___ s, or holds | | |
| 1.5 | Power-up output state | Power-cycle the module alone with a meter on one output | Record the state | | |
| 1.6 | Green and red inputs | Press each on the dashboard | Green starts only when ready; red stops; neither switches a relay by itself | | |
| 1.7 | Boot close-all and unlink | Power up and watch the `modbus` log, then the System screen `I/O link` | Log shows `close-all ok` and `unlink ok`, and `I/O link` reads `OK`. Still unmeasured until the owner flashes | | |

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
| 3.3 | Relay-mode fault | Power-cycle. If the boot read-back stays at a value other than `0x0000` | Fault `I/O relay mode`, Start blocked; clears only after a later read-back of `0x0000` with a healthy link | | |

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

### Results log

- 2026-12-10: Scale (slave 1) and N4D8B08 (slave 2, DIP A1 only) answer on the ESP32 bus after the A-wire fix. Boot log: `close-all ok`, `unlink ok`, `relationship read-back 0x0000`. No control faults at boot. Sections 1 to 3 partly done; motors and actuators are not yet wired (section 4 pending).
- Backlog (not a bench item): the panel navigation is hard to use, the text is small, and the screens look like a prototype. Plan a UI pass before handover.
- N4D8B08 silence: the cause was the loose A wire (yellow), not a module reset. Fixed 2026-12-10. The boot unlink still restores `0x0000` after any future reset. A 60 s watch showed no link faults.
