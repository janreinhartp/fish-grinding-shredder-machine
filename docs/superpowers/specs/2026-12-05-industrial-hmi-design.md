# Industrial HMI

The 320 by 240 panel is a dark industrial HMI. `ui_logic` decides every screen and command. LVGL only draws. The knob is not an LVGL focus group. Panel rotation, color inversion, and the encoder phase cross stay as they are.

## Cycle

A batch starts only from the green button, and only when the machine is idle, armed, and the weight is ready.

1. Open the door and wait for the latched door-open time. Both motors stay off.
2. Turn the shredder and the grinder on together. Leave the door open.
3. When the bin reads empty before the latched maximum discharge time, command the door closed and start both run-on timers together. Empty is the existing rearm rule: a valid sample, stable, and strictly below the reset threshold. A lost or stale scale is never empty. While time remains, the motors keep running and the panel shows a yellow scale warning.
4. If `discharge_ms` elapses first, the machine faults with cause discharge timeout. The shredder, the grinder, and the door all go off, and the batch is not armed. The time is the value latched in `core->cycle` when the batch started. A settings edit during the batch does not change it. Default is 10000 ms. The shortest value is 1000 ms, both on the panel and in `machine_settings_valid`. A stored record below that fails validation and the defaults load. This is a process fault. The hardwired emergency stop and the motor overloads are unchanged and do not use this timer.
5. Turn each motor off when its own run-on time elapses. The cycle is complete only after both motors are off and the door-close time has elapsed.

The grinder-startup and shredder-startup timers are not part of this cycle. They remain in the 54-byte NVS record, and the panel does not show them. `discharge_ms` is the maximum discharge time. The record layout and version do not change.

A red press during this cycle turns every output off and disarms. The status reads Stopped until the machine arms again. Boot does not read Stopped. The hardware emergency stop stays off the ESP32.

After the cycle, the machine returns to idle and arms immediately when the bin is still empty. The panel keeps reading Cycle complete until the weight rises to the reset threshold.

## Controls

Green is N4D8B08 input 1, holding register `0x0081`. Red is input 2, register `0x0082`. The read is function `0x03`. A value of `0x0001` means pressed. Coil writes for the shredder, grinder, and door do not change. The firmware reads register `0x00FD` at boot and when the I/O link returns, and never writes `0x00FD` or `0x00FE`. If the value is not unrelated (`0x0000`), the machine faults (`I/O relay mode`) and green, red, and Start do nothing until a later read is ok. A failed read is an I/O link fault. Clear that fault only after the module is set back to `0x0000` by hand and then power-cycled or reconnected. This is a guard. The hardwired emergency stop and the motor overloads are unchanged.

The Modbus poll reads the two registers once per 100 ms poll. A press is two consecutive on readings of a new poll. It fires once and does not repeat while held. A failed input read does not invent a press. If the I/O link is down, the outputs are already off.

- Green sends start only from the dashboard or Auto. The core still rejects it unless idle, armed, and ready.
- Red sends stop during open, process, or finish. During manual it exits manual and forces the outputs off. It never clears a fault.
- KO, GPIO 6, confirms the selected row. It does not start or stop.
- A knob press on the dashboard opens Auto, Manual, and Settings. A knob press on any other screen returns to the dashboard and discards an unsaved settings edit. From Manual that press also exits manual. A long press does nothing.

Manual is grey unless the machine is idle, including during a fault. Settings can be opened during a batch or a fault. A field or Save changes something only while idle. While faulted, Clear fault is the first menu row and stays grey until the link is healthy. That rule is the same for an I/O link fault and a discharge timeout. A relationship fault stays grey until the link is healthy and the last `0x00FD` read is `0x0000`. KO then clears the fault and returns to the dashboard. The machine is idle and arms again only when the bin reads empty and stable.

## Screens

Background `#121212`. Primary text is white. Secondary text is gray. Green means ready or running. Red means stop, alarm, or fault. Yellow means a warning. Fonts are Montserrat 28, 20, and 14. There is no animation, no touch, and no blocking popup.

- Dashboard: title, state, large weight in kg, target, and a progress bar clamped at 100 percent. While a fault is latched, the state line names the cause: `Discharge timeout`, `I/O link`, or `I/O relay mode`, in red. The instruction band says Press start only when a green press would be accepted. Otherwise it says Add fish, Settling, Empty the bin, No scale, I/O link lost, Open the menu to clear, Stopped, or Cycle complete. With the link down, the band says I/O link lost. With the link healthy, the band says Open the menu to clear.
- Auto: the same weight, plus the steps Weigh, Open, Process, Finish, and Complete. The active step is green. A finished step is a dimmer green. A future step is dark gray.
- Manual: Shredder, Grinder, and Door. Each shows On/Off or Open/Close and the configured time as text. KO toggles the output. There is no limit-switch state and no third door command.
- Settings: Batch, Process, and System. Batch is target, minimum batch, tolerance, stable time, and reset threshold. Process is door open, max discharge, door close, shredder run-on, and grinder run-on. Max discharge is `discharge_ms`, shown in seconds like the other timers. The knob stops at 1.0 s. System is the diagnostics already on the panel: scale link, I/O link, slave ids, baud, the last Modbus results, and the last `0x00FD` value (`--` until a read succeeds).

Start and stop never open a confirm dialog. A rejected edit does not change the value. Settings saved and a scale loss use a short banner.
