# Task 06: tare, auto run, timed door, homing

Implementer brief. The approved design is `plans/2026-12-11-tare-and-timed-door.md`. Read it first. Owner approved this on 2026-12-11.

## Scope
Firmware and host tests, plus the docs that describe the changed behaviour. Do not change pins, the scale decode, the I/O boot unlink, or the output write path, except as this brief says.

## Behaviour

### Boot
1. Door homing: door reverse (channel 4) for `door_close_ms`, then both door channels off.
2. Nothing else starts until homing is done. If the I/O link is not healthy, homing cannot run. The machine stays in fault and shows the banner.
3. After homing, the state is "Tare needed".

### Tare
- KO long press on the dashboard starts the tare. A short press does nothing on the dashboard.
- If `|weight| <= tare_tolerance_g`, send the QLST peel: function `0x06`, register `0x0011`, value `0x0001`, slave 1. Frame `01 06 00 11 00 01 18 0F`. Then set "Tared".
- If `|weight| > tare_tolerance_g`, do not send anything. Show the banner "Empty the scale first".
- The tare is lost at power-up, so it is required after every boot.
- Owner decision 2026-12-11: negative weights are valid for control. A scale sample is valid when it is fresh and the value is at least `-tare_tolerance_g`. A sample below that is invalid. The batch still starts only at or above the target. Re-arm still needs the weight below the reset threshold and stable.
- The cancel command is value `0x0002` (`01 06 00 11 00 02 58 0E`). Do not send it, unless a later task asks for it.

### Auto run
1. Armed when tared, stable, and below the reset threshold.
2. When the weight is at or above target and stable, the batch starts. No green press is needed.
3. Grinder starts, then shredder starts with the grinder on. Startup times as today.
4. Door forward (channel 3) for `door_open_ms`. Then both door channels off. The door holds partway open for `discharge_ms` with both motors on.
5. Door reverse (channel 4) for `door_close_ms` to close.
6. Motors run on, as today.
7. Homing: door reverse for `door_close_ms`, so it ends closed. Then outputs off and re-arm as today.

### Manual
- Manual door control is timed, using `door_manual_ms`. The value is a setting, default placeholder.
- Forward and reverse are never on together. See the interlock below.

### Interlock (firmware)
- Forward (channel 3) and reverse (channel 4) must never both be on.
- Before a direction change, turn both off. Then wait `door_dead_time_ms` before turning the new direction on. Use a placeholder of 500 ms, marked TBD.

### Faults
- Any I/O fault or a fault during a door move: shredder off, grinder off, both door channels off, then door reverse for `door_close_ms` to close. The banner shows the fault.
- If the I/O link is lost, the close command cannot be sent. Keep the fault and banner until the link returns, then run the close.

### Outputs
- Channels: 1 shredder, 2 grinder, 3 door forward, 4 door reverse.
- Output writes use the per-channel `0x06` pattern from task 04. Add channel 4 with register `0x0004`.
- A failed write goes through the existing I/O fault.

## Settings (new, in the settings screen and NVS)
- `tare_tolerance_g`: default 50, placeholder, editable.
- `door_open_ms`: default 2000, placeholder, editable.
- `door_close_ms`: default 4000, placeholder, editable.
- `door_manual_ms`: default 2000, placeholder, editable.
- `door_dead_time_ms`: default 500, placeholder, TBD.
- The existing `discharge_ms` is the hold time with the door partly open.
- Validate ranges as the other settings do. Mark all defaults as placeholders in the docs. Do not claim they are measured.

## Screen and banner
- Dashboard shows: weight, tolerance, tare status, mode (Auto or Manual), state.
- Banners: "Tare needed", "Empty the scale first", fault names, "Homing door".
- Text size and layout are not part of this task. Keep the existing screens and add to them only.

## Host tests
- Boot homing sends the channel 4 close, then the outputs turn off.
- Tare: within tolerance sends the peel frame (CRC checked); above tolerance sends nothing and sets the banner.
- Tare is cleared on boot.
- Interlock: forward and reverse are never on together; the dead time is respected.
- Auto run order: grinder, shredder, door forward, hold, door reverse, motors run on, homing, complete.
- Fault during a door move: both motors off, door reverse for close time.
- Manual door: timed.
- Frames: channel 3 and channel 4 open and close frames on slave 2, CRC checked. Slave 1 peel frame checked against the manual.

