# LVGL Panel Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the fixed-label panel with LVGL widgets and start a batch only from the square button.

**Architecture:** `ui_logic` remains the tested source of screen, selection, and commands. `machine_core` starts a batch only on `CMD_START` while idle, armed, and weight-ready. `ui_view` paints that decision with LVGL widgets and does not own focus. The square button on GPIO 6 is debounced in plain C and ignored off the Run page.

**Tech Stack:** C11, ESP-IDF 6.1, LVGL 9.5.0, host CTest with the existing `test/host` harness.

## Global Constraints

- ESP-IDF `>=6.1.0,<6.2.0`, build system v1, target `esp32s3`, build directory `build/idf`.
- LVGL 9.5.0. The HMI task is the only caller of `lv_timer_handler`. Do not add `esp_lvgl_port`.
- Do not use an LVGL focus group or keypad indev. Selection comes from `ui_model_t.row`.
- Integer grams inside the core. One operator command per step. At most one state transition per `machine_core_step` call.
- Host tests compile without ESP-IDF headers. Do not put `ui_view.c`, `display.c`, or `encoder_hw.c` into `test/host/CMakeLists.txt`.
- Panel is the ST7789 already initialized in `main/hmi/display.c`. Do not change rotation, color inversion, or the encoder phase cross in this work.
- Outputs stay off on fault. Acknowledge still requires `io_ok` inside `machine_core_step`.

---

### Task 1: Start command replaces automatic start

**Files:**
- Modify: `main/machine/machine.h`
- Modify: `main/machine/machine_core.c`
- Modify: `test/host/test_machine_core.c`

**Interfaces:**
- Consumes: existing `machine_core_step`, `batch_ready`, `rearm_ready`, `begin_validation`
- Produces: `CMD_START` in `operator_cmd_t`. Idle starts only when `command->type == CMD_START` and `batch_armed` and `batch_ready`. `start_allowed` does not start a batch.

- [ ] **Step 1: Write the failing test**

In `test/host/test_machine_core.c`, add:

```c
static const operator_event_t START_CMD = {CMD_START, false};

static void test_ready_weight_does_not_start_without_button(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    EXPECT(st(&core)->stable);
    EXPECT(st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.grinder);
}

static void test_start_command_begins_cycle_when_ready(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    once(&core, &now, 26400, true, true, false, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_WEIGHT_VALIDATION);
    EXPECT_EQ_INT(st(&core)->trigger_weight_g, 26400);
}

static void test_start_command_ignored_until_armed(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    once(&core, &now, 26400, true, true, true, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->batch_armed);
}

static void test_start_command_ignored_during_fault(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    once(&core, &now, 100, true, false, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    once(&core, &now, 26400, true, true, true, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT(!st(&core)->outputs.grinder);
}
```

Call all four from `main()` before the process-return line. In `test_overshoot_runs_one_cycle`, after the 26400 feed and before the `MACHINE_WEIGHT_VALIDATION` expectation, add:

```c
once(&core, &now, 26400, true, true, false, &START_CMD);
```

Search the file for other feeds that expect a leave from `MACHINE_IDLE` while `start_allowed` is true and the command is NULL. Give each of those the same `once(..., &START_CMD)` after the weight has been stable at or above target for 2000 ms. Do not send `CMD_START` on the steps that advance timers after weight validation.

- [ ] **Step 2: Run the test to verify it fails**

Run: `cmake -S test/host -B build/host -G Ninja -DCMAKE_C_COMPILER=gcc`

If `gcc` is not on `PATH`, use the full path of the host GCC that already builds this tree.

Then: `cmake --build build/host --target test_machine_core`

Expected: compile error, `CMD_START` is undeclared.

- [ ] **Step 3: Implement**

In `main/machine/machine.h`, add `CMD_START` after `CMD_NONE`:

```c
typedef enum {
    CMD_NONE = 0,
    CMD_START,
    CMD_ACK_FAULT,
    CMD_STOP_CONFIRMED,
    CMD_ENTER_MANUAL,
    CMD_EXIT_MANUAL,
    CMD_SET_SHREDDER,
    CMD_SET_GRINDER,
    CMD_SET_DOOR
} operator_cmd_t;
```

In `machine_core_step`, replace the idle arm/start block with:

```c
case MACHINE_IDLE:
    if (!core->status.batch_armed && rearm_ready(core, scale)) {
        core->status.batch_armed = true;
        core->status.scale_warning = false;
        clear_window(core);
    } else if (command->type == CMD_START && core->status.batch_armed &&
               batch_ready(core, scale)) {
        begin_validation(core, now_ms);
    }
    break;
```

