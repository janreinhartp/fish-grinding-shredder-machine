# Task 04: Read-only bus probe build for N4D8B08 diagnosis

- **Project:** `Projects/fish-grinding-shredder-machine/`
- **Plan step:** bench diagnosis, after the DE pin change (GPIO 17, `use_de` true)
- **Implementer:** `fish-grinding-shredder-mach-grok`
- **Status:** planned, not started

## Goal
The I/O link reads Lost on the bench while the scale link works. Add a separate, read-only probe build that shows
whether the N4D8B08 answers on the same UART, without rewiring. The probe build must never write a coil or register.

## Context to read first
- `CLAUDE.md`, `AI/Rules/delegation.md` (implementer section) in `C:/JRES`
- `docs/n4d8b08-reference.md`, `docs/rs485-device-setup.md`, `docs/controller-wiring.md`
- `main/modbus/modbus_master.c` and `.h` (transact, CRC, status codes: `MODBUS_ERR_TIMEOUT` is status 1)
- `main/modbus/modbus_task.c` (the poll loop that the probe must replace)
- `main/device/board.c` (UART setup, RS485 half-duplex mode, `de_pin`)
- `main/device/profile.c` (UART pins 15/16, `de_pin` 17, `use_de` true)

## Files
- Create: `main/probe/bus_probe.c`, `main/probe/bus_probe.h`
- Modify: the top-level `main/` app entry only where needed to select the probe build (a Kconfig option or a
  `#if` guard, default off)
- Modify: `docs/bench-checklist.md` (how to build and read the probe output)
- Do not touch: the normal Modbus poll code, the output write function, the scale decode, NVS layout, HMI screens

## Required behaviour
1. The probe build is selected by a build option, off by default. The normal firmware is unchanged when it is off.
2. With the probe on, the normal Modbus task does not run, so the probe is the only master on the bus.
3. Every 2 seconds, the probe sends these two RTU frames through the same UART and direction pin as the normal build:
   - Scale, slave 1: `01 03 00 00 00 02 C4 0B`
   - N4D8B08, slave 2: `02 03 00 FD 00 01 15 C9`
4. After each send, it waits up to 200 ms and logs:
   - the send time, and the exact TX bytes in hex
   - every RX byte received in that window, in hex, with the byte count
   - the CRC result for any frame received (valid or invalid)
   - the result label: `OK`, `TIMEOUT`, `CRC_BAD`, or `SHORT`
5. It never sends a function `0x05`, `0x06`, `0x0F`, or `0x10` frame. Only read function `0x03` frames are allowed.
6. Logs go to the serial console only, through `ESP_LOGI` with a `probe` tag.

## Hardware facts (from the datasheets and the wiring doc only)
| Signal | Pin / address | Level / range | Source |
|---|---|---|---|
| UART TX | GPIO 15 | 3.3 V | `profile.c` |
| UART RX | GPIO 16 | 3.3 V (through the level shifter) | `controller-wiring.md` |
| Direction (DE and RE bridged) | GPIO 17 | 3.3 V | `profile.c`, `controller-wiring.md` |
| Scale slave | 1 | 9600 8N1 | `rs485-device-setup.md` |
| N4D8B08 slave | 2 | 9600 8N1 | `rs485-device-setup.md` |

## Verification
- Host tests: `ctest` must stay 9 of 9 passing, with the probe build off.
- `idf.py build` must succeed with the probe build off, and again with it on.
- Do not flash. The Claude lead flashes only after the owner approves.

## Done when
- Both builds compile and the host tests pass.
- The brief's behaviour is implemented, with a short note in `docs/bench-checklist.md`.
- The implementer reports the frames it sends, and the lead confirms they match the list above.

## Implementer report

- **Result:** done
- **Files changed:** `main/probe/bus_probe.c`, `main/probe/bus_probe.h`, `main/Kconfig.projbuild`, `main/CMakeLists.txt`, `main/main.c`, `docs/bench-checklist.md`. `main/CMakeLists.txt` and `main/Kconfig.projbuild` are the build option the brief allows; the new `.c` is not compiled unless it is listed. Normal Modbus poll, coil writes, scale decode, NVS, and HMI screens were not edited.
- **What was done:** `CONFIG_BUS_PROBE` defaults off. With it off, `app_main` still starts `modbus_task`. With it on, that task is not created and `bus_probe_task` is the only master. Every 2 seconds the probe sends the two frames below, in that order, on the normal UART write path (TX done, then RX flush), then logs every byte received in the next 200 ms. Tag is `probe`. A frame whose function is not `0x03`, including `0x05`, `0x06`, `0x0F`, and `0x10`, is refused and not sent. The linked probe image contains `bus_probe_task` and does not contain `modbus_task` or `modbus_write_coils` / `modbus_write_single_coil`. The normal image contains `modbus_task` and does not contain `bus_probe_task`.
- **Frames sent:** `01 03 00 00 00 02 C4 0B` (scale, slave 1) and `02 03 00 FD 00 01 15 C9` (N4D8B08, slave 2).
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed. Probe off: `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x99c50 bytes, `# CONFIG_BUS_PROBE is not set`. Probe on: separate `build/probe/sdkconfig` with `CONFIG_BUS_PROBE=y`, `idf.py -B build/probe -DSDKCONFIG=build/probe/sdkconfig build` — `Project build complete`, `fish_shredder.bin` 0x998b0 bytes. Not flashed. Not committed.
- **Deviations:** The 200 ms window is a raw UART read after the normal post-TX flush, not the 5 ms gap framer. A UART write or read error logs `write=fail` or `read=fail` and does not use the four result labels. A full 240-byte capture adds `truncated` on the result line. The checklist quotes the `-D` arguments because PowerShell splits `sdkconfig.defaults` at the dot.
- **Open questions:** none
