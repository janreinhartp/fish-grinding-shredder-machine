# Fish shredder and grinder: datasheet fixes (2026-12-06)

- **Lead:** Claude Code. **Implementer:** `fish-grinding-shredder-mach-grok` (herdr workspace `fish-grinding-shredder-machine`).
- **Branch:** `lvgl-panel`. No commit or push until the owner asks. Merge to `main` only after review and owner approval.
- **Owner decisions (2026-12-06):** discharge timeout raises a fault with all outputs off; `0x00FD` is read and faults, never written;
  scale decode changes to low-word-first now and stays unverified until the bench check; work continues on `lvgl-panel`.

## Tasks

| # | Task | Brief | Status |
|---|---|---|---|
| 01 | Scale decode: low word first (QLST manual) | `plans/tasks/01-scale-word-order.md` | done |
| 02 | Discharge timeout fault | `plans/tasks/02-discharge-timeout.md` | done |
| 03 | I/O relationship (`0x00FD`) check | `plans/tasks/03-io-relationship-check.md` | done |

Order: 01, 02, 03 (02 and 03 both add fault causes to `main/machine/`).

## Verification (lead)
- Host tests: `cmake -S test/host -B build/host -G Ninja -DCMAKE_C_COMPILER=gcc`, `cmake --build build/host`, `ctest --test-dir build/host --output-on-failure`.
- Firmware: `idf.py -B build/idf build` in an ESP-IDF 6.1 shell.
- Diff review against each brief and `AI/Agents/engineering-reviewer.md`.

## Not in this plan (bench and commissioning, owner)
1. Does the N4D8B08 accept the `0x0F` coil write, and which contact state does each bit give? If not, a later task moves
   the output write to the documented `0x06`/`0x10` command path.
2. Relay behaviour when the ESP32 stops polling (outputs may hold their last state).
3. Scale word order with a known weight (confirms task 01).
4. QLST auto-zero registers 1007 and 1008 against the empty-bin rearm.
5. Tune the maximum discharge time on the real machine (default stays 10 s).
6. Door position feedback: none. Accepted, hardwired safety covers the motors.
