#include "ui/ui_logic.h"

#include <stdio.h>
#include <string.h>

enum { MENU_AUTO = 1, MENU_MANUAL = 2, MENU_SETTINGS = 3 };
enum { MANUAL_SHREDDER = 0, MANUAL_GRINDER, MANUAL_DOOR_FWD, MANUAL_DOOR_REV, MANUAL_BACK, MANUAL_ROWS };
enum { GROUP_BATCH = 0, GROUP_PROCESS, GROUP_SYSTEM, GROUP_ROWS };

typedef struct {
    const char *label;
    size_t offset;
    bool is_signed;
    int64_t min;
    int64_t max;
    int64_t step;
} setting_field_t;

#define FIELD_S(label, name, lo, hi, st) \
    {label, offsetof(machine_settings_t, name), true, (lo), (hi), (st)}
#define FIELD_U(label, name, lo, hi, st) \
    {label, offsetof(machine_settings_t, name), false, (lo), (hi), (st)}

static const setting_field_t FIELDS[UI_SETTING_COUNT] = {
    FIELD_S("Target", target_g, 100, 50000, 100),
    FIELD_S("Minimum batch", minimum_batch_g, 100, 50000, 100),
    FIELD_S("Tolerance", tolerance_g, 10, 2000, 10),
    FIELD_U("Stable time", stable_ms, 500, 30000, 100),
    FIELD_S("Reset threshold", reset_threshold_g, 0, 50000, 100),
    FIELD_U("Grinder startup", grinder_startup_ms, 0, 120000, 100),
    FIELD_U("Shredder startup", shredder_startup_ms, 0, 120000, 100),
    FIELD_U("Door open", door_open_ms, 0, 120000, 100),
    FIELD_U("Max discharge", discharge_ms, 1000, 300000, 100),
    FIELD_U("Door close", door_close_ms, 0, 120000, 100),
    FIELD_U("Shredder run-on", shredder_run_on_ms, 0, 300000, 100),
    FIELD_U("Grinder run-on", grinder_run_on_ms, 0, 300000, 100),
    FIELD_S("Tare tolerance", tare_tolerance_g, 10, 2000, 10),
    FIELD_U("Door manual", door_manual_ms, 0, 120000, 100),
    FIELD_U("Door dead time", door_dead_time_ms, 0, 120000, 100),
};

static const int BATCH_FIELDS[] = {0, 1, 2, 3, 4, 12};
static const int PROCESS_FIELDS[] = {7, 8, 9, 10, 11, 13, 14};

static int64_t field_get(const machine_settings_t *s, const setting_field_t *f) {
    const unsigned char *base = (const unsigned char *)s + f->offset;
    if (f->is_signed) {
        return *(const int32_t *)(const void *)base;
    }
    return *(const uint32_t *)(const void *)base;
}

static void field_set(machine_settings_t *s, const setting_field_t *f, int64_t v) {
    unsigned char *base = (unsigned char *)s + f->offset;
    if (f->is_signed) {
        *(int32_t *)(void *)base = (int32_t)v;
    } else {
        *(uint32_t *)(void *)base = (uint32_t)v;
    }
}

static int wrap_row(int row, int steps, int count) {
    if (count <= 0) {
        return 0;
    }
    int r = (row + steps) % count;
    return r < 0 ? r + count : r;
}

static void go(ui_model_t *ui, ui_screen_t screen, int row) {
    ui->screen = screen;
    ui->row = row;
    ui->editing = false;
}

static void none(operator_event_t *command) {
    command->type = CMD_NONE;
    command->level = false;
}

static void emit(operator_event_t *command, operator_cmd_t type, bool level) {
    command->type = type;
    command->level = level;
}

static void discard_edit(ui_model_t *ui) {
    ui->settings = ui->saved;
    ui->editing = false;
    ui->save_requested = false;
}

static void clear_manual_flags(ui_model_t *ui) {
    ui->manual_shredder = false;
    ui->manual_grinder = false;
    ui->manual_door = false;
}

static bool faulted(const ui_view_t *view) {
    return view->state == MACHINE_FAULT || view->fault != FAULT_NONE;
}

static bool clear_fault_allowed(const ui_view_t *view) {
    if (!faulted(view) || !view->link_ok) {
        return false;
    }
    if (view->fault == FAULT_IO_RELATIONSHIP) {
        return view->relation == IO_RELATION_OK;
    }
    return true;
}

