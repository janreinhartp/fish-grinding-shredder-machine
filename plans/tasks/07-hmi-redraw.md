# Task 07: stop the HMI redrawing unchanged widgets

Implementer brief. Owner asked for this on 2026-12-11, after the tare work. The screen flickers because the display is redrawn about 100 times a second.

## Problem
- `hmi_task.c` runs the display loop every `HMI_PERIOD_MS` (10 ms). Each pass calls `ui_view_render` and then `lv_timer_handler`.
- `set_text` already skips unchanged text. The style setters do not. `paint_row` and the dashboard colour setters run on every pass.
- In LVGL, every style setter call invalidates the object, even when the value is the same (`lv_obj_refresh_style` → `lv_obj_invalidate`). So unchanged rows and labels are repainted and pushed to the panel on every pass.
- `show_page` and the row visibility already change only when needed, except the row visibility in `render_list` is set on every pass. Check it.

## Required behaviour
1. **Change-only style updates.** For each widget the HMI sets styles on, keep the last value it set (colour, opacity, font) and call the setter only when the new value differs. Put this in one small helper, for example `set_style_color_if_changed`, and use it everywhere `ui_view.c` sets a colour or opacity on each pass.
2. **Row painting only on change.** `paint_row` runs only when the row's selected or disabled state changes, or when the row text changes.
3. **Visibility only on change.** `render_list` sets a row hidden or shown only when the row count changes.
4. **Display rate.** Change `HMI_PERIOD_MS` from 10 to 33 (about 30 frames a second). Do not change the control or Modbus task timing.
5. **No visual changes.** Same colours, sizes, fonts, layout, and text. The UI redesign is a separate task.
6. **Optional diagnostic.** Add an `LV_USE_PERF_MONITOR` build flag, default off, so the owner can measure before and after. Do not turn it on by default.

## Host tests
- Test the change-detection helper. Setting the same value twice reports "no change" the second time. A different value reports "changed".
- Test that the row-paint decision is taken only when selection, disabled state, or text changes.
- The LVGL calls themselves need not be host-tested. Keep the decision logic in plain C so the host build can run it.

## Build
- `ctest --test-dir build/host --output-on-failure` must pass.
- `idf.py -B build/idf build` must succeed.
- Do not flash. Do not commit.

## Docs
- `docs/CHANGELOG.md`: one entry.
- `docs/bench-checklist.md`: a bench item for the flicker check, with a blank measured column.

## Out of scope
- Flashing, committing, and pushing.
- The UI redesign (navigation, text size, look).
- Any change to the machine logic, the Modbus path, or the settings.

## Deliverables
- Report the diff, the host test output, and the build result.
- State how many widgets now skip unchanged updates, and the new display period.
- Say that the flicker check on the panel is still needed.

## Implementer report
- **Result:** done

Change detection lives in plain C (`main/hmi/redraw.c`). `ui_view.c` calls an LVGL setter only when that decision says the value changed. The first pass still paints, because the slots start unknown. `show_page` already toggles hidden only when the flag differs, so it was left as written. Fonts are set once in `make_label`, not on each pass.

**52 widgets** skip an unchanged colour, opacity, or row paint: 37 list rows (menu 4, manual 5, settings 3, batch 8, process 9, system 8), the dashboard state, instruction, and banner (3), the five auto step labels and the auto banner (6), and the six list banners. Five lists show or hide a row only when the visible count changes. The dashboard bar uses the same helper, because `lv_bar_set_value` invalidates even when the percent is unchanged. The display period is **33 ms**. Control and Modbus periods are unchanged.

`HMI_PERF_MONITOR` is the project flag (default n). It selects LVGL's `LV_USE_SYSMON` and `LV_USE_PERF_MONITOR` only when turned on. A second Kconfig symbol named `LV_USE_PERF_MONITOR` would clash with LVGL's own. After this build, `sdkconfig` has `# CONFIG_HMI_PERF_MONITOR is not set` and `# CONFIG_LV_USE_SYSMON is not set`. The overlay is off.

The flicker check on the panel is still needed. Bench row 4.7 has a blank Measured cell.

### Files
- `main/hmi/redraw.h`, `main/hmi/redraw.c` (new)
- `main/hmi/ui_view.c` (gated colours, opacity, row paint, row visibility, bar)
- `main/hmi/hmi_task.c` (`HMI_PERIOD_MS` 33; the other hunks in this file are the earlier tare work)
- `main/CMakeLists.txt`, `test/host/CMakeLists.txt`, `test/host/test_redraw.c`
- `main/Kconfig.projbuild`
- `docs/CHANGELOG.md`, `docs/bench-checklist.md` (row 4.7)

### Host tests
```
100% tests passed, 0 tests failed out of 10
```
`test_redraw` covers the same value twice (no change), a different value (changed), and a row paint only when selection, disabled state, or text changes.

### Firmware build
`idf.py -B build/idf build` completed. `fish_shredder.bin` is `0x9ab70` bytes. Not flashed. Not committed.