Leave the `start_allowed` parameter in the signature and do not read it. The fault branch already returns before this switch when `!io_ok`, and a fault state returns without handling `CMD_START`.

- [ ] **Step 4: Run the test to verify it passes**

Run: `cmake --build build/host --target test_machine_core && build/host/test_machine_core`

Expected: process exit 0 and no `FAIL` lines.

- [ ] **Step 5: Commit**

```bash
git add main/machine/machine.h main/machine/machine_core.c test/host/test_machine_core.c
git commit -m "Start a batch only from an explicit start command."
```

### Task 2: Gestures, acknowledge, and the start event

**Files:**
- Modify: `main/ui/ui_logic.h`
- Modify: `main/ui/ui_logic.c`
- Modify: `test/host/test_ui_logic.c`

**Interfaces:**
- Consumes: `CMD_START`, `ui_screen_t`, `enc_event_t`
- Produces:
  - `ui_view_t.link_ok`
  - `void ui_on_start(ui_model_t *ui, const ui_view_t *view, operator_event_t *command)`
  - `bool ui_settings_editable(machine_state_t state)` returns true only for `MACHINE_IDLE`
  - `bool ui_manual_allowed(machine_state_t state)` returns true only for `MACHINE_IDLE`

- [ ] **Step 1: Write the failing tests**

Extend `send()` so every view sets `view.link_ok` from a new parameter. Default the existing call sites to `false` except tests that already mean "the link is up" only where noted below.

Add:

```c
static operator_event_t send_start(ui_model_t *ui, machine_state_t state) {
    ui_view_t view = {.state = state, .link_ok = true};
    view.settings = machine_settings_defaults();
    operator_event_t cmd = {CMD_STOP_CONFIRMED, true};
    ui_on_start(ui, &view, &cmd);
    return cmd;
}

static void test_start_only_on_run(void) {
    ui_model_t ui;
    new_ui(&ui);
    operator_event_t cmd = send_start(&ui, MACHINE_IDLE);
    EXPECT_EQ_INT(cmd.type, CMD_START);
    send(&ui, MACHINE_IDLE, false, LONG_PRESS);
    cmd = send_start(&ui, MACHINE_IDLE);
    EXPECT_EQ_INT(cmd.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
}

static void test_fault_press_opens_menu_until_link_returns(void) {
    ui_model_t ui;
    new_ui(&ui);
    operator_event_t cmd = send(&ui, MACHINE_FAULT, false, SHORT_PRESS);
    EXPECT_EQ_INT(cmd.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
}

static void test_fault_press_acknowledges_when_link_is_healthy(void) {
    ui_model_t ui;
    new_ui(&ui);
    operator_event_t cmd = send(&ui, MACHINE_FAULT, true, SHORT_PRESS);
    EXPECT_EQ_INT(cmd.type, CMD_ACK_FAULT);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MAIN);
}

static void test_hold_on_run_during_batch_asks_to_stop(void) {
    ui_model_t ui;
    new_ui(&ui);
    operator_event_t cmd = send(&ui, MACHINE_DISCHARGING, true, LONG_PRESS);
    EXPECT_EQ_INT(cmd.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_STOP_CONFIRM);
}

static void test_hold_on_menu_returns_to_run(void) {
    ui_model_t ui;
    new_ui(&ui);
    send(&ui, MACHINE_IDLE, true, SHORT_PRESS);
    operator_event_t cmd = send(&ui, MACHINE_IDLE, true, LONG_PRESS);
    EXPECT_EQ_INT(cmd.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MAIN);
}

static void test_settings_open_during_batch_but_do_not_edit(void) {
    ui_model_t ui;
    new_ui(&ui);
    send(&ui, MACHINE_DISCHARGING, true, SHORT_PRESS);
    operator_event_t cmd = send(&ui, MACHINE_DISCHARGING, true, SHORT_PRESS);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_SETTINGS);
    int32_t before = ui.settings.target_g;
    send(&ui, MACHINE_DISCHARGING, true, SHORT_PRESS);
    EXPECT_EQ_INT(ui.editing, 0);
    send(&ui, MACHINE_DISCHARGING, true, rotate(1));
    EXPECT_EQ_INT(ui.settings.target_g, before);
    EXPECT_EQ_INT(cmd.type, CMD_NONE);
}

static void test_manual_stays_closed_during_batch_and_fault(void) {
    ui_model_t ui;
    new_ui(&ui);
    send(&ui, MACHINE_IDLE, true, SHORT_PRESS);
    send(&ui, MACHINE_DISCHARGING, true, rotate(1));
    operator_event_t cmd = send(&ui, MACHINE_DISCHARGING, true, SHORT_PRESS);
    EXPECT_EQ_INT(cmd.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
    new_ui(&ui);
    send(&ui, MACHINE_FAULT, false, SHORT_PRESS);
    send(&ui, MACHINE_FAULT, false, rotate(1));
    cmd = send(&ui, MACHINE_FAULT, true, SHORT_PRESS);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
}
```

