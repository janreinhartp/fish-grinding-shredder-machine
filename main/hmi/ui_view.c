#include "hmi/ui_view.h"

#include <stdio.h>
#include <string.h>

#include "device/profile.h"
#include "lvgl.h"

#define TEXT_LEN 96
#define WEIGHT_LEN 24
#define SETTINGS_WINDOW 9
#define LIST_ROWS_MAX 10
#define PAGE_COUNT 7

typedef struct {
    lv_obj_t *page;
    lv_obj_t *state;
    lv_obj_t *weight;
    lv_obj_t *target;
    lv_obj_t *stable;
    lv_obj_t *shredder;
    lv_obj_t *grinder;
    lv_obj_t *door;
    lv_obj_t *scale_link;
    lv_obj_t *io_link;
    lv_obj_t *banner;
} run_page_t;

typedef struct {
    lv_obj_t *page;
    lv_obj_t *rows[LIST_ROWS_MAX];
    int row_count;
} list_page_t;

static run_page_t s_run;
static list_page_t s_menu;
static list_page_t s_stop;
static list_page_t s_settings;
static list_page_t s_manual_confirm;
static list_page_t s_manual;
static list_page_t s_diagnostics;
static lv_obj_t *s_pages[PAGE_COUNT];

static void set_text(lv_obj_t *label, const char *text) {
    const char *current = lv_label_get_text(label);
    if (current == NULL || strcmp(current, text) != 0) {
        lv_label_set_text(label, text);
    }
}

static lv_obj_t *make_page(void) {
    lv_obj_t *page = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x121212), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(page, 8, 0);
    lv_obj_set_style_pad_ver(page, 6, 0);
    lv_obj_set_style_pad_row(page, 2, 0);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    return page;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0xE0E0E0), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(label, "");
    return label;
}

static lv_obj_t *make_title(lv_obj_t *parent, const char *text) {
    lv_obj_t *title = make_label(parent, &lv_font_montserrat_20);
    lv_label_set_text(title, text);
    return title;
}

static lv_obj_t *make_flex_row(lv_obj_t *parent) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    return row;
}

static lv_obj_t *make_inline(lv_obj_t *parent, const lv_font_t *font) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0xE0E0E0), 0);
    lv_label_set_text(label, "");
    return label;
}

static void make_list(list_page_t *list, const char *title, int rows) {
    list->page = make_page();
    make_title(list->page, title);
    if (rows > LIST_ROWS_MAX) {
        rows = LIST_ROWS_MAX;
    }
    list->row_count = rows;
    for (int i = 0; i < rows; i++) {
        list->rows[i] = make_label(list->page, &lv_font_montserrat_14);
        lv_obj_set_style_pad_hor(list->rows[i], 4, 0);
        lv_obj_set_style_pad_ver(list->rows[i], 1, 0);
        lv_obj_set_style_radius(list->rows[i], 4, 0);
    }
}

static void paint_row(lv_obj_t *label, bool selected, bool disabled) {
    lv_obj_set_style_bg_color(label, lv_color_hex(0x1E88E5), 0);
    lv_obj_set_style_radius(label, 4, 0);
    if (selected && !disabled) {
        lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
    } else {
        lv_obj_set_style_bg_opa(label, LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(disabled ? 0x666666 : 0xE0E0E0), 0);
    }
}

