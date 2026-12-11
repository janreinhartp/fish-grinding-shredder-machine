# Plan: tare, auto run, and timed partial door

Date: 2026-12-11. Owner decisions are marked **Decided**. Items marked **Unverified** must be checked before the firmware depends on them.

## Decided
- **Tare:** the QLST's own tare (peel), not a firmware offset. Long press KO on the dashboard.
- **Tare on boot:** required after every power-up, because the QLST's tare is lost at power-up.
- **Tolerance:** a setting in grams. If the weight is above it, the tare is refused and the banner tells the operator to empty the scale. If it is within it, the scale is tared.
- **Modes:** Auto and Manual on the dashboard. Auto runs the sequence.
- **Start:** automatic. When the weight is at or above the target and stable, the batch starts. No green press is needed.
- **Door timers:** separate settings for open time and close time.
- **Door stop:** the door can stop partway. Stopping is time-based only: there is no position feedback.
- **Homing:** the door runs reverse for the close timer, so it ends closed. This happens at every boot, before the tare, and after every cycle finishes.
- **Manual door:** timed, with a manual timer setting. The value is left for the owner to configure later.
- **Door limits:** hardwired end-of-travel limits cut the door's power. The firmware only times the run.
- **Interlock:** forward and reverse must never be on together. This is enforced in hardware and in firmware.
- **Feedback:** none in software. Jam and overload are hardwired only. Alerts are on-screen banners only.
- **Partial open:** one partial open per batch, not stepped.
- **Tare limit (2026-12-11, owner):** a tare is refused only when the weight is above `+tare_tolerance_g`. Any negative reading can be tared to zero. The tolerance clamps the positive side only. This keeps a residue from being zeroed into the next batch, and lets a negative drift be reset.
- **Negative weights:** valid for control down to `-tare_tolerance_g`. A sample below that is invalid. The batch trigger still needs the weight at or above target. Re-arm still needs the weight below the reset threshold and stable. Previously `grams >= 0` was required, which would have blocked a batch and re-arm after a small negative drift.

## Flow

### Boot
1. **Close the door first.** The door runs reverse for the close timer, so it ends closed. This is the same homing as after a cycle. Nothing else starts until it is done.
2. If the I/O link is not healthy, the door cannot be closed. The machine stays in fault and shows the banner.
3. When homing is done, the state becomes "Tare needed".

### Dashboard
Shows live weight, the tolerance, tare status, the mode (Auto or Manual), and the state. After boot, the state is "Tare needed" until the tare is done.

### Tare (KO long press on the dashboard)
1. If the weight is within the tolerance, send the QLST peel: function `0x06`, register `0x0011`, value `0x0001`. Frame for slave 1: `01 06 00 11 00 01 18 0F` (CRC checked against the manual). The tare status becomes "Tared". Lost at power-up. The cancel command is `0x0002` (`01 06 00 11 00 02 58 0E`).
2. If it is above the tolerance, do not tare. Show the banner "Empty the scale first".
3. Short press KO does nothing on the dashboard.

### Auto run
1. **Arm:** tared, stable, and the weight is below the reset threshold. Idle, armed.
2. **Load and trigger:** when the weight is at or above the target and stable, the batch starts.
3. **Grinder** starts, then **shredder** starts with the grinder on. Same startup times as today.
4. **Door forward** for the partial-open time. The door then holds partway open for the discharge time, with both motors on.
5. **Door reverse** for the close time, to closed. Motors run on, as today.
6. **Homing:** after the cycle finishes, the door runs reverse for the close timer, so it ends closed.
7. **Complete:** outputs off, then re-arm when the weight drops below the reset threshold.

### Faults
Any I/O fault, or a fault during the door move, stops both motors and runs the door reverse to close. Relay state is not assumed after a failed write. The banner shows the fault.

## Relays and channels
- N4D8B08 channel 1: shredder (unchanged).
- N4D8B08 channel 2: grinder (unchanged).
- N4D8B08 channel 3: door forward (open). Replaces the old "door open" output.
- N4D8B08 channel 4: door reverse (close). **New.**
- The firmware never drives channel 3 and channel 4 together. Before any reversal, both are closed, then the new direction is applied.
- Electrical design (contactors, interlock, wiring, ratings) belongs to the electrical engineer. This plan does not set any rating.

## Settings (new)
- Tare tolerance (g). Default TBD.
- Door partial-open time (ms). Default TBD.
- Door close time (ms). Default TBD.
- The existing discharge time becomes the hold time with the door partly open.

## Unverified
1. **QLST tare register.** The peel command (register `0x0011`, value 1) is from the QLST manual, section 5.3. The manual's register table labels the temporary-tare register unclearly (register 10 or 11). The firmware does not need that register. Confirm the peel on the bench: the weight should read 0 g and the tare must clear at power-up.
2. **Door travel times.** Measure full open and full close on the bench before setting the defaults.
3. **Stop accuracy.** Measure how far the door moves after the timer stops it, and how repeatable that is.
4. **Manual door timer.** A manual door timer setting is added. The owner will set its value later.

## Proposed phases
1. Verify the QLST tare register and bench-measure the door travel.
2. Firmware: tare state and banner, tolerance setting, tare on boot, KO long press.
3. Firmware: forward and reverse channels, interlock, timed door states, close on fault.
4. Host tests for the sequence, the interlock, the tolerance refusal, and the fault close.
5. Bench: sequence with the motors disconnected, then with motors connected (bench checklist section 4).
