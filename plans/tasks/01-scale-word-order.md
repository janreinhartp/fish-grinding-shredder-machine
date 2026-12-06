# Task 01: Scale decode low word first

- **Project:** `Projects/fish-grinding-shredder-machine/`
- **Plan step:** 01 in `plans/PLAN.md`
- **Implementer:** `fish-grinding-shredder-mach-grok`
- **Status:** done

## Goal
The firmware decodes the QLST weight with the low word in the lower register, as the manual says, and the docs say this is
unverified until a known-weight bench check.

## Context to read first
- `CLAUDE.md`, `AI/Rules/delegation.md` (implementer section) in `C:/JRES`
- `C:/JRES/Knowledge/Components/QLST-load-cell-transmitter.md` (word order section)
- `docs/rs485-device-setup.md` (QLST section, lines about `SCALE_DECODE_S32_BE_GRAMS`)
- `main/device/profile.c`, `main/device/scale_decode.c`, `test/host/test_scale_decode.c`

## Files
- Modify: `main/device/profile.c`, `test/host/test_scale_decode.c`, `docs/rs485-device-setup.md`, `README.md` (profile table), a `docs/CHANGELOG.md` (create it if missing)
- Do not touch: `main/device/scale_decode.c` logic (both decodes already exist), anything outside this repo

## Required behaviour
1. `profile.c` scale entry uses `SCALE_DECODE_S32_LE_GRAMS`.
2. Add a host test that decodes the manual's reply registers `{0x04D2, 0x0000}` with the profile's decode to 1234 g
   (use the compiled profile if the test can reach it, otherwise the enum directly). Keep the existing tests.
3. Docs: the README profile table says "signed 32-bit, low word first (QLST manual), unverified on the bench".
   `docs/rs485-device-setup.md`: replace the "Open conflict" note with a short note that the firmware now follows the
   manual and the known-weight check below confirms it. Keep the check itself.
4. `docs/CHANGELOG.md`: one dated entry (2026-12-06).

## Hardware facts (from the I/O map or datasheet only)
| Signal | Pin / address | Level / range | Source |
|---|---|---|---|
| Net weight | Slave 1, holding registers 0 and 1, function 0x03, count 2 | signed 32-bit grams, register 0 = low word | QLST manual, example reply `04 D2 00 00` = 1234 |

Anything not in this table is unknown: ask, do not guess.

## Constraints
- Plain C, no new dependencies. Host tests must not include ESP-IDF headers.

## Acceptance checks
- [ ] Host tests: `cmake -S test/host -B build/host -G Ninja -DCMAKE_C_COMPILER=gcc`, `cmake --build build/host`, `ctest --test-dir build/host --output-on-failure` → 100% pass
      (in PowerShell, first run `. C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1` to get cmake and ninja; gcc is on PATH)
- [ ] New 1234 g test passes
- [ ] Docs and `docs/CHANGELOG.md` updated

## Out of scope
- Output write function, `0x00FD`, discharge timing (tasks 02 and 03). No flashing. No commit.

<!-- The implementer appends "## Implementer report" below. The lead appends "## Review" below that. -->

## Implementer report
- **Result:** done
- **Files changed:** `main/device/profile.c`, `test/host/test_scale_decode.c`, `docs/rs485-device-setup.md`, `README.md`, `docs/CHANGELOG.md` (created)
- **What was done:** Scale profile decode is `SCALE_DECODE_S32_LE_GRAMS`. Added `test_manual_reply_1234`, which decodes the manual reply `{0x04D2, 0x0000}` with `device_profile()->scale.decode` and expects 1234 g. The existing profile assertion now expects that same decode so the compiled-profile test matches. README scale row uses the requested wording. The Open conflict note now says the firmware follows the manual and points at the known-weight check. That check still compares a known OLED weight with the panel; it no longer says the image uses high-word-first or tells the reader to change the symbol. `docs/CHANGELOG.md` has one 2026-12-06 entry. `scale_decode.c` was not edited.
- **Build and test:** `cmake -S test/host -B build/host -G Ninja -DCMAKE_C_COMPILER=gcc`, `cmake --build build/host`, `ctest --test-dir build/host --output-on-failure` → 9/9 passed (100%), including `test_scale_decode`.
- **Deviations:** Historical specs and plans under `docs/superpowers/` still name `SCALE_DECODE_S32_BE_GRAMS`. They are outside the file list, so they were left as written. No commit. No second-brain edit (outside this repo).
- **Open questions:** none

## Review
- 2026-12-06, lead: accepted. Diff matches the brief; host tests 9/9 pass (rerun by lead); docs and CHANGELOG correct. Historical specs under docs/superpowers/ left unchanged on purpose.
