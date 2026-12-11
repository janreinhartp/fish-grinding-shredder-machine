#include <string.h>

#include "machine/machine.h"
#include "test_harness.h"
#include "ui/encoder_decode.h"
#include "ui/ui_logic.h"

int g_failures = 0;

static const enc_event_t SHORT_PRESS = {ENC_SHORT, 0};
static const enc_event_t LONG_PRESS = {ENC_LONG, 0};

static enc_event_t rotate(int8_t steps) {
    enc_event_t event = {ENC_ROTATE, steps};
    return event;
}

static ui_view_t view_of(machine_state_t state, bool link_ok) {
    ui_view_t view;
    memset(&view, 0, sizeof view);
    view.state = state;
    view.link_ok = link_ok;
    view.scale_ok = true;
    view.settings = machine_settings_defaults();
    view.target_g = view.settings.target_g;
    view.grams = 0;
    view.relation = IO_RELATION_OK;
    return view;
}

static operator_event_t turn(ui_model_t *ui, const ui_view_t *view, enc_event_t event) {
    operator_event_t command = {CMD_STOP_CONFIRMED, true};
    ui_on_encoder(ui, view, &event, &command);
    return command;
}

static operator_event_t confirm(ui_model_t *ui, const ui_view_t *view) {
    operator_event_t command = {CMD_STOP_CONFIRMED, true};
    ui_on_confirm(ui, view, &command);
    return command;
}

static void new_ui(ui_model_t *ui) {
    machine_settings_t settings = machine_settings_defaults();
    ui_init(ui, &settings);
}

static void test_dashboard_ko_short_does_nothing_and_long_tares(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t view = view_of(MACHINE_TARE_NEEDED, true);
    operator_event_t command = confirm(&ui, &view);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
    ui_on_ko_long(&ui, &view, &command);
    EXPECT_EQ_INT(command.type, CMD_TARE);
    view.state = MACHINE_IDLE;
    turn(&ui, &view, SHORT_PRESS);
    ui_on_ko_long(&ui, &view, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
}

static void test_dashboard_and_knob(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t view = view_of(MACHINE_IDLE, true);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
    EXPECT(ui_start_allowed(&ui));
    operator_event_t command = turn(&ui, &view, LONG_PRESS);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
    command = turn(&ui, &view, SHORT_PRESS);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
    EXPECT(!ui_start_allowed(&ui));
    EXPECT_EQ_INT(ui_row_count(&ui, &view), 3);
    command = turn(&ui, &view, SHORT_PRESS);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
    EXPECT_EQ_INT(command.type, CMD_NONE);
}

static void test_menu_opens_auto_manual_and_settings(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t idle = view_of(MACHINE_IDLE, true);
    turn(&ui, &idle, SHORT_PRESS);
    operator_event_t command = confirm(&ui, &idle);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_AUTO);
    EXPECT(ui_start_allowed(&ui));
    command = turn(&ui, &idle, SHORT_PRESS);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);

    turn(&ui, &idle, SHORT_PRESS);
    turn(&ui, &idle, rotate(1));
    command = confirm(&ui, &idle);
    EXPECT_EQ_INT(command.type, CMD_ENTER_MANUAL);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MANUAL);
    command = turn(&ui, &idle, SHORT_PRESS);
    EXPECT_EQ_INT(command.type, CMD_EXIT_MANUAL);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);

    turn(&ui, &idle, SHORT_PRESS);
    turn(&ui, &idle, rotate(2));
    command = confirm(&ui, &idle);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_SETTINGS);
}

static void test_manual_grey_unless_idle(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t running = view_of(MACHINE_DISCHARGING, true);
    turn(&ui, &running, SHORT_PRESS);
    turn(&ui, &running, rotate(1));
    EXPECT(!ui_row_enabled(&ui, &running, ui.row));
    operator_event_t command = confirm(&ui, &running);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);

    ui_view_t fault = view_of(MACHINE_FAULT, true);
    fault.fault = FAULT_IO_LINK;
    EXPECT(!ui_manual_allowed(MACHINE_FAULT));
    EXPECT(!ui_row_enabled(&ui, &fault, 2));
}