static bool automatic_cycle(machine_state_t state) {
    return state != MACHINE_IDLE && state != MACHINE_MANUAL && state != MACHINE_FAULT &&
           state != MACHINE_TARE_NEEDED;
}

static int menu_count(const ui_view_t *view) {
    return faulted(view) ? 4 : 3;
}

static int menu_action(const ui_view_t *view, int row) {
    return faulted(view) ? row : row + 1;
}

static int group_field_count(ui_screen_t screen) {
    if (screen == UI_SCREEN_BATCH) {
        return (int)(sizeof BATCH_FIELDS / sizeof BATCH_FIELDS[0]);
    }
    if (screen == UI_SCREEN_PROCESS) {
        return (int)(sizeof PROCESS_FIELDS / sizeof PROCESS_FIELDS[0]);
    }
    return 0;
}

static int group_field(ui_screen_t screen, int row) {
    int count = group_field_count(screen);
    if (row < 0 || row >= count) {
        return -1;
    }
    return screen == UI_SCREEN_BATCH ? BATCH_FIELDS[row] : PROCESS_FIELDS[row];
}

static void edit_field(ui_model_t *ui, int field, int steps) {
    if (field < 0 || field >= UI_SETTING_COUNT || steps == 0) {
        return;
    }
    const setting_field_t *f = &FIELDS[field];
    int count = steps < 0 ? -steps : steps;
    int64_t dir = steps < 0 ? -1 : 1;
    for (int i = 0; i < count; i++) {
        machine_settings_t candidate = ui->settings;
        int64_t v = field_get(&candidate, f) + dir * f->step;
        if (v < f->min || v > f->max) {
            continue;
        }
        field_set(&candidate, f, v);
        if (!machine_settings_valid(&candidate)) {
            continue;
        }
        ui->settings = candidate;
    }
}

static void on_rotate(ui_model_t *ui, const ui_view_t *view, int steps) {
    int count = ui_row_count(ui, view);
    if (count <= 0 || steps == 0) {
        return;
    }
    int field = group_field(ui->screen, ui->row);
    if (ui->editing && field >= 0 && ui_settings_editable(view->state)) {
        edit_field(ui, field, steps);
        return;
    }
    ui->editing = false;
    ui->row = wrap_row(ui->row, steps, count);
}

static void leave_to_dashboard(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    bool exit_manual = ui->screen == UI_SCREEN_MANUAL || view->state == MACHINE_MANUAL;
    discard_edit(ui);
    clear_manual_flags(ui);
    go(ui, UI_SCREEN_DASHBOARD, 0);
    if (exit_manual) {
        emit(command, CMD_EXIT_MANUAL, false);
    }
}

static void open_choice(ui_model_t *ui, const ui_view_t *view, int action, operator_event_t *command) {
    if (action == 0) {
        if (clear_fault_allowed(view)) {
            emit(command, CMD_ACK_FAULT, false);
            go(ui, UI_SCREEN_DASHBOARD, 0);
        }
        return;
    }
    if (action == MENU_AUTO) {
        go(ui, UI_SCREEN_AUTO, 0);
        return;
    }
    if (action == MENU_MANUAL) {
        if (!ui_manual_allowed(view->state)) {
            return;
        }
        clear_manual_flags(ui);
        emit(command, CMD_ENTER_MANUAL, false);
        go(ui, UI_SCREEN_MANUAL, 0);
        return;
    }
    if (action == MENU_SETTINGS) {
        go(ui, UI_SCREEN_SETTINGS, 0);
    }
}

static void confirm_manual(ui_model_t *ui, operator_event_t *command) {
    bool *flag = NULL;
    operator_cmd_t type = CMD_NONE;
    if (ui->row == MANUAL_SHREDDER) {
        flag = &ui->manual_shredder;
        type = CMD_SET_SHREDDER;
    } else if (ui->row == MANUAL_GRINDER) {
        flag = &ui->manual_grinder;
        type = CMD_SET_GRINDER;
    } else if (ui->row == MANUAL_DOOR_FWD) {
        emit(command, CMD_DOOR_FORWARD, false);
        return;
    } else if (ui->row == MANUAL_DOOR_REV) {
        emit(command, CMD_DOOR_REVERSE, false);
        return;
    } else if (ui->row == MANUAL_BACK) {
        clear_manual_flags(ui);
        emit(command, CMD_EXIT_MANUAL, false);
        go(ui, UI_SCREEN_DASHBOARD, 0);
        return;
    }
    if (flag == NULL) {
        return;
    }
    *flag = !*flag;
    emit(command, type, *flag);
}