static void show_page(ui_screen_t screen) {
    for (int i = 0; i < PAGE_COUNT; i++) {
        bool want = i == (int)screen;
        bool hidden = lv_obj_has_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
        if (want && hidden) {
            lv_obj_remove_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
        } else if (!want && !hidden) {
            lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static const char *on_off(bool on) {
    return on ? "On" : "Off";
}

static const char *decode_name(scale_decode_t decode) {
    switch (decode) {
    case SCALE_DECODE_S32_BE_GRAMS:
        return "S32_BE_GRAMS";
    case SCALE_DECODE_S32_LE_GRAMS:
        return "S32_LE_GRAMS";
    case SCALE_DECODE_S16_GRAMS:
        return "S16_GRAMS";
    }
    return "?";
}

static const char *modbus_status_name(modbus_status_t status) {
    switch (status) {
    case MODBUS_OK:
        return "OK";
    case MODBUS_ERR_TIMEOUT:
        return "TIMEOUT";
    case MODBUS_ERR_CRC:
        return "CRC";
    case MODBUS_ERR_SLAVE:
        return "SLAVE";
    case MODBUS_ERR_FUNCTION:
        return "FUNCTION";
    case MODBUS_ERR_EXCEPTION:
        return "EXCEPTION";
    case MODBUS_ERR_TRANSPORT:
        return "TRANSPORT";
    case MODBUS_ERR_LENGTH:
        return "LENGTH";
    case MODBUS_ERR_ARGUMENT:
        return "ARGUMENT";
    }
    return "?";
}

static const char *scale_link_text(const scale_snapshot_t *scale, uint32_t now) {
    if (!scale->have_sample) {
        return "Scale --";
    }
    if (scale->grams < 0) {
        return "Scale invalid";
    }
    if (!scale->last_ok) {
        return "Scale lost";
    }
    int32_t age = (int32_t)(now - scale->sample_ms);
    if (age > 0 && (uint32_t)age > device_profile()->timing.stale_ms) {
        return "Scale stale";
    }
    return "Scale OK";
}

static const char *io_link_text(const io_snapshot_t *io) {
    if (!io->attempted) {
        return "I/O --";
    }
    return io->link_ok ? "I/O OK" : "I/O lost";
}

static void setting_value_text(const machine_settings_t *s, int index, char *out, size_t len) {
    switch (index) {
    case 0:
        ui_format_weight(s->target_g, out, len);
        break;
    case 1:
        ui_format_weight(s->minimum_batch_g, out, len);
        break;
    case 2:
        ui_format_weight(s->tolerance_g, out, len);
        break;
    case 3:
        ui_format_time(s->stable_ms, out, len);
        break;
    case 4:
        ui_format_weight(s->reset_threshold_g, out, len);
        break;
    case 5:
        ui_format_time(s->grinder_startup_ms, out, len);
        break;
    case 6:
        ui_format_time(s->shredder_startup_ms, out, len);
        break;
    case 7:
        ui_format_time(s->door_open_ms, out, len);
        break;
    case 8:
        ui_format_time(s->discharge_ms, out, len);
        break;
    case 9:
        ui_format_time(s->door_close_ms, out, len);
        break;
    case 10:
        ui_format_time(s->shredder_run_on_ms, out, len);
        break;
    case 11:
        ui_format_time(s->grinder_run_on_ms, out, len);
        break;
    default:
        out[0] = '\0';
        break;
    }
}

static void render_run(const machine_status_t *machine, const scale_snapshot_t *scale,
                       const io_snapshot_t *io, uint32_t now) {
    char text[TEXT_LEN];
    char weight[WEIGHT_LEN];
    machine_settings_t published = status_bus_get_settings();

    set_text(s_run.state, machine_state_name(machine->state));
    if (scale->have_sample) {
        ui_format_weight(scale->grams, weight, sizeof weight);
        set_text(s_run.weight, weight);
    } else {
        set_text(s_run.weight, "--");
    }

    ui_format_weight(published.target_g, weight, sizeof weight);
    snprintf(text, sizeof text, "Target %s", weight);
    set_text(s_run.target, text);
    set_text(s_run.stable, machine->stable ? "Stable" : "Unstable");

    snprintf(text, sizeof text, "Shredder %s", on_off(machine->outputs.shredder));
    set_text(s_run.shredder, text);
    snprintf(text, sizeof text, "Grinder %s", on_off(machine->outputs.grinder));
    set_text(s_run.grinder, text);
    snprintf(text, sizeof text, "Door %s", machine->outputs.door_open ? "Open" : "Close");
    set_text(s_run.door, text);

    set_text(s_run.scale_link, scale_link_text(scale, now));
    set_text(s_run.io_link, io_link_text(io));

    char banner[TEXT_LEN * 3] = "";
    if (machine->state == MACHINE_FAULT) {
        strcat(banner, "I/O link lost\n");
    }
    if (machine->scale_warning) {
        strcat(banner, "Scale lost during batch\n");
    }
    if (status_bus_get_settings_reset()) {
        strcat(banner, "Settings reset to defaults\n");
    }
    if (status_bus_get_settings_save_failed()) {
        strcat(banner, "Settings were not saved\n");
    }
    size_t len = strlen(banner);
    if (len > 0) {
        banner[len - 1] = '\0';
    }
    set_text(s_run.banner, banner);
    if (banner[0] == '\0') {
        lv_obj_add_flag(s_run.banner, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_run.banner, LV_OBJ_FLAG_HIDDEN);
    }
}

static void render_menu(const ui_model_t *ui, const machine_status_t *machine) {
    static const char *const rows[] = {"Settings", "Manual", "Diagnostics"};
    bool manual_open = ui_manual_allowed(machine->state);
    for (int i = 0; i < 3; i++) {
        set_text(s_menu.rows[i], rows[i]);
        paint_row(s_menu.rows[i], ui->row == i, i == 1 && !manual_open);
    }
}

static void render_named(list_page_t *list, int row, const char *const *names, int count) {
    for (int i = 0; i < count; i++) {
        set_text(list->rows[i], names[i]);
        paint_row(list->rows[i], row == i, false);
    }
}

static void render_manual(const ui_model_t *ui, const machine_status_t *machine) {
    char text[TEXT_LEN];
    snprintf(text, sizeof text, "Shredder %s", on_off(machine->outputs.shredder));
    set_text(s_manual.rows[0], text);
    snprintf(text, sizeof text, "Grinder %s", on_off(machine->outputs.grinder));
    set_text(s_manual.rows[1], text);
    snprintf(text, sizeof text, "Door %s", machine->outputs.door_open ? "Open" : "Close");
    set_text(s_manual.rows[2], text);
    set_text(s_manual.rows[3], "Back");
    for (int i = 0; i < 4; i++) {
        paint_row(s_manual.rows[i], ui->row == i, false);
    }
}

static void render_settings(const ui_model_t *ui) {
    int first = ui->row - SETTINGS_WINDOW / 2;
    if (first > UI_SETTINGS_ROW_COUNT - SETTINGS_WINDOW) {
        first = UI_SETTINGS_ROW_COUNT - SETTINGS_WINDOW;
    }
    if (first < 0) {
        first = 0;
    }
    for (int i = 0; i < SETTINGS_WINDOW; i++) {
        int index = first + i;
        char value[WEIGHT_LEN];
        char text[TEXT_LEN];
        setting_value_text(&ui->settings, index, value, sizeof value);
        bool selected = ui->row == index;
        const char *mark = (selected && ui->editing) ? " *" : "";
        if (index < UI_SETTING_COUNT) {
            snprintf(text, sizeof text, "%s  %s%s", ui_setting_label(index), value, mark);
        } else {
            snprintf(text, sizeof text, "%s", ui_setting_label(index));
        }
        set_text(s_settings.rows[i], text);
        paint_row(s_settings.rows[i], selected, false);
    }
}

static void render_diagnostics(const machine_status_t *machine, const scale_snapshot_t *scale,
                               const io_snapshot_t *io, uint32_t now) {
    const device_profile_t *p = device_profile();
    char text[TEXT_LEN];
    char weight[WEIGHT_LEN];

    ui_format_weight(scale->grams, weight, sizeof weight);
    snprintf(text, sizeof text, "%s  %s", scale_link_text(scale, now), scale->have_sample ? weight : "--");
    set_text(s_diagnostics.rows[0], text);
    set_text(s_diagnostics.rows[1], io_link_text(io));
    snprintf(text, sizeof text, "State %s", machine_state_name(machine->state));
    set_text(s_diagnostics.rows[2], text);
    snprintf(text, sizeof text, "Fault %s", machine->fault == FAULT_IO_LINK ? "I/O link" : "None");
    set_text(s_diagnostics.rows[3], text);
    snprintf(text, sizeof text, "Slave scale %u  I/O %u", (unsigned)p->scale.slave, (unsigned)p->io.slave);
    set_text(s_diagnostics.rows[4], text);
    snprintf(text, sizeof text, "Baud %lu", (unsigned long)p->uart.baud);
    set_text(s_diagnostics.rows[5], text);
    snprintf(text, sizeof text, "Scale register %u", (unsigned)p->scale.reg);
    set_text(s_diagnostics.rows[6], text);
    snprintf(text, sizeof text, "Decode %s", decode_name(p->scale.decode));
    set_text(s_diagnostics.rows[7], text);
    snprintf(text, sizeof text, "Last Modbus scale %s",
             scale->status_known ? modbus_status_name(scale->status) : "--");
    set_text(s_diagnostics.rows[8], text);
    snprintf(text, sizeof text, "Last Modbus I/O %s", io->attempted ? modbus_status_name(io->status) : "--");
    set_text(s_diagnostics.rows[9], text);
    for (int i = 0; i < 10; i++) {
        paint_row(s_diagnostics.rows[i], false, false);
    }
}

void ui_view_init(void) {
    lv_theme_default_init(lv_display_get_default(), lv_color_hex(0x1E88E5), lv_color_hex(0x121212), true,
                           &lv_font_montserrat_14);
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x121212), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xE0E0E0), 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    s_run.page = make_page();
    s_run.state = make_label(s_run.page, &lv_font_montserrat_20);
    s_run.weight = make_label(s_run.page, &lv_font_montserrat_28);
    lv_obj_t *target_row = make_flex_row(s_run.page);
    s_run.target = make_inline(target_row, &lv_font_montserrat_14);
    s_run.stable = make_inline(target_row, &lv_font_montserrat_14);
    lv_obj_t *output_row = make_flex_row(s_run.page);
    s_run.shredder = make_inline(output_row, &lv_font_montserrat_14);
    s_run.grinder = make_inline(output_row, &lv_font_montserrat_14);
    s_run.door = make_inline(output_row, &lv_font_montserrat_14);
    lv_obj_t *link_row = make_flex_row(s_run.page);
    s_run.scale_link = make_inline(link_row, &lv_font_montserrat_14);
    s_run.io_link = make_inline(link_row, &lv_font_montserrat_14);
    s_run.banner = make_label(s_run.page, &lv_font_montserrat_14);
    lv_obj_set_style_text_color(s_run.banner, lv_color_hex(0xEF5350), 0);

    make_list(&s_menu, "Menu", 3);
    make_list(&s_stop, "Stop batch?", 2);
    make_list(&s_settings, "Settings", SETTINGS_WINDOW);
    make_list(&s_manual_confirm, "Enable manual mode?", 2);
    make_list(&s_manual, "Manual", 4);
    make_list(&s_diagnostics, "Diagnostics", 10);

    s_pages[UI_SCREEN_MAIN] = s_run.page;
    s_pages[UI_SCREEN_MENU] = s_menu.page;
    s_pages[UI_SCREEN_STOP_CONFIRM] = s_stop.page;
    s_pages[UI_SCREEN_SETTINGS] = s_settings.page;
    s_pages[UI_SCREEN_MANUAL_CONFIRM] = s_manual_confirm.page;
    s_pages[UI_SCREEN_MANUAL] = s_manual.page;
    s_pages[UI_SCREEN_DIAGNOSTICS] = s_diagnostics.page;
}

void ui_view_render(const ui_model_t *ui, const machine_status_t *machine, const scale_snapshot_t *scale,
                    const io_snapshot_t *io, uint32_t now_ms) {
    switch (ui->screen) {
    case UI_SCREEN_MENU:
        render_menu(ui, machine);
        break;
    case UI_SCREEN_STOP_CONFIRM: {
        static const char *const rows[] = {"Stop", "Cancel"};
        render_named(&s_stop, ui->row, rows, 2);
        break;
    }
    case UI_SCREEN_SETTINGS:
        render_settings(ui);
        break;
    case UI_SCREEN_MANUAL_CONFIRM: {
        static const char *const rows[] = {"Enable", "Cancel"};
        render_named(&s_manual_confirm, ui->row, rows, 2);
        break;
    }
    case UI_SCREEN_MANUAL:
        render_manual(ui, machine);
        break;
    case UI_SCREEN_DIAGNOSTICS:
        render_diagnostics(machine, scale, io, now_ms);
        break;
    case UI_SCREEN_MAIN:
    default:
        render_run(machine, scale, io, now_ms);
        break;
    }
    show_page(ui->screen);
}