static void test_clear_fault_row(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t fault = view_of(MACHINE_FAULT, false);
    fault.fault = FAULT_IO_LINK;
    turn(&ui, &fault, SHORT_PRESS);
    EXPECT_EQ_INT(ui_row_count(&ui, &fault), 4);
    EXPECT(!ui_row_enabled(&ui, &fault, 0));
    operator_event_t command = confirm(&ui, &fault);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
    fault.link_ok = true;
    EXPECT(ui_row_enabled(&ui, &fault, 0));
    command = confirm(&ui, &fault);
    EXPECT_EQ_INT(command.type, CMD_ACK_FAULT);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
}

static void test_ko_toggles_manual_and_red_exits(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t idle = view_of(MACHINE_IDLE, true);
    turn(&ui, &idle, SHORT_PRESS);
    turn(&ui, &idle, rotate(1));
    (void)confirm(&ui, &idle);
    operator_event_t command = confirm(&ui, &idle);
    EXPECT_EQ_INT(command.type, CMD_SET_SHREDDER);
    EXPECT(command.level);
    turn(&ui, &idle, rotate(2));
    command = confirm(&ui, &idle);
    EXPECT_EQ_INT(command.type, CMD_DOOR_FORWARD);
    ui_view_t manual = view_of(MACHINE_MANUAL, true);
    ui_on_stop(&ui, &manual, &command);
    EXPECT_EQ_INT(command.type, CMD_EXIT_MANUAL);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
    EXPECT(!ui.manual_shredder);
    EXPECT(!ui.manual_door);
}

static void test_green_and_red(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t idle = view_of(MACHINE_IDLE, true);
    operator_event_t command = {CMD_NONE, false};
    ui_on_start(&ui, &idle, &command);
    EXPECT_EQ_INT(command.type, CMD_START);
    turn(&ui, &idle, SHORT_PRESS);
    ui_on_start(&ui, &idle, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    (void)confirm(&ui, &idle);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_AUTO);
    ui_on_start(&ui, &idle, &command);
    EXPECT_EQ_INT(command.type, CMD_START);

    ui_view_t running = view_of(MACHINE_DISCHARGING, true);
    ui_on_stop(&ui, &running, &command);
    EXPECT_EQ_INT(command.type, CMD_STOP_CONFIRMED);
    ui_view_t fault = view_of(MACHINE_FAULT, true);
    ui_on_stop(&ui, &fault, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    ui_on_stop(&ui, &idle, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
}

static void test_settings_edit_save_and_discard(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t idle = view_of(MACHINE_IDLE, true);
    turn(&ui, &idle, SHORT_PRESS);
    turn(&ui, &idle, rotate(2));
    (void)confirm(&ui, &idle);
    (void)confirm(&ui, &idle);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_BATCH);
    (void)confirm(&ui, &idle);
    EXPECT(ui.editing);
    turn(&ui, &idle, rotate(1));
    EXPECT_EQ_INT(ui.settings.target_g, 25100);
    (void)confirm(&ui, &idle);
    EXPECT(!ui.editing);
    turn(&ui, &idle, rotate(6));
    EXPECT_EQ_INT(ui.row, 6);
    (void)confirm(&ui, &idle);
    EXPECT(ui.save_requested);
    ui_on_settings_saved(&ui, true);
    EXPECT(!ui.save_requested);
    EXPECT(ui.notice_saved);
    EXPECT_EQ_INT(ui.saved.target_g, 25100);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_SETTINGS);

    (void)confirm(&ui, &idle);
    (void)confirm(&ui, &idle);
    turn(&ui, &idle, rotate(1));
    EXPECT_EQ_INT(ui.settings.target_g, 25200);
    turn(&ui, &idle, SHORT_PRESS);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_DASHBOARD);
    EXPECT_EQ_INT(ui.settings.target_g, 25100);
    EXPECT(!ui.save_requested);
}

static void test_edit_rejected_while_running(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t running = view_of(MACHINE_OPEN_DOOR, true);
    turn(&ui, &running, SHORT_PRESS);
    turn(&ui, &running, rotate(2));
    (void)confirm(&ui, &running);
    (void)confirm(&ui, &running);
    (void)confirm(&ui, &running);
    EXPECT(!ui.editing);
    int32_t target = ui.settings.target_g;
    turn(&ui, &running, rotate(1));
    EXPECT_EQ_INT(ui.settings.target_g, target);
    int fields = 6;
    ui.row = fields;
    operator_event_t command = confirm(&ui, &running);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT(!ui.save_requested);
}