Update `test_fault` so a fault press with `link_ok == false` opens the menu and does not acknowledge. Keep the manual-screen fault test: a short press there still acknowledges, clears the manual flags, and returns to Run.

- [ ] **Step 2: Run the test to verify it fails**

Run: `cmake --build build/host --target test_ui_logic`

Expected: compile error, `ui_on_start` or `link_ok` is missing.

- [ ] **Step 3: Implement**

Add to `ui_view_t`:

```c
bool link_ok;
```

Add the two predicates and:

```c
void ui_on_start(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    command->type = CMD_NONE;
    command->level = false;
    if (ui->screen == UI_SCREEN_MAIN) {
        command->type = CMD_START;
    }
    (void)view;
}
```

`ui_settings_editable` is `state == MACHINE_IDLE`. `ui_manual_allowed` is `state == MACHINE_IDLE`.

In `ui_on_encoder`:

- On Run, short press, `view->state == MACHINE_FAULT && view->link_ok`: `CMD_ACK_FAULT`, clear manual flags, stay on Run, return.
- On Run, short press, otherwise: open the menu at Settings, `CMD_NONE`.
- On Run, long press, state is one of weight check, start grinder, start shredder, open door, discharging, close door, or motor run-on: open Stop batch. Otherwise ignore the hold.
- Long press from Menu goes to Run. From Settings, discard `ui->settings` back to `ui->saved` and go to the menu. From Diagnostics, go to the menu. From Stop batch, go to Run with `CMD_NONE`. From Manual confirm, go to the menu. From Manual, `CMD_EXIT_MANUAL`, clear manual flags, go to Run.
- Settings can be opened from the menu for every state except `MACHINE_MANUAL`.
- A field press toggles `editing` only when `ui_settings_editable(state)`. Rotate edits the armed field only in that same case. Save sets `save_requested` only in that same case.
- Manual confirm is entered only when `ui_manual_allowed(state)`.

Do not emit `CMD_START` from the encoder.

- [ ] **Step 4: Run the test to verify it passes**

Run: `cmake --build build/host --target test_ui_logic && build/host/test_ui_logic`

Expected: exit 0 and no `FAIL` lines. Then `ctest --test-dir build/host --output-on-failure`. Expected: every existing host test passes.

- [ ] **Step 5: Commit**

```bash
git add main/ui/ui_logic.h main/ui/ui_logic.c test/host/test_ui_logic.c
git commit -m "Drive the panel from knob gestures and a separate start event."
```

### Task 3: Debounce the square button

**Files:**
- Create: `main/ui/start_button.h`
- Create: `main/ui/start_button.c`
- Create: `test/host/test_start_button.c`
- Modify: `test/host/CMakeLists.txt`

**Interfaces:**
- Consumes: nothing from later tasks
- Produces:

```c
typedef struct {
    bool have_baseline;
    bool down;
    bool pending;
    bool pending_down;
    uint32_t pending_ms;
} start_button_t;

void start_button_init(start_button_t *button);
/* level_high is the raw GPIO level. Active low: pressed when level_high is 0.
 * Returns true once when the debounced state becomes pressed. No repeat while held. */
bool start_button_step(start_button_t *button, uint32_t now_ms, uint8_t level_high);
```

- [ ] **Step 1: Write the failing test**

