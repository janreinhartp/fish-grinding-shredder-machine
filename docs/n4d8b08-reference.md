# N4D8B08 reference for this machine

Machine-specific notes for the N4D8B08 I/O module. The manufacturer's facts are in the JRES component note `Knowledge/Components/N4D8B08-rs485-io-module.md` (datasheet `Knowledge/Datasheets/N4D8B08-datasheet.pdf`). The bus wiring and setup are in [rs485-device-setup.md](rs485-device-setup.md).

## How this machine uses it

| Item | Value | Source in firmware |
|---|---|---|
| Slave ID | 2 (DIP A1 on, others off) | `main/device/profile.c`, `.io.slave` |
| Outputs | Shredder = bit 0, grinder = bit 1, door open = bit 2 | `main/modbus/modbus_task.c` |
| Output write | Function `0x0F`, coil 0, count 3. Rewritten about every 500 ms and on every change. | `profile.c`, `modbus_task.c` |
| Inputs | Function `0x03`, registers `0x0081` (green) and `0x0082` (red), `0x0001` = pressed | `profile.c`, `modbus_task.c` |
| Input-to-output relationship | Read at boot and when the I/O link returns (function `0x03`, register `0x00FD`, count 1). Faults if not `0x0000`. Never written. | `profile.c`, `modbus_task.c` |

## Firmware against the datasheet

The first row is a conflict. The others are checks, not conflicts.

| Topic | Datasheet | Firmware | Status |
|---|---|---|---|
| Output write | Only `0x10` on registers `0x0001` to `0x0008`. Function `0x0F` is not documented. | Sends `0x0F` coils. | **Conflict. Unverified.** Bench test whether the module answers. If it does not, the I/O link faults and the relays are never driven. |
| Output meaning | `0x0000` = relay close, `0x0001` = relay open. | Bit 1 = on (energize). | **Unverified.** Measure which contact state each bit produces. |
| Inputs | `0x0001` = on, NPN. | Same. | Matches. |
| Relationship `0x00FD` | Default `0x0001` self-locking. A factory reset restores it. | Read at boot and on link recovery; faults if not 0x0000. Never written. | Read at boot and on link recovery; faults if not 0x0000 |
| Loss of comms | Not documented. | Faults and stops writing. | **Gap.** Outputs may hold their last state. Confirm on the bench. |

## Safety notes

- The hardwired emergency stop, motor power, and overloads stay off this module. The module's outputs only drive contactor and door-controller inputs (see `controller-wiring.md`).
- Because the module's behaviour without polling is not documented, do not rely on it to drop a motor when the ESP32 stops. The hardwired circuit must handle that case.
- A factory reset of the module would bring back self-locking. A button press could then operate a relay with no host command. The firmware reads `0x00FD` at boot and again when the I/O link returns, and faults if the value is not `0x0000`. It never writes `0x00FD` or `0x00FE`. Correct the module by hand, then power-cycle it or reconnect so the next read can clear the fault.
- That read is a guard, not the safety function. The hardwired emergency stop and the motor overloads are unchanged.

## Bench checks

Run these with the contactor and motor disconnected, and with one master on the bus.

1. Command shredder on, then off, through Manual on the panel. Measure the output terminals with a meter. Record the contact state for each command.
2. Confirm the module accepts the `0x0F` write. Check the System screen I/O link reads OK. If it reads Lost, the write was not accepted.
3. Stop the ESP32 with a channel on. Note whether the relay drops and after how long.
4. Read `0x00FD` after power-up. Record the value.

Record the results in the commissioning notes, marked as measured.

## Bench results

Measured 2026-12-08 with the read-only probe build (`CONFIG_BUS_PROBE=y`) on COM10, through the HW-097 converter.

| Frame | Reply | CRC | Result |
|---|---|---|---|
| Scale, slave 1: `01 03 00 00 00 02 C4 0B` | `01 03 04 00 04 00 00 BB F2` | valid | OK, low word 4 g |
| N4D8B08, slave 2: `02 03 00 FD 00 01 15 C9` | `02 03 02 00 01 3D 84` | valid | `0x00FD` = `0x0001`, self-locking |

- The module answers, so the I/O timeout in the normal build is not a wiring fault on the bus.
- `0x00FD` is `0x0001` (self-locking). The firmware should fault on this value and block Start. Correct it by hand before any relay is wired: write `02 06 00 FD 00 00 18 09`, then read back with `02 03 00 FD 00 01 15 C9` and expect `02 03 02 00 00 FC 44`. Power-cycle the module and read again. This write has not been done yet and needs owner approval.
- The probe build replaces the Modbus task while it runs. It never writes a coil or register. Reflash the normal build to restore the controller.
- Output relays were not tested. Outputs remain unverified.
