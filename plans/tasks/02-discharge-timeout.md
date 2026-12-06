# Task 02: Discharge timeout fault

- **Project:** `Projects/fish-grinding-shredder-machine/`
- **Plan step:** 02 in `plans/PLAN.md`
- **Implementer:** `fish-grinding-shredder-mach-grok`
- **Status:** done

## Goal
A stuck bin can no longer keep the motors running forever. If the bin does not read empty within the maximum discharge
time, the machine faults with all outputs off.

## Context to read first
- `CLAUDE.md`, `AI/Rules/delegation.md` (implementer section) in `C:/JRES`
- `docs/superpowers/specs/2026-12-05-industrial-hmi-design.md` (cycle, fault and Clear fault rules)
- `main/machine/machine.h`, `main/machine/machine_core.c` (`MACHINE_DISCHARGING`, `enter_fault`, `rearm_ready`)
- `main/machine/machine_settings.c`, `main/ui/ui_logic.c` (settings fields), `main/hmi/` (fault text on screen)
- `test/host/test_machine_core.c`, `test/host/test_ui_logic.c`

## Files
- Modify: `main/machine/machine.h`, `main/machine/machine_core.c`, `main/ui/ui_logic.c` and the HMI file that shows the
  fault cause, `test/host/test_machine_core.c`, `test/host/test_ui_logic.c` if the settings rows change,
  the spec `docs/superpowers/specs/2026-12-05-industrial-hmi-design.md`, `README.md`, `docs/CHANGELOG.md`
- Do not touch: the NVS record layout or version (`main/settings/settings_codec.c`), `main/modbus/`, `main/device/`

## Required behaviour
1. Reuse the existing setting `discharge_ms` as the **maximum discharge time**. Default stays 10000 ms. Valid range
   stays as it is in the code now. No new field, so the 54-byte NVS record does not change.
2. In `MACHINE_DISCHARGING`: if the bin reads empty (`rearm_ready`) before the time runs out, behave exactly as now.
   If `discharge_ms` (from the latched cycle settings, `core->cycle`) elapses first, enter the fault state with a new
   cause `FAULT_DISCHARGE_TIMEOUT`: shredder off, grinder off, door closed (all outputs off), batch not armed.
3. Clear fault works as for `FAULT_IO_LINK`: only from the menu `Clear fault` row, only when the I/O link is healthy.
   After clearing, the machine is idle and arms again only through the normal rearm rule (bin reads empty and stable).
4. `FAULT_IO_LINK` behaviour does not change. If both happen, the I/O link fault wins (it is checked first now; keep that).
5. Panel: the Settings row for this field is shown and labelled `Max discharge` (seconds on screen, as other timers are shown).
   The fault screen or status line names the cause: `Discharge timeout` or `I/O link`.
6. Red stop during discharge behaves as now.

## Hardware facts (from the I/O map or datasheet only)
| Signal | Pin / address | Level / range | Source |
|---|---|---|---|
| Outputs | shredder bit 0, grinder bit 1, door open bit 2 | on/off | `main/device/profile.c`, README |

No new hardware. Anything not in this table is unknown: ask, do not guess.

## Constraints
- Control logic stays in `machine_core.c` and stays host-testable. No new dependencies.
- Hardwired e-stop and overloads are unchanged; this is a process fault, not a safety function. Say so in the docs.

## Acceptance checks
- [ ] Host tests pass (100%). New tests: (a) timeout in discharge → `MACHINE_FAULT`, cause `FAULT_DISCHARGE_TIMEOUT`, all outputs off;
      (b) bin empty just before the timeout → normal run-on, no fault; (c) clear fault blocked while I/O link is down, allowed when healthy;
      (d) settings change during a batch does not change the running cycle's timeout (`core->cycle`).
      (In PowerShell run `. C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1` first for cmake and ninja.)
- [ ] Firmware builds: `idf.py -B build/idf build` in the same shell (`idf.py -B build/idf set-target esp32s3` first if `build/idf` does not exist)
- [ ] Spec, README and `docs/CHANGELOG.md` describe the timeout and the new fault cause

## Out of scope
- `0x00FD` check (task 03), scale decode (task 01), output write function. No flashing. No commit.

<!-- The implementer appends "## Implementer report" below. The lead appends "## Review" below that. -->