static void confirm_editor(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    (void)command;
    int fields = group_field_count(ui->screen);
    if (ui->row < fields) {
        if (ui_settings_editable(view->state)) {
            ui->editing = !ui->editing;
        }
        return;
    }
    if (ui->row == fields) {
        if (ui_settings_editable(view->state)) {
            ui->save_requested = true;
        }
        return;
    }
    discard_edit(ui);
    go(ui, UI_SCREEN_SETTINGS, ui->screen == UI_SCREEN_PROCESS ? GROUP_PROCESS : GROUP_BATCH);
}

void ui_init(ui_model_t *ui, const machine_settings_t *settings) {
    memset(ui, 0, sizeof(*ui));
    if (settings != NULL) {
        ui->settings = *settings;
        ui->saved = *settings;
    }
    ui->screen = UI_SCREEN_DASHBOARD;
}

void ui_on_encoder(ui_model_t *ui, const ui_view_t *view, const enc_event_t *event,
                   operator_event_t *command) {
    none(command);
    if (ui == NULL || view == NULL || event == NULL) {
        return;
    }
    ui->notice_saved = false;
    if (event->type == ENC_LONG) {
        return;
    }
    if (event->type == ENC_SHORT) {
        if (ui->screen == UI_SCREEN_DASHBOARD) {
            go(ui, UI_SCREEN_MENU, 0);
        } else {
            leave_to_dashboard(ui, view, command);
        }
        return;
    }
    if (event->type == ENC_ROTATE) {
        on_rotate(ui, view, event->steps);
    }
}

void ui_on_confirm(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    none(command);
    if (ui == NULL || view == NULL) {
        return;
    }
    ui->notice_saved = false;
    if (ui->screen == UI_SCREEN_DASHBOARD) {
        return;
    }
    if (!ui_row_enabled(ui, view, ui->row)) {
        return;
    }
    if (ui->screen == UI_SCREEN_MENU) {
        open_choice(ui, view, menu_action(view, ui->row), command);
        return;
    }
    if (ui->screen == UI_SCREEN_MANUAL) {
        confirm_manual(ui, command);
        return;
    }
    if (ui->screen == UI_SCREEN_SETTINGS) {
        if (ui->row == GROUP_BATCH) {
            go(ui, UI_SCREEN_BATCH, 0);
        } else if (ui->row == GROUP_PROCESS) {
            go(ui, UI_SCREEN_PROCESS, 0);
        } else if (ui->row == GROUP_SYSTEM) {
            go(ui, UI_SCREEN_SYSTEM, 0);
        }
        return;
    }
    if (ui->screen == UI_SCREEN_BATCH || ui->screen == UI_SCREEN_PROCESS) {
        confirm_editor(ui, view, command);
    }
}

void ui_on_ko_long(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    none(command);
    if (ui == NULL || view == NULL) {
        return;
    }
    ui->notice_saved = false;
    if (ui->screen == UI_SCREEN_DASHBOARD) {
        emit(command, CMD_TARE, false);
    }
}

void ui_on_start(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    none(command);
    if (ui == NULL || view == NULL || view->relation != IO_RELATION_OK) {
        return;
    }
    if (ui_start_allowed(ui)) {
        emit(command, CMD_START, false);
    }
}

void ui_on_stop(ui_model_t *ui, const ui_view_t *view, operator_event_t *command) {
    none(command);
    if (ui == NULL || view == NULL || view->relation != IO_RELATION_OK) {
        return;
    }
    if (view->state == MACHINE_MANUAL) {
        clear_manual_flags(ui);
        discard_edit(ui);
        go(ui, UI_SCREEN_DASHBOARD, 0);
        emit(command, CMD_EXIT_MANUAL, false);
        return;
    }
    if (automatic_cycle(view->state)) {
        emit(command, CMD_STOP_CONFIRMED, false);
    }
}

bool ui_settings_editable(machine_state_t state) {
    return state == MACHINE_IDLE || state == MACHINE_TARE_NEEDED;
}

bool ui_manual_allowed(machine_state_t state) {
    return state == MACHINE_IDLE;
}

bool ui_start_allowed(const ui_model_t *ui) {
    return ui->screen == UI_SCREEN_DASHBOARD || ui->screen == UI_SCREEN_AUTO;
}