static void test_instruction_and_steps(void) {
    ui_view_t view = view_of(MACHINE_IDLE, true);
    view.grams = 100;
    view.armed = false;
    EXPECT(strcmp(ui_instruction(&view), "Add fish") == 0);
    view.grams = 1000;
    EXPECT(strcmp(ui_instruction(&view), "Empty the bin") == 0);
    view.grams = 26000;
    view.stable = false;
    EXPECT(strcmp(ui_instruction(&view), "Empty the bin") == 0);
    view.armed = true;
    EXPECT(strcmp(ui_instruction(&view), "Settling") == 0);
    view.stable = true;
    EXPECT(strcmp(ui_instruction(&view), "Add fish") == 0);
    view.state = MACHINE_HOMING;
    EXPECT(strcmp(ui_instruction(&view), "Homing door") == 0);
    view.state = MACHINE_TARE_NEEDED;
    EXPECT(strcmp(ui_instruction(&view), "Tare needed") == 0);
    view.empty_scale = true;
    EXPECT(strcmp(ui_instruction(&view), "Empty the scale first") == 0);
    view.empty_scale = false;
    view.state = MACHINE_IDLE;
    EXPECT_EQ_INT(ui_progress_pct(&view), 100);
    view.grams = 40000;
    EXPECT_EQ_INT(ui_progress_pct(&view), 100);
    view.grams = 12500;
    EXPECT_EQ_INT(ui_progress_pct(&view), 50);

    view.stopped = true;
    EXPECT(strcmp(ui_instruction(&view), "Stopped") == 0);
    view.stopped = false;
    view.scale_ok = false;
    EXPECT(strcmp(ui_instruction(&view), "No scale") == 0);
    view.scale_ok = true;
    view.state = MACHINE_FAULT;
    view.fault = FAULT_IO_LINK;
    view.link_ok = false;
    EXPECT(strcmp(ui_instruction(&view), "I/O link lost") == 0);
    view.link_ok = true;
    EXPECT(strcmp(ui_instruction(&view), "Open the menu to clear") == 0);
    EXPECT(strcmp(ui_fault_name(FAULT_IO_LINK), "I/O link") == 0);
    view.fault = FAULT_DISCHARGE_TIMEOUT;
    EXPECT(strcmp(ui_instruction(&view), "Open the menu to clear") == 0);
    EXPECT(strcmp(ui_fault_name(FAULT_DISCHARGE_TIMEOUT), "Discharge timeout") == 0);
    view.link_ok = false;
    EXPECT(strcmp(ui_instruction(&view), "I/O link lost") == 0);

    view = view_of(MACHINE_DISCHARGING, true);
    EXPECT_EQ_INT(ui_step_mark(&view, 0), UI_STEP_DONE);
    EXPECT_EQ_INT(ui_step_mark(&view, 2), UI_STEP_ACTIVE);
    EXPECT_EQ_INT(ui_step_mark(&view, 3), UI_STEP_FUTURE);
    EXPECT(strcmp(ui_step_name(2), "Process") == 0);
    view.scale_warning = true;
    EXPECT(strcmp(ui_instruction(&view), "Scale lost") == 0);
    view.scale_warning = false;
    view.cycle_complete = true;
    view.state = MACHINE_IDLE;
    EXPECT(strcmp(ui_instruction(&view), "Cycle complete") == 0);
    EXPECT_EQ_INT(ui_step_mark(&view, 4), UI_STEP_ACTIVE);
    EXPECT_EQ_INT(ui_step_mark(&view, 3), UI_STEP_DONE);
}

static void test_labels_and_weight(void) {
    char text[32];
    ui_format_weight(25000, text, sizeof text);
    EXPECT(strcmp(text, "25.00 kg") == 0);
    ui_format_weight(-150, text, sizeof text);
    EXPECT(strcmp(text, "-0.15 kg") == 0);
    ui_format_time(5000, text, sizeof text);
    EXPECT(strcmp(text, "5.0 s") == 0);
    EXPECT(strcmp(ui_setting_label(0), "Target") == 0);
    EXPECT(strcmp(ui_setting_label(7), "Door open") == 0);
    EXPECT(strcmp(ui_setting_label(10), "Shredder run-on") == 0);
    EXPECT(strcmp(ui_setting_label(5), "Grinder startup") == 0);
    EXPECT(strcmp(ui_setting_label(8), "Max discharge") == 0);
}

