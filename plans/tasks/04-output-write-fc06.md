# Task 04: N4D8B08 output writes with function 0x06

Implementer brief. Owner approved this change on 2026-12-10.

## Problem
The N4D8B08 rejects function `0x0F` coil writes. The firmware logs `modbus: coil write failed (modbus status 1)` about every 190 ms and goes to Fault at boot. No relay can be driven. The datasheet documents `0x06` per channel and `0x10` on registers `0x0001` to `0x0008`. It does not document `0x0F`.

## Reference
The Waveshare piaya firmware drives the same module with per-channel `0x06` writes and works on its bench. Copy the pattern, not the code:
- Repo: `C:\Thesis 2026\automated-piaya-dough-forming-machine`
- File: `components/n4d8b08/n4d8b08.c`, functions `fc06`, `fc06_retry`, `n4d8b08_set_channel`, `n4d8b08_close_all`.

## Required behaviour
1. Replace the `0x0F` coil write in `main/modbus/modbus_task.c` (`write_outputs`) with per-channel `0x06` writes.
   - Channel mapping (as in `docs/rs485-device-setup.md`): bit 0 = channel 1 (shredder), bit 1 = channel 2 (grinder), bit 2 = channel 3 (door open).
   - Open: register `0x0001` to `0x0003`, data `0x0100`. Close: data `0x0200`.
   - The three channels can be written in a loop. Each write is one request and one reply.
2. Each frame uses slave ID from the profile (slave 2 on this machine). CRC-16/MODBUS, low byte first.
3. Each write retries three times (same as the piaya `fc06_retry`). A failed write goes through the existing I/O fault path. Do not treat a failed write as the channel being in a known state.
4. Keep the existing refresh (about every 500 ms) and the existing change-driven writes. Do not add new state logic.
5. Do not change the `0x00FD` boot read, the relationship check, pins, baud, or the discharge logic.
6. Keep `0x0F` out of the firmware. Remove the `0x0F` frame builder if nothing else uses it.

## Verification
- Host tests:
  - Frame and CRC for open and close on slave 2 and on slave 1. Check the slave 1 channel-1 frames against the datasheet: open `01 06 00 01 01 00 D9 9A`, close `01 06 00 01 02 00 D9 6A`.
  - Bit-to-channel mapping for all three outputs.
  - A failed write sets the I/O fault and does not mark the channel as confirmed.
- Build: `idf.py -B build/idf build` must succeed. Do not flash.

## Out of scope
- Flashing, committing, pushing, pin changes, changes to the probe build, and vault or Knowledge files.

## Deliverables
- Report the diff, the host test output, and the build result.
- Say explicitly that the bench check (relay state, I/O link OK) is still needed after the owner flashes.

## Implementer report

- **Result:** done
- **Files changed:** `main/modbus/output_write.c`, `main/modbus/output_write.h`, `main/modbus/modbus_task.c`, `main/modbus/modbus_master.c`, `main/modbus/modbus_master.h`, `main/device/profile.c`, `main/device/profile.h`, `main/status/status_bus.h`, `main/CMakeLists.txt`, `test/host/CMakeLists.txt`, `test/host/test_modbus_master.c`, `test/host/test_scale_decode.c`, `docs/rs485-device-setup.md`, `docs/n4d8b08-reference.md`, `docs/controller-wiring.md`, `docs/bench-checklist.md`, `docs/CHANGELOG.md`, `README.md`. The probe sources were not edited.
- **What was done:** `write_outputs` sends three function `0x06` writes. Bit 0 is register `0x0001` (shredder), bit 1 is `0x0002` (grinder), bit 2 is `0x0003` (door). A set bit sends `0x0100`. A clear bit sends `0x0200`. Slave ID comes from the profile (slave 2). Each write is one request and one reply, tried three times, with a 20 ms pause between failed attempts on the device. The first failure is returned. The refresh (500 ms) and change-driven writes are unchanged. A failed write calls `publish_link(false)` and `output_confirm_apply` leaves the image unknown and does not store the wanted byte, so the existing I/O-link fault still runs. The `0x00FD` read, relationship check, pins, baud, and discharge path were not changed. `modbus_write_coils` is removed. The linked image has no `modbus_write_coils`.
- **Frames:** Slave 1 channel 1 matches the datasheet: open `01 06 00 01 01 00 D9 9A`, close `01 06 00 01 02 00 D9 6A`. Slave 2 channel 1 open `02 06 00 01 01 00 D9 A9`, close `02 06 00 01 02 00 D9 59`. Channel 2 open `02 06 00 02 01 00 29 A9`, close `02 06 00 02 02 00 29 59`. Channel 3 open `02 06 00 03 01 00 78 69`, close `02 06 00 03 02 00 78 99`.
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed. Firmware: `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x99ca0 bytes. Not flashed. Not committed.
- **Deviations:** The 20 ms pause is compiled only for `ESP_PLATFORM`. Host tests count the three attempts and do not sleep. `MODBUS_ERR_ARGUMENT` returns immediately and is not retried. A failed channel does not stop the loop; later channels are still written and the image stays unconfirmed. `modbus_write_single_coil` (function `0x05`) remains in `modbus_master.c` for its host tests. `write_outputs` does not call it, and the linker discards it. The only `0x0F` left under `main/` is the probe's refusal list.
- **Open questions:** none. The bench check is still required after the owner flashes: System screen I/O link OK, and the relay contact for open and close on each channel. Those results are unmeasured.