## Build
- `ctest --test-dir build/host --output-on-failure` must pass.
- `idf.py -B build/idf build` must succeed.
- Do not flash. Do not commit.

## Docs (same change)
- `docs/rs485-device-setup.md`: the QLST peel command, and the reversed rule that the firmware writes the tare.
- `docs/controller-wiring.md` and `docs/n4d8b08-reference.md`: channel 4 as door reverse, and the interlock.
- `docs/bench-checklist.md`: boot homing, tare, tolerance refusal, timed door checks.
- `docs/CHANGELOG.md`: one entry.
- Mark every default as a placeholder. Mark the dead time as TBD.

## Out of scope
- Electrical design of the reverse relay and the interlock wiring. The electrical engineer owns it. Do not set any rating or wiring.
- Flashing, committing, pushing, pin changes, the probe build, vault and Knowledge files.

## Deliverables
- Report the diff, the host test output, and the build result.
- List every placeholder you set.
- Say that the bench checks are still needed: boot homing, tare refusal and acceptance, the door timing and stop, and the interlock.

## Implementer report
- **Result:** done
- **What was done:** Boot enters `MACHINE_HOMING` and runs door reverse (channel 4, register `0x0004`) for `door_close_ms`, then both door channels off, then `Tare needed`. A lost I/O link faults and holds the close until the link returns. A long KO press on the dashboard requests the QLST peel when `|weight|` is within `tare_tolerance_g`. The frame is `01 06 00 11 00 01 18 0F` (slave 1, function `0x06`, register `0x0011`, value `0x0001`). Above tolerance sends nothing and sets `Empty the scale first`. Tare is not stored in NVS. Cancel `0x0002` is not sent. After tare, a stable weight at or above the target starts the batch with no green press: grinder, shredder, door forward, hold with both door channels off, door reverse, motor run-on, homing, then complete. Manual door runs are timed. Forward and reverse are never both on. A reversal waits `door_dead_time_ms` with both off. Travel timers start when the direction actually energizes. NVS is version 2, 66 bytes (version plus fifteen little-endian fields, CRC over the first 64 bytes). An old 54-byte record fails unpack and the defaults load. Profile `io.count` is 4. The boot close-all, unlink, and `0x00FD` read-back gate are unchanged.
- **Files:** `main/modbus/scale_tare.h`, `main/modbus/scale_tare.c`, `main/machine/machine.h`, `main/machine/machine_core.c`, `main/machine/machine_settings.c`, `main/machine/control_task.c`, `main/settings/settings_codec.c`, `main/settings/settings_store.c`, `main/modbus/output_write.h`, `main/modbus/modbus_task.c`, `main/device/profile.c`, `main/status/status_bus.h`, `main/status/status_bus.c`, `main/ui/ui_logic.h`, `main/ui/ui_logic.c`, `main/ui/start_button.h`, `main/ui/start_button.c`, `main/hmi/hmi_task.c`, `main/hmi/ui_view.c`, `main/CMakeLists.txt`, `test/host/CMakeLists.txt`, `test/host/test_machine_core.c`, `test/host/test_modbus_master.c`, `test/host/test_ui_logic.c`, `test/host/test_settings.c`, `test/host/test_scale_decode.c`, `test/host/test_start_button.c`, `README.md`, `docs/rs485-device-setup.md`, `docs/controller-wiring.md`, `docs/n4d8b08-reference.md`, `docs/bench-checklist.md`, `docs/CHANGELOG.md`.
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed (`100% tests passed, 0 tests failed out of 9`). Firmware: `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9aad0 bytes. Not flashed. Not committed.
- **Placeholders (not measured):** `tare_tolerance_g` 50 g. `door_open_ms` 2000 ms. `door_close_ms` 4000 ms. `door_manual_ms` 2000 ms. `door_dead_time_ms` 500 ms, marked TBD. The QLST peel effect (weight reads 0 g, tare clears at power-up) and the door travel times are unmeasured.
- **Deviations:** The peel is one `0x06` write, not the three-try output path. A failed peel leaves the machine not tared and is not an I/O-link fault. Confirmed stop drops the outputs and does not run the timed reverse close. Stop during boot homing goes to `Tare needed` with the outputs off. Red during `Tare needed` does nothing. Discharge still leaves early when the bin is empty and stable, and still raises `FAULT_DISCHARGE_TIMEOUT` if it is not empty by the latched `discharge_ms`. The fault close then runs. Dead time is skipped when the new direction matches the last energized direction, or when the door has not been energized yet. Turning a direction off is immediate. `door_close_ms == 0` finishes boot homing without a reverse pulse.
- **Bench checks still needed:** Boot homing, tare refusal and acceptance, door timing and stop, and the firmware interlock. Measured columns in `docs/bench-checklist.md` are still blank.
- **Open questions:** None.

## Implementer report
- **Result:** done
- **What was done:** Owner decision recorded in this brief. A scale sample is valid for control when it is fresh and `grams >= -tare_tolerance_g`. `sample_ok` in `machine_core.c` uses that floor. `control_task.c` uses the same floor, and still requires a successful read that is not stale. The batch still starts only at or above the target. Re-arm still needs a stable reading below the reset threshold. Host test `test_negative_weight_floor`: `-(tare_tolerance_g + 1)` leaves the reading unchanged, unstable, and disarmed; `-20 g` is stored and re-arms; a later stable `-20 g` stays idle with the grinder off; `-tare_tolerance_g` stays valid and does not start a batch.
- **Files:** `main/machine/machine_core.c`, `main/machine/control_task.c`, `test/host/test_machine_core.c`, `README.md`, `docs/CHANGELOG.md`, `plans/tasks/06-tare-timed-door.md`.
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed (`100% tests passed, 0 tests failed out of 9`). Firmware: `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9aaf0 bytes. Not flashed. Not committed.
- **Deviations:** None for this decision. `control_task.c` is not in the host suite. The firmware build compiles it.
- **Placeholders:** Unchanged. `tare_tolerance_g` remains 50 g, unmeasured.
- **Bench checks still needed:** Boot homing, tare refusal and acceptance, door timing and stop, the firmware interlock, and a small negative reading (within the tare tolerance) that re-arms without starting.
- **Open questions:** None.