void ui_on_settings_saved(ui_model_t *ui, bool ok) {
    ui->save_requested = false;
    if (!ok) {
        return;
    }
    ui->saved = ui->settings;
    ui->notice_saved = true;
    ui->editing = false;
    if (ui->screen == UI_SCREEN_BATCH || ui->screen == UI_SCREEN_PROCESS) {
        go(ui, UI_SCREEN_SETTINGS, ui->screen == UI_SCREEN_PROCESS ? GROUP_PROCESS : GROUP_BATCH);
    }
}

void ui_format_weight(int32_t grams, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }
    int64_t mag = grams < 0 ? -(int64_t)grams : (int64_t)grams;
    int64_t hundredths = (mag + 5) / 10;
    const char *sign = (grams < 0 && hundredths != 0) ? "-" : "";
    snprintf(out, out_len, "%s%lld.%02lld kg", sign, (long long)(hundredths / 100),
             (long long)(hundredths % 100));
}

void ui_format_time(uint32_t ms, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }
    uint64_t tenths = ((uint64_t)ms + 50u) / 100u;
    snprintf(out, out_len, "%llu.%llu s", (unsigned long long)(tenths / 10),
             (unsigned long long)(tenths % 10));
}

const char *ui_setting_label(int index) {
    if (index >= 0 && index < UI_SETTING_COUNT) {
        return FIELDS[index].label;
    }
    return "";
}

const char *ui_fault_name(fault_cause_t fault) {
    switch (fault) {
    case FAULT_IO_LINK:
        return "I/O link";
    case FAULT_DISCHARGE_TIMEOUT:
        return "Discharge timeout";
    case FAULT_IO_RELATIONSHIP:
        return "I/O relay mode";
    case FAULT_NONE:
        return "";
    }
    return "";
}

void ui_relation_text(io_relation_t relation, uint16_t value, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }
    if (relation == IO_RELATION_UNKNOWN) {
        snprintf(out, out_len, "Relay mode  --");
        return;
    }
    snprintf(out, out_len, "Relay mode  0x%04X", (unsigned)value);
}

const char *ui_instruction(const ui_view_t *view) {
    if (view == NULL) {
        return "";
    }
    if (faulted(view) && !view->link_ok) {
        return "I/O link lost";
    }
    if (faulted(view)) {
        return "Open the menu to clear";
    }
    if (view->stopped) {
        return "Stopped";
    }
    if (view->empty_scale) {
        return "Empty the scale first";
    }
    if (view->state == MACHINE_HOMING) {
        return "Homing door";
    }
    if (view->state == MACHINE_TARE_NEEDED) {
        return "Tare needed";
    }
    if (!view->scale_ok) {
        return "No scale";
    }
    if (view->scale_warning) {
        return "Scale lost";
    }
    if (view->cycle_complete || view->state == MACHINE_BATCH_COMPLETE) {
        return "Cycle complete";
    }
    if (view->state == MACHINE_OPEN_DOOR) {
        return "Open door";
    }
    if (view->state == MACHINE_DISCHARGING) {
        return "Process";
    }
    if (view->state == MACHINE_MOTOR_RUNON) {
        return "Finish";
    }
    if (view->state == MACHINE_IDLE && !view->armed && view->grams >= view->settings.reset_threshold_g) {
        return "Empty the bin";
    }
    if (view->state == MACHINE_IDLE && view->grams >= view->target_g && !view->stable) {
        return "Settling";
    }
    return "Add fish";
}

int ui_progress_pct(const ui_view_t *view) {
    if (view == NULL || view->target_g <= 0 || view->grams <= 0) {
        return 0;
    }
    int64_t pct = ((int64_t)view->grams * 100) / view->target_g;
    if (pct > 100) {
        return 100;
    }
    return (int)pct;
}

const char *ui_step_name(int step) {
    static const char *const names[UI_STEP_COUNT] = {"Weigh", "Open", "Process", "Finish", "Complete"};
    if (step < 0 || step >= UI_STEP_COUNT) {
        return "";
    }
    return names[step];
}