static void test_max_discharge_row(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui_view_t idle = view_of(MACHINE_IDLE, true);
    turn(&ui, &idle, SHORT_PRESS);
    turn(&ui, &idle, rotate(2));
    (void)confirm(&ui, &idle);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_SETTINGS);
    turn(&ui, &idle, rotate(1));
    (void)confirm(&ui, &idle);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_PROCESS);
    EXPECT_EQ_INT(ui_row_count(&ui, &idle), 9);
    char text[64];
    ui_row_text(&ui, &idle, 1, text, sizeof text);
    EXPECT(strcmp(text, "Max discharge  10.0 s") == 0);
    turn(&ui, &idle, rotate(1));
    EXPECT_EQ_INT(ui.row, 1);
    (void)confirm(&ui, &idle);
    EXPECT(ui.editing);
    turn(&ui, &idle, rotate(-100));
    EXPECT_EQ_INT(ui.settings.discharge_ms, 1000);
    ui_row_text(&ui, &idle, 1, text, sizeof text);
    EXPECT(strcmp(text, "* Max discharge  1.0 s") == 0);
    turn(&ui, &idle, rotate(-1));
    EXPECT_EQ_INT(ui.settings.discharge_ms, 1000);
}

static void test_relation_blocks_buttons_and_names_the_fault(void) {
    ui_model_t ui;
    new_ui(&ui);
    ui.screen = UI_SCREEN_DASHBOARD;
    ui_view_t running = view_of(MACHINE_DISCHARGING, true);
    running.relation = IO_RELATION_UNKNOWN;
    operator_event_t command = {CMD_STOP_CONFIRMED, true};
    ui_on_start(&ui, &running, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    ui_on_stop(&ui, &running, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    running.relation = IO_RELATION_WRONG;
    ui_on_start(&ui, &running, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    ui_on_stop(&ui, &running, &command);
    EXPECT_EQ_INT(command.type, CMD_NONE);

    ui_view_t idle = view_of(MACHINE_IDLE, true);
    ui_on_start(&ui, &idle, &command);
    EXPECT_EQ_INT(command.type, CMD_START);
    EXPECT(strcmp(ui_fault_name(FAULT_IO_RELATIONSHIP), "I/O relay mode") == 0);

    char text[32];
    ui_relation_text(IO_RELATION_UNKNOWN, 0x0001, text, sizeof text);
    EXPECT(strcmp(text, "Relay mode  --") == 0);
    ui_relation_text(IO_RELATION_OK, 0x0000, text, sizeof text);
    EXPECT(strcmp(text, "Relay mode  0x0000") == 0);
    ui_relation_text(IO_RELATION_WRONG, 0x0001, text, sizeof text);
    EXPECT(strcmp(text, "Relay mode  0x0001") == 0);

    ui_view_t fault = view_of(MACHINE_FAULT, true);
    fault.fault = FAULT_IO_RELATIONSHIP;
    fault.relation = IO_RELATION_WRONG;
    turn(&ui, &fault, SHORT_PRESS);
    EXPECT(!ui_row_enabled(&ui, &fault, 0));
    command = confirm(&ui, &fault);
    EXPECT_EQ_INT(command.type, CMD_NONE);
    EXPECT_EQ_INT(ui.screen, UI_SCREEN_MENU);
    fault.relation = IO_RELATION_UNKNOWN;
    EXPECT(!ui_row_enabled(&ui, &fault, 0));
    fault.relation = IO_RELATION_OK;
    EXPECT(ui_row_enabled(&ui, &fault, 0));
    command = confirm(&ui, &fault);
    EXPECT_EQ_INT(command.type, CMD_ACK_FAULT);
}

int main(void) {
    test_dashboard_ko_short_does_nothing_and_long_tares();
    test_dashboard_and_knob();
    test_menu_opens_auto_manual_and_settings();
    test_manual_grey_unless_idle();
    test_clear_fault_row();
    test_ko_toggles_manual_and_red_exits();
    test_green_and_red();
    test_settings_edit_save_and_discard();
    test_edit_rejected_while_running();
    test_instruction_and_steps();
    test_labels_and_weight();
    test_max_discharge_row();
    test_relation_blocks_buttons_and_names_the_fault();
    return g_failures == 0 ? 0 : 1;
}
