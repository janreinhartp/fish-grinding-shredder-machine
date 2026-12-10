# Task 05: N4D8B08 boot unlink (0x00FD) and close-all at boot

Implementer brief. Owner approved this change on 2026-12-10. It reverses the earlier rule that the firmware never writes `0x00FD`. Only the boot and link-recovery paths change. The rest of the fault logic stays.

## Reference
The Waveshare piaya firmware does the same thing at init, and it works on its bench:
- Repo: `C:\Thesis 2026\automated-piaya-dough-forming-machine`
- File: `components/n4d8b08/n4d8b08.c`, in `n4d8b08_init`: close-all, then `fc06_retry(0x00FD, 0x0000)`.
Copy the sequence, not the code. The fish transceiver, pins, and slave ID stay as they are.

## Required behaviour
1. **Close-all at boot.** Before any output is driven, send one function `0x06` write to register `0x0000` with data `0x0800`, with three retries. The fish slave is 2, so the frame is `02 06 00 00 08 00 [CRC]`.
2. **Unlink at boot and on I/O-link recovery.** Write `0x00FD = 0x0000` with function `0x06`, three retries. The slave-2 frame is `02 06 00 FD 00 00 18 09`.
3. **Read back.** Read `0x00FD` (function `0x03`, count 1). The value must be `0x0000`. Otherwise the relationship fault runs, as it does today. The existing read-only check becomes this read-back.
4. **Failure rules.**
   - A failed close-all or unlink write goes to the existing I/O-link fault. Outputs stay off.
   - The machine does not clear the fault or allow Start until the link is healthy and the read-back is `0x0000`.
   - Do not treat a failed write as confirmed state.
5. **Do not change:** pins, baud, the output write (already `0x06` per channel), the scale path, the discharge logic, or the probe build.

## Verification
- Host tests:
  - Frames and CRCs for close-all (`02 06 00 00 08 00 ...`) and unlink (`02 06 00 FD 00 00 18 09`) on slave 2. Check the slave-1 unlink frame against the datasheet, `01 06 00 FD 00 00 18 3A`.
  - Boot sequence order: close-all, unlink, read-back.
  - A failed write does not pass the boot check.
  - A read-back of `0x0001` still faults.
- Build: `idf.py -B build/idf build` must succeed. Do not flash.

## Documentation (same change)
- `docs/rs485-device-setup.md`: the boot unlink is now written by firmware. Remove the manual-setting instruction as the only route, and keep the manual route as a fallback.
- `docs/n4d8b08-reference.md`: update the relationship row and the Safety notes.
- `docs/bench-checklist.md`: add a boot-check item.
- `docs/CHANGELOG.md`: one entry.
- Record the reversed decision with its reason: the piaya firmware does this and works on the bench, so the fish firmware can do the same. The reason is that the module's relationship setting must be `0x0000` before any button is wired.

## Out of scope
- Flashing, committing, pushing, pin changes, the probe build, vault files, and Knowledge files.

## Deliverables
- Report the diff, the host test output, and the build result.
- State that the bench check is still needed after the owner flashes: the boot log shows close-all and unlink succeed, and the I/O link is OK.

## Implementer report

- **Result:** done
- **Files changed:** `main/modbus/boot_link.c`, `main/modbus/boot_link.h`, `main/modbus/modbus_task.c`, `main/device/profile.h`, `main/CMakeLists.txt`, `test/host/CMakeLists.txt`, `test/host/test_modbus_master.c`, `docs/rs485-device-setup.md`, `docs/n4d8b08-reference.md`, `docs/bench-checklist.md`, `docs/CHANGELOG.md`, `docs/controller-wiring.md`, `README.md`. The per-channel output write and the probe sources were not edited.
- **What was done:** Before any channel write, boot sends close-all (`02 06 00 00 08 00 8E 39`), then unlink (`02 06 00 FD 00 00 18 09`), then the existing `0x03` read of `0x00FD`. Each write is tried three times. A failed write stops the sequence, publishes the I/O link fault, and does not mark the image confirmed, so channel writes are skipped and outputs stay off. A read-back of `0x0001` is `IO_RELATION_WRONG` and the existing relationship fault still runs. After the first completed boot, a later link loss sends unlink and the read-back only. `0x00FE` is refused and nothing is sent. The clear-fault and Start rules in the machine core were not changed: clear still needs a healthy link and a `0x0000` read-back.
- **Frames:** Slave 2 close-all `02 06 00 00 08 00 8E 39`. Slave 2 unlink `02 06 00 FD 00 00 18 09`. Slave 1 unlink `01 06 00 FD 00 00 18 3A`. Read-back request `02 03 00 FD 00 01 15 C9`.
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed. Firmware: `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9a080 bytes. Not flashed. Not committed.
- **Deviations:** The 20 ms pause between write attempts is compiled only for `ESP_PLATFORM`. `MODBUS_ERR_ARGUMENT` returns immediately. A failed close-all does not continue into the unlink. Scale polling still runs first; it is a read. `docs/controller-wiring.md` and `README.md` were updated because they still said the firmware never writes `0x00FD`. The channel-write deviation in this round is corrected in the fix-up report below.
- **Open questions:** none. The bench check is still required after the owner flashes: the `modbus` log shows `close-all ok` and `unlink ok`, and the System screen I/O link reads OK. Those results are unmeasured.

## Implementer report

- **Result:** done
- **Files changed:** `main/modbus/boot_link.c`, `main/modbus/boot_link.h`, `main/modbus/modbus_task.c`, `test/host/test_modbus_master.c`, `docs/rs485-device-setup.md`, `docs/n4d8b08-reference.md`, `docs/CHANGELOG.md`, `docs/controller-wiring.md`, `README.md`.
- **What was done:** Fix-up. `boot_link_allows_outputs` is true only when the `0x00FD` read-back matched `0x0000`. A read-back of any other value publishes the relationship as wrong, keeps the I/O link healthy so the existing relationship fault runs, and does not call `write_outputs`. A failed read still publishes the I/O link fault and also sends no channel write. The output image is left unconfirmed. The boot order and frames are unchanged.
- **Build / test:** Host: `ctest --test-dir build/host --output-on-failure` — 9/9 passed, including the new check that a `0x0001` read-back sends no channel register (`0x0001`–`0x0003`) and does not call `output_write_image`. Firmware: `idf.py -B build/idf build` — `Project build complete`, `fish_shredder.bin` 0x9a0c0 bytes. Not flashed. Not committed.
- **Deviations:** none in this round. While the read-back stays wrong, `link_was_ok` stays false, so the next poll sends unlink and the read-back again and still skips channel writes.
- **Open questions:** none. The bench check is still required after the owner flashes: the `modbus` log shows `close-all ok` and `unlink ok`, and the System screen I/O link reads OK. Those results are unmeasured.