```c
#include "test_harness.h"
#include "ui/start_button.h"

int g_failures = 0;

static void test_press_after_20ms_fires_once(void) {
    start_button_t button;
    start_button_init(&button);
    EXPECT(!start_button_step(&button, 0, 1));
    EXPECT(!start_button_step(&button, 10, 0));
    EXPECT(!start_button_step(&button, 29, 0));
    EXPECT(start_button_step(&button, 30, 0));
    EXPECT(!start_button_step(&button, 40, 0));
    EXPECT(!start_button_step(&button, 100, 0));
}

static void test_bounce_shorter_than_20ms_does_not_fire(void) {
    start_button_t button;
    start_button_init(&button);
    start_button_step(&button, 0, 1);
    start_button_step(&button, 5, 0);
    EXPECT(!start_button_step(&button, 20, 1));
    EXPECT(!start_button_step(&button, 50, 1));
}

static void test_second_press_fires_again(void) {
    start_button_t button;
    start_button_init(&button);
    start_button_step(&button, 0, 1);
    start_button_step(&button, 20, 0);
    EXPECT(start_button_step(&button, 40, 0));
    start_button_step(&button, 50, 1);
    EXPECT(!start_button_step(&button, 69, 0));
    EXPECT(start_button_step(&button, 90, 0));
}

int main(void) {
    test_press_after_20ms_fires_once();
    test_bounce_shorter_than_20ms_does_not_fire();
    test_second_press_fires_again();
    return g_failures == 0 ? 0 : 1;
}
```

Add `add_host_test(test_start_button)` and add both new `.c` files to `firmware_host` (`start_button.c` only).

- [ ] **Step 2: Run the test to verify it fails**

Run: `cmake -S test/host -B build/host -G Ninja -DCMAKE_C_COMPILER=gcc && cmake --build build/host --target test_start_button`

Expected: compile error, `start_button.h` is missing.

- [ ] **Step 3: Implement**

The first sample is a baseline and returns false. A level must differ from the debounced `down` state for 20 ms before it is accepted. `down` true means pressed, which is `level_high == 0`. Return true only on the sample that changes `down` from false to true. Wrap `now_ms` with unsigned subtraction.

- [ ] **Step 4: Run the test to verify it passes**

Run: `build/host/test_start_button`

Expected: exit 0.

- [ ] **Step 5: Commit**

```bash
git add main/ui/start_button.h main/ui/start_button.c test/host/test_start_button.c test/host/CMakeLists.txt
git commit -m "Debounce the square start button in plain C."
```

### Task 4: Read GPIO 6 and feed start into the core

**Files:**
- Modify: `main/device/profile.h`
- Modify: `main/device/profile.c`
- Modify: `test/host/test_scale_decode.c`
- Modify: `main/hmi/encoder_hw.h`
- Modify: `main/hmi/encoder_hw.c`
- Modify: `main/hmi/hmi_task.c`
- Modify: `main/CMakeLists.txt`
- Modify: `docs/controller-wiring.md`

**Interfaces:**
- Consumes: `start_button_step`, `ui_on_start`, `CMD_START`
- Produces: `encoder_hw_start_level()` returns the raw GPIO level, 1 when high. `profile_encoder_t.start_pin` is 6 and `start_active_low` is true.

- [ ] **Step 1: Write the failing profile assertion**

In `test_profile`, after the switch pin assertions:

```c
EXPECT_EQ_INT(p->encoder.start_pin, 6);
EXPECT(p->encoder.start_active_low);
```

- [ ] **Step 2: Run the test to verify it fails**

Run: `cmake --build build/host --target test_scale_decode && build/host/test_scale_decode`

Expected: compile error, `start_pin` is not a member.

- [ ] **Step 3: Implement the pin, the GPIO read, and the task feed**

Add the two fields to `profile_encoder_t` and set them in `profile.c`.

In `encoder_hw_init`, configure `start_pin` as an input with pull-up, no interrupt. Add:

```c
uint8_t encoder_hw_start_level(void) {
    return (uint8_t)gpio_get_level(device_profile()->encoder.start_pin);
}
```

In `hmi_task`, include `ui/start_button.h`. Initialize a `start_button_t` next to the encoder decoder. Each loop, after the encoder feed:

```c
ui_view_t view = {.state = status_bus_get_machine().state, .link_ok = status_bus_get_io().link_ok};
view.settings = status_bus_get_settings();
if (start_button_step(&start, now, encoder_hw_start_level())) {
    operator_event_t command = {CMD_NONE, false};
    ui_on_start(&ui, &view, &command);
    if (command.type != CMD_NONE) {
        status_bus_send_command(&command);
    }
}
```

Add `ui/start_button.c` to `main/CMakeLists.txt` `SRCS`.

In `docs/controller-wiring.md`, change the KO row so GPIO 6 is the batch start key, active low, and it starts a batch only on the Run page when the weight is ready. Remove the sentence that says the firmware does not read it.

