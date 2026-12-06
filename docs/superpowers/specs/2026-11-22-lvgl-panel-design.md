# LVGL panel design

The operator panel keeps the tested screen machine and replaces the fixed-coordinate labels with LVGL widgets. A batch starts only from the square button.

## Decisions

- Screen logic in `ui_logic` decides the page, the selected row, edit arming, and every machine command. Host tests cover that logic. The HMI task does not decide that a press is legal.
- LVGL draws the decision. The selected row is a highlighted widget. LVGL focus groups are not used.
- The encoder knob turns to move, presses to confirm, and holds to go back one page.
- The square button is GPIO 6 (`KO`), active low. It is the batch start key. It does nothing on any page except Run.
- A batch never starts by itself. After a batch, the weight must fall below the reset threshold and become stable before another start is accepted. Start is then accepted only in idle, only when the weight is at or above the target and stable.
- During a running batch the menu still opens. Settings and Diagnostics can be viewed. Settings cannot be edited or saved. Manual stays closed. A hold on Run asks to stop.
- An I/O timeout still forces the outputs off and latches the fault. The menu still opens. The square button cannot start a batch, and Manual stays closed, until the link is healthy and the fault is acknowledged from Run.
- Acknowledge is a press of the knob on Run, and only when the link is healthy. Until then, that press opens the menu. The square button never acknowledges.

## Pages

The glass is 320 by 240. The background is `#121212`. Body text is `#E0E0E0`. The selected row is `#1E88E5` with white text. A row that cannot be chosen is `#666666`. The weight uses Montserrat 28. Titles use Montserrat 20. Rows use Montserrat 14.

Run, top to bottom:

- State name (`Idle`, `Weight check`, and the existing state names).
- Weight, large. `--` when there is no sample.
- Target, and `Stable` or `Unstable`.
- Shredder, Grinder, and Door command, each `On`/`Off` or `Open`/`Close`.
- `Scale OK` / `Scale lost` / `Scale stale` / `Scale --`, and `I/O OK` / `I/O lost` / `I/O --`.
- Banner, red: `I/O link lost`, `Scale lost during batch`, `Settings reset to defaults`, `Settings were not saved`. Lines that are not active are absent.

Menu rows: Settings, Manual, Diagnostics. Manual is grey when the machine is not idle.

Settings shows nine rows in a window, including the twelve fields, Save, and Back. An armed field has a trailing `*`. While editing is not allowed, the `*` never appears and Save does nothing.

Diagnostics shows the same ten lines the panel shows today: scale text and weight, I/O text, state, fault, slave ids, baud, scale register, decode, last scale status, last I/O status.

Stop batch has Stop and Cancel. Enable manual has Enable and Cancel. Manual has Shredder, Grinder, Door command, and Back.

## Gestures

Turning the knob moves the selected row. On Settings, while a field is armed and editing is allowed, turning changes that field by its existing step and keeps the value valid. Turning on Run does nothing.

A press:

- Run, fault latched, link healthy: acknowledge, stay on Run.
- Run, any other case: open the menu on Settings.
- Menu, Settings: open Settings.
- Menu, Manual: open the confirm page only when the machine is idle. Otherwise stay on the menu.
- Menu, Diagnostics: open Diagnostics.
- Settings, a field, and the machine is idle: arm or disarm editing.
- Settings, Save, and the machine is idle: request the existing NVS save.
- Settings, Back: throw away the unsaved edit and return to the menu.
- Settings, when the machine is not idle: a field press and Save do nothing. Back still returns to the menu.
- Diagnostics: return to the menu.
- Stop, Stop: confirmed stop, then Run. Stop, Cancel: Run, batch continues.
- Manual confirm, Enable: enter manual and open the manual page. Cancel: menu.
- Manual: the existing toggle and Back behavior. Back and a rejected manual press leave manual and return to Run.

A hold:

- Run, while the state is weight check through motor run-on: open Stop batch.
- Run, otherwise: nothing.
- Menu: Run.
- Settings: throw away the unsaved edit and return to the menu.
- Diagnostics: menu.
- Stop batch: Run, without stopping.
- Manual confirm: menu.
- Manual: exit manual, outputs commanded off by that exit, and return to Run.

## Start command

`CMD_START` is a new operator command. The screen logic emits it only for a square-button press that occurs while the page is Run. The core accepts it only in `MACHINE_IDLE`, only when `batch_armed` is already true, and only when the existing `batch_ready` condition is true. It then enters weight validation and copies the cycle settings, as a start does today.

The idle state no longer starts a batch because `start_allowed` is true. That flag remains on the step function so the control task does not change signature, and the core ignores it for starting.

The square button is debounced for 20 ms, active low. One press produces one start event when the level becomes pressed. It does not repeat while held. It cannot acknowledge a fault.

## Files

- `main/ui/ui_logic.c` owns gestures and `CMD_START`.
- `main/ui/start_button.c` owns the 20 ms press debounce. It has no ESP-IDF dependency.
- `main/machine/machine_core.c` accepts `CMD_START` and stops auto-start.
- `main/device/profile.c` gains the start pin: GPIO 6, active low.
- `main/hmi/encoder_hw.c` reads that pin.
- `main/hmi/ui_view.c` is the only new LVGL widget tree. `main/hmi/hmi_task.c` keeps the task loop, the encoder feed, the save request, and calls the view to paint.
- `sdkconfig.defaults` enables Montserrat 28.

## Tests

Host tests cover the new core start rule, the gesture table above, and the start-button debounce. The LVGL tree is not compiled into the host tests. The firmware build is the check that the widgets compile and link.
