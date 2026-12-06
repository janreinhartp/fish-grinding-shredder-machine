# Task 03: I/O module relationship register check (0x00FD)

- **Project:** `Projects/fish-grinding-shredder-machine/`
- **Plan step:** 03 in `plans/PLAN.md`
- **Implementer:** `fish-grinding-shredder-mach-grok`
- **Status:** done

## Goal
If the N4D8B08's input-to-output relationship is not "unrelated", the green and red buttons can switch relays without
the ESP32. The firmware must detect that, fault, and refuse to run. It must never write the register.

## Context to read first
- `CLAUDE.md`, `AI/Rules/delegation.md` (implementer section) in `C:/JRES`
- `C:/JRES/Knowledge/Components/N4D8B08-rs485-io-module.md` (settings registers, notes for use)
- `docs/n4d8b08-reference.md`, `docs/rs485-device-setup.md` (input-to-output relationship section)
- `main/modbus/modbus_task.c` (`poll_inputs`, `publish_link`, write loop), `main/status/` (I/O snapshot), `main/machine/` (fault causes, after task 02)
- `main/device/profile.h` / `profile.c` (`profile_io_t`)

## Files
- Modify: `main/device/profile.h`, `main/device/profile.c`, `main/modbus/modbus_task.c`, `main/status/*` as needed,
  `main/machine/machine.h`, `main/machine/machine_core.c`, the HMI fault text, host tests under `test/host/`,
  `docs/n4d8b08-reference.md`, `docs/rs485-device-setup.md`, `README.md`, `docs/CHANGELOG.md`
- Do not touch: the output write function code (`0x0F` stays), scale code, NVS layout

## Required behaviour
1. Add to the I/O profile: relationship register `0x00FD`, read with function `0x03`, count 1, required value `0x0000`.
2. Modbus task reads it **once after boot before the first input poll is trusted**, and again **every time the I/O link
   goes from lost to OK**. It publishes one of: `unknown` (not read yet or read failed), `ok` (0x0000), `wrong` (any other value; keep the value for display).
   A failed read is a link problem: it counts toward the existing I/O link status, not toward `wrong`.
3. While the result is not `ok`: green and red edges are ignored and Start is not allowed. While it is `wrong`:
   the machine enters fault with a new cause `FAULT_IO_RELATIONSHIP`, outputs off (the existing output writes continue, so the off image is sent).
4. Clear fault for `FAULT_IO_RELATIONSHIP` is allowed only when the link is healthy and the last read is `ok`.
   The register is re-read on link recovery and at boot only, so in practice the fix is: correct the module by hand, then power-cycle or reconnect.
   (State this in the docs.)
5. Fault priority: I/O link first, then relationship, then discharge timeout.
6. The firmware **never writes** `0x00FD` (or `0x00FE`). Add a code comment saying why.
7. Panel: fault cause text `I/O relay mode` (or similar, max length that fits like the others), and the System/diagnostics screen shows the last read value.

## Hardware facts (from the I/O map or datasheet only)
| Signal | Pin / address | Level / range | Source |
|---|---|---|---|
| I/O module | Slave 2 | | `main/device/profile.c` |
| Relationship | holding register 0x00FD, function 0x03 read | 0x0000 unrelated (required), 0x0001 self-locking (factory default), 0x0002 interlocking, 0x0003 momentary | N4D8B08 datasheet p1, p7, p8 (Knowledge note) |

Anything not in this table is unknown: ask, do not guess.

## Constraints
- Modbus stays the only owner of the UART. Keep decision logic in host-testable code where the existing code does.
- No new dependencies. This is a guard, not the safety function; hardwired protection stays in hardware. Say so in the docs.

## Acceptance checks
- [ ] Host tests pass (100%), with new tests for: wrong value → fault and Start blocked; unknown → buttons and Start blocked, no fault;
      ok → normal; clear fault refused while not ok; fault priority order.
      (In PowerShell run `. C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1` first.)
- [ ] Firmware builds: `idf.py -B build/idf build`
- [ ] `docs/n4d8b08-reference.md` table row "Relationship 0x00FD" changes from Gap to "Read at boot and on link recovery; faults if not 0x0000"; README and CHANGELOG updated

## Out of scope
- Writing any module setting, the output write function, scale code. No flashing. No commit.

<!-- The implementer appends "## Implementer report" below. The lead appends "## Review" below that. -->

## Implementer report
- **Result:** done
- **Files changed:** `main/device/profile.h`, `main/device/profile.c`, `main/modbus/modbus_task.c`, `main/status/status_bus.h`, `main/status/status_bus.c`, `main/machine/machine.h`, `main/machine/machine_core.c`, `main/machine/control_task.c`, `main/ui/ui_logic.h`, `main/ui/ui_logic.c`, `main/hmi/hmi_task.c`, `main/hmi/ui_view.c`, `test/host/test_machine_core.c`, `test/host/test_ui_logic.c`, `test/host/test_scale_decode.c`, `docs/n4d8b08-reference.md`, `docs/rs485-device-setup.md`, `docs/controller-wiring.md`, `docs/superpowers/specs/2026-12-05-industrial-hmi-design.md`, `README.md`, `docs/CHANGELOG.md`
- **What was done:** The I/O profile now reads holding register `0x00FD` with function `0x03`, count 1, required value `0x0000`. The Modbus task reads it once after boot before any input poll, and again whenever the I/O link goes from lost to OK (the first accepted coil write counts, because the task's own link flag starts false). A failed read publishes the existing I/O link failure and leaves the result unknown. A successful `0x0000` is ok. Any other value is wrong and the value is kept for the System row (`Relay mode  0x0000`, or `--` while unknown). The core faults with `FAULT_IO_RELATIONSHIP` only when the result is wrong, with outputs off; the coil write loop is unchanged so the off image is still sent. Unknown blocks Start and does not fault. Fault order is I/O link, then relationship, then discharge timeout. Clear of a relationship fault needs a healthy link and a later ok read. Green and red emit nothing unless the result is ok. The state line says `I/O relay mode`. A comment on the read says `0x00FD` and `0x00FE` are never written because one selects the button-to-relay mode and the other sets baud, with 5 as a factory reset. Docs say this is a guard, and that the fix is to correct the module by hand, then power-cycle or reconnect.
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed. Firmware: `idf.py -B build/idf build` — Project build complete. `fish_shredder.bin` 0x99c50 bytes. Not flashed.
- **Deviations:** `control_task.c` and `hmi_task.c` are outside the file list. They are the only firmware callers of `machine_core_step` and of the green/red handlers, so they now pass the relationship and withhold Start when it is not ok. `docs/controller-wiring.md` and `docs/superpowers/specs/2026-12-05-industrial-hmi-design.md` were updated so they no longer describe the relationship as write-only or omit `I/O relay mode`, the clear rule, and the System row. The Modbus task is not host-tested because it includes ESP-IDF. `io_relation_classify` and the core and panel decisions are.
- **Open questions:** none

## Review
- 2026-12-06, lead: accepted. 0x00FD is only read (boot and lost-to-OK), failed read counts as link loss, unknown blocks Start and buttons, wrong faults with outputs off; clear needs a later OK read. Extra files (control_task.c, hmi_task.c, controller-wiring.md) are the necessary call sites and docs. Clean host rebuild 9/9 and `idf.py build` pass (rerun by lead). Modbus task logic is not host-tested (ESP-IDF); bench check covers it.