## Implementer report
- **Result:** done
- **Files changed:** `main/machine/machine.h`, `main/machine/machine_core.c`, `main/ui/ui_logic.h`, `main/ui/ui_logic.c`, `main/hmi/ui_view.c`, `test/host/test_machine_core.c`, `test/host/test_ui_logic.c`, `docs/superpowers/specs/2026-12-05-industrial-hmi-design.md`, `README.md`, `docs/CHANGELOG.md`
- **What was done:** `discharge_ms` stays the existing field (default 10000 ms, UI range 0–300000 ms, step 100). In `MACHINE_DISCHARGING`, empty (`rearm_ready`) still starts run-on. If `core->cycle.discharge_ms` elapses first, the core enters `MACHINE_FAULT` with `FAULT_DISCHARGE_TIMEOUT`, all outputs off, and the batch disarmed. `FAULT_IO_LINK` is still entered first when `io_ok` is false, and that path is unchanged. Clear fault is still `CMD_ACK_FAULT` only while the link is healthy; after it, the machine is idle and arms only on the normal empty-and-stable rule. Process shows the field as `Max discharge` in seconds. The dashboard state line and the instruction band name `Discharge timeout` or `I/O link` (the band still says `I/O link lost` while the link is down). Docs call this a process fault and say the hardwired emergency stop and overloads are unchanged. NVS layout was not touched.
- **Build and test:** Host: `cmake --build build/host` then `ctest --test-dir build/host --output-on-failure` → 9/9 passed (100%), including the four new discharge tests. Firmware: `idf.py -B build/idf set-target esp32s3` (no `build/idf` yet) then `idf.py -B build/idf build` → `Project build complete`. `fish_shredder.bin` is 0x99a50 bytes. No flash. No commit.
- **Deviations:** `ui_logic.h` gained `ui_fault_name` so the HMI and the host test share the cause strings. The Process list grew from 6 rows to 7 so Max discharge is visible (same count Batch already uses). Two older host tests that held discharge for 20 s and 60 s were shortened to 2 s so they still check "weight stays high" and "scale loss does not finish" inside the 10 s limit; the new timeout test covers expiry. `docs/superpowers/specs/2026-11-21-fish-shredder-grinder-firmware-design.md` still says discharge leaves when `elapsed >= cycle.discharge_ms`. It is outside this brief's file list. `sdkconfig` was generated by set-target and is gitignored.
- **Open questions:** none

## Implementer report
- **Result:** done
- **Files changed:** `main/machine/machine_settings.c`, `main/ui/ui_logic.c`, `main/hmi/ui_view.c`, `test/host/test_settings.c`, `test/host/test_ui_logic.c`, `test/host/test_machine_core.c`, `docs/superpowers/specs/2026-12-05-industrial-hmi-design.md`, `README.md`, `docs/CHANGELOG.md`
- **What was done:** Fix-up round 1. Max discharge field minimum is 1000 ms. `machine_settings_valid` rejects `discharge_ms` below 1000, so a stored record below that fails unpack and the defaults stay loaded (`machine_core_init` does the same). The dashboard state line still names `Discharge timeout` or `I/O link`. When the link is healthy the instruction band says `Open the menu to clear` again; with the link down it still says `I/O link lost`.
- **Build and test:** Host: `cmake --build build/host` then `ctest --test-dir build/host --output-on-failure` → 9/9 passed (100%). New checks: validator and codec reject 999 ms and 0 ms; the knob stops at 1.0 s; init with `discharge_ms` 0 loads the 10000 ms default. Firmware: `idf.py -B build/idf build` → `Project build complete`. `fish_shredder.bin` is 0x99a10 bytes. No flash. No commit.
- **Deviations:** The latched-cycle host test now changes the live setting from 2000 ms to 1000 ms instead of 100 ms, because 100 ms is no longer a valid setting. The 2026-11-21 design spec still lists the discharge minimum as 0. It was left as written.
- **Open questions:** none

## Review
- 2026-12-06, lead: round 1 found a 0 ms Max discharge (faults every batch) and a lost "Open the menu to clear" hint. Fixed in round 2. Accepted: host tests 9/9 and `idf.py build` pass (rerun by lead). The 2026-11-21 spec is historical and left unchanged.