- [ ] **Step 4: Run the profile test**

Run: `cmake --build build/host --target test_scale_decode && build/host/test_scale_decode`

Expected: exit 0.

- [ ] **Step 5: Commit**

```bash
git add main/device/profile.h main/device/profile.c main/hmi/encoder_hw.h main/hmi/encoder_hw.c main/hmi/hmi_task.c main/CMakeLists.txt test/host/test_scale_decode.c docs/controller-wiring.md
git commit -m "Read the square button as the batch start key."
```

### Task 5: Paint the pages with LVGL widgets

**Files:**
- Create: `main/hmi/ui_view.h`
- Create: `main/hmi/ui_view.c`
- Modify: `main/hmi/hmi_task.c`
- Modify: `main/CMakeLists.txt`
- Modify: `sdkconfig.defaults`
- Modify: `README.md`

**Interfaces:**
- Consumes: `ui_model_t`, `ui_view_t`, `ui_settings_editable`, `ui_manual_allowed`, `ui_format_weight`, `ui_format_time`, `ui_setting_label`, machine and snapshot types already used by `hmi_task`
- Produces:

```c
void ui_view_init(void);
void ui_view_render(const ui_model_t *ui, const machine_status_t *machine,
                    const scale_snapshot_t *scale, const io_snapshot_t *io, uint32_t now_ms);
```

- [ ] **Step 1: Enable the weight font**

Add `CONFIG_LV_FONT_MONTSERRAT_28=y` to `sdkconfig.defaults` next to the existing Montserrat lines.

- [ ] **Step 2: Add the view and move painting out of the task**

`ui_view_init` calls `lv_theme_default_init` with a dark theme (`dark` true), primary `#1E88E5`, then builds one full-screen flex column per page on `lv_screen_active`. Every page starts hidden. Pages:

- Run: state label (Montserrat 20), weight label (Montserrat 28), a row with target and stable, a row with shredder, grinder, and door, a row with scale and I/O, a red banner label. No scroll.
- Menu, Stop, Manual confirm, Manual, Diagnostics, Settings: a title plus one label per visible row inside a flex column. Settings allocates 9 row labels. Gap between rows is 2 px. Horizontal padding is 8 px.
- Apply a selected style when the label's index equals `ui->row`: background `#1E88E5`, text white, radius 4. Otherwise background transparent and text `#E0E0E0`. The Manual row uses text `#666666` when `!ui_manual_allowed(machine->state)`.
- An armed settings field appends ` *` to the value text only when `ui->editing` is true.
- Copy the existing scale-link and I/O-link strings from `hmi_task.c` into `ui_view.c`. Delete the label constructors, the `>` prefix, and the old `render` switch from `hmi_task.c`. Keep `build_ui` from running. Call `ui_view_init` once before the loop and `ui_view_render` where `render` is called now.
- Show only the container for `ui->screen`. There is no separate fault page. The Run banner includes `I/O link lost` when `machine->state == MACHINE_FAULT`.

Add `hmi/ui_view.c` to `main/CMakeLists.txt`.

- [ ] **Step 3: Build the firmware**

Run: `idf.py -B build/idf build` from an ESP-IDF 6.1 shell.

Expected: `Project build complete` and no error from `ui_view.c`.

- [ ] **Step 4: Update the operator sentences in the README**

Replace the operator-panel paragraph so it says: the knob moves and confirms, a hold goes back, and the square button starts a batch only on Run when the weight is ready. The batch does not start by itself.

- [ ] **Step 5: Commit**

```bash
git add main/hmi/ui_view.h main/hmi/ui_view.c main/hmi/hmi_task.c main/CMakeLists.txt sdkconfig.defaults README.md
git commit -m "Draw the operator panel with LVGL widgets."
```

## Self-review

- Spec coverage: Task 1 is the start rule and the reset-threshold arm. Task 2 is the gesture table, acknowledge, view-only settings, and closed Manual. Task 3 is the 20 ms start debounce. Task 4 is GPIO 6 and the wiring sentence. Task 5 is the page layout, fonts, and the removal of the label canvas.
- `CMD_START` is defined in Task 1 and consumed unchanged in Tasks 2 and 4.
- `ui_on_start`, `link_ok`, `ui_settings_editable`, and `ui_manual_allowed` are defined in Task 2 and consumed by name in Tasks 4 and 5.
- The LVGL tree is intentionally absent from the host library.
