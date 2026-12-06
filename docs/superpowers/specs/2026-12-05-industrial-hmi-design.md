# Industrial HMI

The 320 by 240 panel is a dark industrial HMI. `ui_logic` decides every screen and command. LVGL only draws. The knob is not an LVGL focus group. Panel rotation, color inversion, and the encoder phase cross stay as they are.

## Cycle

A batch starts only from the green button, and only when the machine is idle, armed, and the weight is ready.

1. Open the door and wait for the latched door-open time. Both motors stay off.
2. Turn the shredder and the grinder on together. Leave the door open.
3. When the bin is empty, command the door closed and start both run-on timers together. Empty is the existing rearm rule: a valid sample, stable, and strictly below the reset threshold. A lost or stale scale is never empty. The motors keep running and the panel shows a yellow scale warning.
4. Turn each motor off when its own run-on time elapses. The cycle is complete only after both motors are off and the door-close time has elapsed.

The grinder-startup, shredder-startup, and discharge timers are not part of this cycle. They remain in the 54-byte NVS record. The panel does not show them.

A red press during this cycle turns every output off and disarms. The status reads Stopped until the machine arms again. Boot does not read Stopped. The hardware emergency stop stays off the ESP32.

After the cycle, the machine returns to idle and arms immediately when the bin is still empty. The panel keeps reading Cycle complete until the weight rises to the reset threshold.

## Controls

Green is N4D8B08 input 1, holding register `0x0081`. Red is input 2, register `0x0082`. The read is function `0x03`. A value of `0x0001` means pressed. Coil writes for the shredder, grinder, and door do not change. The firmware does not write register `0x00FD`. The module's input-to-output relationship must be unrelated before these buttons are used.

The Modbus poll reads the two registers once per 100 ms poll. A press is two consecutive on readings of a new poll. It fires once and does not repeat while held. A failed input read does not invent a press. If the I/O link is down, the outputs are already off.

- Green sends start only from the dashboard or Auto. The core still rejects it unless idle, armed, and ready.
- Red sends stop during open, process, or finish. During manual it exits manual and forces the outputs off. It never clears a fault.
- KO, GPIO 6, confirms the selected row. It does not start or stop.
- A knob press on the dashboard opens Auto, Manual, and Settings. A knob press on any other screen returns to the dashboard and discards an unsaved settings edit. From Manual that press also exits manual. A long press does nothing.

Manual is grey unless the machine is idle, including during a fault. Settings can be opened during a batch or a fault. A field or Save changes something only while idle. While faulted, Clear fault is the first menu row and stays grey until the link is healthy. KO then clears the fault and returns to the dashboard.

## Screens

Background `#121212`. Primary text is white. Secondary text is gray. Green means ready or running. Red means stop, alarm, or fault. Yellow means a warning. Fonts are Montserrat 28, 20, and 14. There is no animation, no touch, and no blocking popup.

- Dashboard: title, state, large weight in kg, target, and a progress bar clamped at 100 percent. The instruction band says Press start only when a green press would be accepted. Otherwise it says Add fish, Settling, Empty the bin, No scale, I/O link lost, Open the menu to clear, Stopped, or Cycle complete.
- Auto: the same weight, plus the steps Weigh, Open, Process, Finish, and Complete. The active step is green. A finished step is a dimmer green. A future step is dark gray.
- Manual: Shredder, Grinder, and Door. Each shows On/Off or Open/Close and the configured time as text. KO toggles the output. There is no limit-switch state and no third door command.
- Settings: Batch, Process, and System. Batch is target, minimum batch, tolerance, stable time, and reset threshold. Process is door open, door close, shredder run-on, and grinder run-on. System is the diagnostics already on the panel: scale link, I/O link, slave ids, baud, and the last Modbus results.

Start and stop never open a confirm dialog. A rejected edit does not change the value. Settings saved and a scale loss use a short banner.