## Implementer report
- **Result:** done
- **Negative-weight follow-up:** `sample_ok` in `main/machine/machine_core.c` is `scale.valid && scale.grams >= -core->settings.tare_tolerance_g`. No `grams >= 0` check remains in the firmware sources. `control_task.c` uses the same floor and still requires a fresh successful read. Batch start is still at or above target. Re-arm is still below the reset threshold and stable. Host test `test_negative_weight_floor` sets tare tolerance to 50: `-51 g` is ignored and does not arm; `-20 g` is stored and re-arms; a stable `-20 g` stays idle and does not start the grinder.
- **Build / test:** `ctest --test-dir build/host --output-on-failure` — 9/9 passed. `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9aaf0 bytes. Not flashed. Not committed.

## Implementer report
- **Result:** done
- **Tare-limit follow-up:** `request_peel` refuses only when `scale.grams > tare_tolerance_g`. Any negative reading, including one below the control floor, requests the peel. A successful peel still sets `tared`. `Empty the scale first` is set only on that positive refusal, and it clears when a valid weight is at or below the tolerance. `sample_ok` is unchanged (`grams >= -tare_tolerance_g`). Host test `test_tare_refuses_only_above_positive_tolerance` uses tolerance 100: `-120 g` sends the peel and sets tared; `+101 g` sends nothing and sets the banner; a reading of `+100 g` clears the banner, and a tare at `+100 g` is accepted; a later `-120 g` tare clears the banner and sends the peel.
- **Build / test:** `ctest --test-dir build/host --output-on-failure` — 10/10 passed. `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9ab60 bytes. Not flashed. Not committed.

## Implementer report
- **Result:** done
- **Fresh-tare follow-up:** Bench bug: at tolerance 100, `-120 g` in `Tare needed` ignored a long KO press. `control_task` folded the negative floor into `scale.valid`, and `request_peel` returned on `!valid`. `scale_sample_t` now has `fresh`, set from `scale.last_ok` and age within `stale_ms`, with no negative floor. `valid` still includes that floor. `request_peel` checks `fresh`. `sample_ok` is unchanged. Host test `test_below_floor_fresh_tare_sends_peel` at tolerance 100: a stale `-120 g` sends nothing; a fresh `-120 g` with `valid` false sends the peel and sets tared.
- **Build / test:** `ctest --test-dir build/host --output-on-failure` — 10/10 passed. `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9ab60 bytes. Not flashed. Not committed.
