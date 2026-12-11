#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "machine/machine.h"
#include "ui/encoder_decode.h"

typedef enum {
    UI_SCREEN_DASHBOARD = 0,
    UI_SCREEN_MENU,
    UI_SCREEN_AUTO,
    UI_SCREEN_MANUAL,
    UI_SCREEN_SETTINGS,
    UI_SCREEN_BATCH,
    UI_SCREEN_PROCESS,
    UI_SCREEN_SYSTEM,
    UI_SCREEN_COUNT
} ui_screen_t;

#define UI_SETTING_COUNT 15
#define UI_STEP_COUNT 5

typedef enum {
    UI_STEP_FUTURE = 0,
    UI_STEP_ACTIVE,
    UI_STEP_DONE
} ui_step_mark_t;

typedef struct {
    ui_screen_t screen;
    int row;
    bool editing;
    machine_settings_t settings;
    machine_settings_t saved;
    bool save_requested;
    bool notice_saved;
    bool manual_shredder;
    bool manual_grinder;
    bool manual_door;
} ui_model_t;

/* Machine snapshot the screen logic reads. The HMI task fills it. */
typedef struct {
    machine_state_t state;
    fault_cause_t fault;
    machine_settings_t settings;
    bool link_ok;
    bool scale_ok;
    bool stable;
    bool armed;
    bool stopped;
    bool cycle_complete;
    bool scale_warning;
    int32_t grams;
    int32_t target_g;
    bool shredder;
    bool grinder;
    bool door;
    bool tared;
    bool empty_scale;
    io_relation_t relation;
} ui_view_t;

void ui_init(ui_model_t *ui, const machine_settings_t *settings);

/* Knob. A short press navigates. A long press does nothing. */
void ui_on_encoder(ui_model_t *ui, const ui_view_t *view, const enc_event_t *event,
                   operator_event_t *command);

/* KO short press. Confirms the selected row. On the dashboard it does nothing. */
void ui_on_confirm(ui_model_t *ui, const ui_view_t *view, operator_event_t *command);

/* KO long press. On the dashboard it requests a tare. Elsewhere it does nothing. */
void ui_on_ko_long(ui_model_t *ui, const ui_view_t *view, operator_event_t *command);

/* Green. Start only from the dashboard or Auto. */
void ui_on_start(ui_model_t *ui, const ui_view_t *view, operator_event_t *command);

/* Red. Stop during the automatic cycle. Exit manual. Never clears a fault. */
void ui_on_stop(ui_model_t *ui, const ui_view_t *view, operator_event_t *command);

bool ui_settings_editable(machine_state_t state);
bool ui_manual_allowed(machine_state_t state);
bool ui_start_allowed(const ui_model_t *ui);

void ui_on_settings_saved(ui_model_t *ui, bool ok);

void ui_format_weight(int32_t grams, char *out, size_t out_len);
void ui_format_time(uint32_t ms, char *out, size_t out_len);
const char *ui_setting_label(int index);
const char *ui_fault_name(fault_cause_t fault);
void ui_relation_text(io_relation_t relation, uint16_t value, char *out, size_t out_len);

const char *ui_instruction(const ui_view_t *view);
int ui_progress_pct(const ui_view_t *view);
const char *ui_step_name(int step);
ui_step_mark_t ui_step_mark(const ui_view_t *view, int step);

int ui_row_count(const ui_model_t *ui, const ui_view_t *view);
bool ui_row_enabled(const ui_model_t *ui, const ui_view_t *view, int row);
void ui_row_text(const ui_model_t *ui, const ui_view_t *view, int row, char *out, size_t out_len);