ui_step_mark_t ui_step_mark(const ui_view_t *view, int step) {
    if (view == NULL || step < 0 || step >= UI_STEP_COUNT) {
        return UI_STEP_FUTURE;
    }
    int active = -1;
    if (!faulted(view) && view->state != MACHINE_MANUAL) {
        if (view->cycle_complete || view->state == MACHINE_BATCH_COMPLETE) {
            active = 4;
        } else if (view->state == MACHINE_MOTOR_RUNON) {
            active = 3;
        } else if (view->state == MACHINE_DISCHARGING) {
            active = 2;
        } else if (view->state == MACHINE_OPEN_DOOR) {
            active = 1;
        } else if (view->state == MACHINE_CLOSE_DOOR || view->state == MACHINE_HOMING) {
            active = 3;
        } else if (view->state == MACHINE_START_GRINDER || view->state == MACHINE_START_SHREDDER ||
                   view->state == MACHINE_IDLE) {
            active = 0;
        }
    }
    if (step == active) {
        return UI_STEP_ACTIVE;
    }
    if (active >= 0 && step < active) {
        return UI_STEP_DONE;
    }
    return UI_STEP_FUTURE;
}

int ui_row_count(const ui_model_t *ui, const ui_view_t *view) {
    if (ui == NULL) {
        return 0;
    }
    switch (ui->screen) {
    case UI_SCREEN_MENU:
        return view == NULL ? 0 : menu_count(view);
    case UI_SCREEN_MANUAL:
        return MANUAL_ROWS;
    case UI_SCREEN_SETTINGS:
        return GROUP_ROWS;
    case UI_SCREEN_BATCH:
    case UI_SCREEN_PROCESS:
        return group_field_count(ui->screen) + 2;
    default:
        return 0;
    }
}

bool ui_row_enabled(const ui_model_t *ui, const ui_view_t *view, int row) {
    if (ui == NULL || view == NULL || row < 0 || row >= ui_row_count(ui, view)) {
        return false;
    }
    if (ui->screen == UI_SCREEN_MENU) {
        int action = menu_action(view, row);
        if (action == 0) {
            return clear_fault_allowed(view);
        }
        if (action == MENU_MANUAL) {
            return ui_manual_allowed(view->state);
        }
    }
    return true;
}

static void format_field(const machine_settings_t *settings, int field, bool editing, char *out, size_t out_len) {
    const setting_field_t *f = &FIELDS[field];
    char value[24];
    if (f->is_signed) {
        snprintf(value, sizeof value, "%lld g", (long long)field_get(settings, f));
    } else {
        ui_format_time((uint32_t)field_get(settings, f), value, sizeof value);
    }
    snprintf(out, out_len, "%s%s  %s", editing ? "* " : "", f->label, value);
}

void ui_row_text(const ui_model_t *ui, const ui_view_t *view, int row, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }
    out[0] = '\0';
    if (ui == NULL || view == NULL || row < 0 || row >= ui_row_count(ui, view)) {
        return;
    }
    if (ui->screen == UI_SCREEN_MENU) {
        static const char *const fault_rows[] = {"Clear fault", "Auto", "Manual", "Settings"};
        static const char *const rows[] = {"Auto", "Manual", "Settings"};
        const char *label = faulted(view) ? fault_rows[row] : rows[row];
        snprintf(out, out_len, "%s", label);
        return;
    }
    if (ui->screen == UI_SCREEN_SETTINGS) {
        static const char *const rows[] = {"Batch", "Process", "System"};
        snprintf(out, out_len, "%s", rows[row]);
        return;
    }
    if (ui->screen == UI_SCREEN_MANUAL) {
        char time[16];
        const char *name = "Shredder";
        const char *level = ui->manual_shredder ? "On" : "Off";
        uint32_t ms = view->settings.shredder_run_on_ms;
        if (row == MANUAL_GRINDER) {
            name = "Grinder";
            level = ui->manual_grinder ? "On" : "Off";
            ms = view->settings.grinder_run_on_ms;
        } else if (row == MANUAL_DOOR_FWD) {
            name = "Door forward";
            level = "Run";
            ms = view->settings.door_manual_ms;
        } else if (row == MANUAL_DOOR_REV) {
            name = "Door reverse";
            level = "Run";
            ms = view->settings.door_manual_ms;
        } else if (row == MANUAL_BACK) {
            snprintf(out, out_len, "Back");
            return;
        }
        ui_format_time(ms, time, sizeof time);
        snprintf(out, out_len, "%s  %s  %s", name, level, time);
        return;
    }
    int field = group_field(ui->screen, row);
    if (field >= 0) {
        format_field(&ui->settings, field, ui->editing && ui->row == row, out, out_len);
        return;
    }
    int fields = group_field_count(ui->screen);
    snprintf(out, out_len, "%s", row == fields ? "Save" : "Back");
}
