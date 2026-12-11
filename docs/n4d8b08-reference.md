# N4D8B08 reference for this machine

Machine-specific notes for the N4D8B08 I/O module. The manufacturer's facts are in the JRES component note `Knowledge/Components/N4D8B08-rs485-io-module.md` (datasheet `Knowledge/Datasheets/N4D8B08-datasheet.pdf`). The bus wiring and setup are in [rs485-device-setup.md](rs485-device-setup.md).

## How this machine uses it

| Item | Value | Source in firmware |
|---|---|---|
| Slave ID | 2 (DIP A1 on, others off) | `main/device/profile.c`, `.io.slave` |
| Outputs | Shredder = bit 0, grinder = bit 1, door forward = bit 2, door reverse = bit 3 | `main/modbus/modbus_task.c` |
| Output write | Function `0x06` on registers `0x0001` (shredder), `0x0002` (grinder), `0x0003` (door forward), and `0x0004` (door reverse). Data `0x0100` open, `0x0200` close. Three attempts per channel. Rewritten about every 500 ms and on every change. Function `0x0F` is not sent. Forward and reverse are never both on. A direction change waits `door_dead_time_ms` with both off. The default 500 ms is a placeholder, marked TBD, and is not measured. | `profile.c`, `modbus_task.c`, `output_write.c` |
| Inputs | Function `0x03`, registers `0x0081` (green) and `0x0082` (red), `0x0001` = pressed | `profile.c`, `modbus_task.c` |
| Input-to-output relationship | At boot, before any channel write: function `0x06` register `0x0000` data `0x0800` (close all, three attempts), then function `0x06` register `0x00FD` data `0x0000` (unlink, three attempts), then function `0x03` read-back. Faults if the read-back is not `0x0000`. On a later I/O-link recovery: unlink and read-back only. `0x00FE` is never written. | `profile.c`, `modbus_task.c`, `boot_link.c` |

## Firmware against the datasheet

The output command now follows the datasheet. Relay contact state is still a bench check. The other rows are checks, not conflicts.

| Topic | Datasheet | Firmware | Status |
|---|---|---|---|
| Output write | `0x06` or `0x10` on channel registers `0x0001` to `0x0008`, command in the data field. Function `0x0F` is not documented. | Sends `0x06` with `0x0100` or `0x0200` on `0x0001` to `0x0004`. | **Matches the datasheet command. Unverified on the bench.** Relay state and I/O link OK still need a flash. Channel 4 is door reverse. The firmware interlock never energizes forward and reverse together. |
| Output meaning | `0x0000` = relay close, `0x0001` = relay open. | Bit 1 = on (energize). | **Unverified.** Measure which contact state each bit produces. |
| Inputs | `0x0001` = on, NPN. | Same. | Matches. |
| Relationship `0x00FD` | Default `0x0001` self-locking. A factory reset restores it. | Boot writes `0x0000` after close-all, then reads it back. Link recovery writes `0x0000` again and reads it back. Faults if the read-back is not `0x0000` and sends no channel write until it is. A failed read sends no channel write. Never writes `0x00FE`. | **Decision reversed 2026-12-10.** The piaya firmware does this and works on its bench, so the relationship is `0x0000` before any button is wired. Read-back on this machine is still unmeasured. |
| Loss of comms | Not documented. | Faults and stops writing. | **Gap.** Outputs may hold their last state. Confirm on the bench. |

## Safety notes

- The hardwired emergency stop, motor power, and overloads stay off this module. The module's outputs only drive contactor and door-controller inputs (see `controller-wiring.md`).
- Because the module's behaviour without polling is not documented, do not rely on it to drop a motor when the ESP32 stops. The hardwired circuit must handle that case.
- A factory reset of the module would bring back self-locking. A button press could then operate a relay with no host command. At boot the firmware closes every channel, writes `0x00FD = 0x0000`, and reads it back. It writes that unlink again when the I/O link returns. A read-back other than `0x0000` faults, turns the outputs off, and sends no channel write. A failed read sends no channel write either. A failed close-all or unlink is an I/O link fault and is not treated as confirmed. The firmware never writes `0x00FE`. If the read-back stays wrong, set `0x00FD` by hand, then power-cycle the module or reconnect. The reason for writing `0x00FD` is that the piaya firmware does this and works on its bench, and the relationship must be `0x0000` before any button is wired.
- That read is a guard, not the safety function. The hardwired emergency stop and the motor overloads are unchanged.

## Bench checks

Run these with the contactor and motor disconnected, and with one master on the bus.

1. Command shredder on, then off, through Manual on the panel. Measure the output terminals with a meter. Record the contact state for each command.
2. Confirm the module accepts the `0x06` write. Check the System screen I/O link reads OK, and measure the relay for open and close. Both are still unmeasured.
3. Stop the ESP32 with a channel on. Note whether the relay drops and after how long.
4. Power up and read the boot log. Close-all and unlink should succeed, and the System screen Relay mode should be `0x0000`. Record the read-back. This boot write is still unmeasured on this machine.

Record the results in the commissioning notes, marked as measured.

## Bench results

Measured 2026-12-08 with the read-only probe build (`CONFIG_BUS_PROBE=y`) on COM10, through the HW-097 converter.

| Frame | Reply | CRC | Result |
|---|---|---|---|
| Scale, slave 1: `01 03 00 00 00 02 C4 0B` | `01 03 04 00 04 00 00 BB F2` | valid | OK, low word 4 g |
| N4D8B08, slave 2: `02 03 00 FD 00 01 15 C9` | `02 03 02 00 01 3D 84` | valid | `0x00FD` = `0x0001`, self-locking |

- The module answers, so the I/O timeout in the normal build is not a wiring fault on the bus.
- `0x00FD` was `0x0001` (self-locking) on that probe. The normal firmware now writes `0x0000` at boot and reads it back. That boot write has not been measured on this bench. If the read-back is still not `0x0000`, the manual frame remains `02 06 00 FD 00 00 18 09`, then read `02 03 00 FD 00 01 15 C9` and expect `02 03 02 00 00 FC 44`.
- The probe build replaces the Modbus task while it runs. It never writes a coil or register. Reflash the normal build to restore the controller.
- Output relays were not tested. Outputs remain unverified.
