#include "hmi/ui_view.h"

#include <stdio.h>
#include <string.h>

#include "hmi/redraw.h"

#include "device/profile.h"
#include "lvgl.h"

#define TEXT_LEN 96
#define LIST_ROWS_MAX 10

typedef struct {
    redraw_u32_t text_color;
    redraw_u32_t bg_color;
    redraw_u32_t bg_opa;
    redraw_row_t paint;
} row_cache_t;

typedef struct {
    lv_obj_t *page;
    lv_obj_t *state;
    lv_obj_t *weight;
    lv_obj_t *info;
    lv_obj_t *target;
    lv_obj_t *bar;
    lv_obj_t *instruction;
    lv_obj_t *banner;
    redraw_u32_t state_color;
    redraw_u32_t instruction_color;
    redraw_u32_t banner_color;
    redraw_u32_t bar_value;
} dash_page_t;

typedef struct {
    lv_obj_t *page;
    lv_obj_t *weight;
    lv_obj_t *steps[UI_STEP_COUNT];
    lv_obj_t *banner;
    redraw_u32_t step_color[UI_STEP_COUNT];
    redraw_u32_t banner_color;
} auto_page_t;

typedef struct {
    lv_obj_t *page;
    lv_obj_t *rows[LIST_ROWS_MAX];
    lv_obj_t *banner;
    int row_count;
    redraw_count_t shown;
    row_cache_t row_style[LIST_ROWS_MAX];
    redraw_u32_t banner_color;
} list_page_t;

static dash_page_t s_dash;
static auto_page_t s_auto;
static list_page_t s_menu;
static list_page_t s_manual;
static list_page_t s_settings;
static list_page_t s_batch;
static list_page_t s_process;
static list_page_t s_system;
static lv_obj_t *s_pages[UI_SCREEN_COUNT];

static void set_text(lv_obj_t *label, const char *text) {
    const char *current = lv_label_get_text(label);
    if (current == NULL || strcmp(current, text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void set_text_color_if_changed(lv_obj_t *obj, redraw_u32_t *slot, uint32_t color) {
    if (redraw_u32_changed(slot, color)) {
        lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    }
}

static void set_bg_color_if_changed(lv_obj_t *obj, redraw_u32_t *slot, uint32_t color) {
    if (redraw_u32_changed(slot, color)) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    }
}

static void set_bg_opa_if_changed(lv_obj_t *obj, redraw_u32_t *slot, uint32_t opa) {
    if (redraw_u32_changed(slot, opa)) {
        lv_obj_set_style_bg_opa(obj, (lv_opa_t)opa, 0);
    }
}

static lv_obj_t *make_page(void) {
    lv_obj_t *page = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x121212), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(page, 10, 0);
    lv_obj_set_style_pad_ver(page, 8, 0);
    lv_obj_set_style_pad_row(page, 4, 0);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    return page;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(label, "");
    return label;
}

static void make_list(list_page_t *list, const char *title, int rows) {
    list->page = make_page();
    make_label(list->page, &lv_font_montserrat_20, 0xFFFFFF);
    lv_label_set_text(lv_obj_get_child(list->page, 0), title);
    if (rows > LIST_ROWS_MAX) {
        rows = LIST_ROWS_MAX;
    }
    list->row_count = rows;
    for (int i = 0; i < rows; i++) {
        list->rows[i] = make_label(list->page, &lv_font_montserrat_14, 0xFFFFFF);
        lv_obj_set_style_pad_hor(list->rows[i], 6, 0);
        lv_obj_set_style_pad_ver(list->rows[i], 3, 0);
        lv_obj_set_style_radius(list->rows[i], 2, 0);
    }
    list->banner = make_label(list->page, &lv_font_montserrat_14, 0xF9A825);
}

static void paint_row(lv_obj_t *label, row_cache_t *cache, bool selected, bool disabled) {
    if (selected && disabled) {
        set_bg_color_if_changed(label, &cache->bg_color, 0x2A2A2A);
        set_bg_opa_if_changed(label, &cache->bg_opa, LV_OPA_COVER);
        set_text_color_if_changed(label, &cache->text_color, 0x757575);
    } else if (selected) {
        set_bg_color_if_changed(label, &cache->bg_color, 0x1B5E20);
        set_bg_opa_if_changed(label, &cache->bg_opa, LV_OPA_COVER);
        set_text_color_if_changed(label, &cache->text_color, 0xFFFFFF);
    } else if (disabled) {
        set_bg_opa_if_changed(label, &cache->bg_opa, LV_OPA_TRANSP);
        set_text_color_if_changed(label, &cache->text_color, 0x616161);
    } else {
        set_bg_opa_if_changed(label, &cache->bg_opa, LV_OPA_TRANSP);
        set_text_color_if_changed(label, &cache->text_color, 0xFFFFFF);
    }
}

static void show_page(ui_screen_t screen) {
    for (int i = 0; i < UI_SCREEN_COUNT; i++) {
        bool want = i == (int)screen;
        bool hidden = lv_obj_has_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
        if (want && hidden) {
            lv_obj_remove_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
        } else if (!want && !hidden) {
            lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static const char *modbus_status_name(modbus_status_t status) {
    switch (status) {
    case MODBUS_OK: return "OK";
    case MODBUS_ERR_TIMEOUT: return "TIMEOUT";
    case MODBUS_ERR_CRC: return "CRC";
    case MODBUS_ERR_SLAVE: return "SLAVE";
    case MODBUS_ERR_FUNCTION: return "FUNCTION";
    case MODBUS_ERR_EXCEPTION: return "EXCEPTION";
    case MODBUS_ERR_TRANSPORT: return "TRANSPORT";
    case MODBUS_ERR_LENGTH: return "LENGTH";
    case MODBUS_ERR_ARGUMENT: return "ARGUMENT";
    }
    return "?";
}

static uint32_t instruction_color(const char *text) {
    if (strcmp(text, "I/O link lost") == 0 || strcmp(text, "Open the menu to clear") == 0 ||
        strcmp(text, "Stopped") == 0) {
        return 0xE53935;
    }
    if (strcmp(text, "No scale") == 0 || strcmp(text, "Scale lost") == 0 ||
        strcmp(text, "Empty the bin") == 0 || strcmp(text, "Empty the scale first") == 0 ||
        strcmp(text, "Homing door") == 0) {
        return 0xF9A825;
    }
    if (strcmp(text, "Cycle complete") == 0 || strcmp(text, "Tare needed") == 0) {
        return 0x43A047;
    }
    return 0xFFFFFF;
}

static void paint_banner(lv_obj_t *banner, redraw_u32_t *banner_color, const ui_model_t *ui,
                          const ui_view_t *view) {
    const char *text = "";
    uint32_t color = 0xF9A825;
    if (view->scale_warning) {
        text = "Scale lost";
    } else if (view->empty_scale) {
        text = "Empty the scale first";
    } else if (view->fault != FAULT_NONE) {
        text = ui_fault_name(view->fault);
        color = 0xE53935;
    } else if (view->state == MACHINE_HOMING) {
        text = "Homing door";
    } else if (view->state == MACHINE_TARE_NEEDED) {
        text = "Tare needed";
    } else if (ui->notice_saved) {
        text = "Settings saved";
        color = 0x43A047;
    }
    set_text(banner, text);
    set_text_color_if_changed(banner, banner_color, color);
}
static ui_view_t logic_view(const machine_status_t *machine, const scale_snapshot_t *scale,
                            const io_snapshot_t *io, uint32_t now_ms) {
    const device_profile_t *profile = device_profile();
    ui_view_t view;
    memset(&view, 0, sizeof view);
    view.state = machine->state;
    view.fault = machine->fault;
    view.settings = status_bus_get_settings();
    view.target_g = view.settings.target_g;
    view.link_ok = io->link_ok;
    view.relation = io->relation;
    view.scale_ok = scale->have_sample && scale->last_ok &&
                    (now_ms - scale->sample_ms) <= profile->timing.stale_ms;
    view.stable = machine->stable;
    view.armed = machine->batch_armed;
    view.stopped = machine->stopped;
    view.cycle_complete = machine->cycle_complete;
    view.scale_warning = machine->scale_warning;
    view.tared = machine->tared;
    view.empty_scale = machine->empty_scale;
    view.grams = view.scale_ok ? scale->grams : machine->latest_g;
    view.shredder = machine->outputs.shredder;
    view.grinder = machine->outputs.grinder;
    view.door = machine->outputs.door_open;
    return view;
}

static void render_dashboard(const ui_model_t *ui, const ui_view_t *view) {
    char text[TEXT_LEN];
    const char *cause = ui_fault_name(view->fault);
    if (cause[0] != '\0') {
        set_text(s_dash.state, cause);
        set_text_color_if_changed(s_dash.state, &s_dash.state_color, 0xE53935);
    } else {
        set_text(s_dash.state, machine_state_name(view->state));
        set_text_color_if_changed(s_dash.state, &s_dash.state_color, 0x9E9E9E);
    }
    ui_format_weight(view->grams, text, sizeof text);
    set_text(s_dash.weight, text);
    snprintf(text, sizeof text, "Tolerance  %ld g   %s   %s", (long)view->settings.tare_tolerance_g,
             view->tared ? "Tared" : "Not tared", view->state == MACHINE_MANUAL ? "Manual" : "Auto");
    set_text(s_dash.info, text);
    char target[24];
    ui_format_weight(view->target_g, target, sizeof target);
    snprintf(text, sizeof text, "Target  %s", target);
    set_text(s_dash.target, text);
    uint32_t pct = (uint32_t)ui_progress_pct(view);
    if (redraw_u32_changed(&s_dash.bar_value, pct)) {
        lv_bar_set_value(s_dash.bar, (int32_t)pct, LV_ANIM_OFF);
    }
    const char *instruction = ui_instruction(view);
    set_text(s_dash.instruction, instruction);
    set_text_color_if_changed(s_dash.instruction, &s_dash.instruction_color, instruction_color(instruction));
    paint_banner(s_dash.banner, &s_dash.banner_color, ui, view);
}

static void render_auto(const ui_model_t *ui, const ui_view_t *view) {
    char text[TEXT_LEN];
    ui_format_weight(view->grams, text, sizeof text);
    set_text(s_auto.weight, text);
    for (int i = 0; i < UI_STEP_COUNT; i++) {
        set_text(s_auto.steps[i], ui_step_name(i));
        ui_step_mark_t mark = ui_step_mark(view, i);
        uint32_t color = 0x424242;
        if (mark == UI_STEP_ACTIVE) {
            color = 0x43A047;
        } else if (mark == UI_STEP_DONE) {
            color = 0x2E7D32;
        }
        set_text_color_if_changed(s_auto.steps[i], &s_auto.step_color[i], color);
    }
    paint_banner(s_auto.banner, &s_auto.banner_color, ui, view);
}

static void render_list(list_page_t *list, const ui_model_t *ui, const ui_view_t *view) {
    int count = ui_row_count(ui, view);
    if (count > list->row_count) {
        count = list->row_count;
    }
    bool show_changed = redraw_count_changed(&list->shown, count);
    for (int i = 0; i < list->row_count; i++) {
        if (i < count) {
            char text[TEXT_LEN];
            ui_row_text(ui, view, i, text, sizeof text);
            bool selected = i == ui->row;
            bool disabled = !ui_row_enabled(ui, view, i);
            if (redraw_row_changed(&list->row_style[i].paint, selected, disabled, text)) {
                set_text(list->rows[i], text);
                paint_row(list->rows[i], &list->row_style[i], selected, disabled);
            }
            if (show_changed) {
                lv_obj_remove_flag(list->rows[i], LV_OBJ_FLAG_HIDDEN);
            }
        } else if (show_changed) {
            lv_obj_add_flag(list->rows[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    paint_banner(list->banner, &list->banner_color, ui, view);
}

static void render_system(const ui_model_t *ui, const ui_view_t *view, const scale_snapshot_t *scale,
                          const io_snapshot_t *io) {
    const device_profile_t *profile = device_profile();
    char text[TEXT_LEN];
    snprintf(text, sizeof text, "Scale link  %s", scale->last_ok ? "OK" : "Lost");
    set_text(s_system.rows[0], text);
    snprintf(text, sizeof text, "I/O link  %s", io->link_ok ? "OK" : "Lost");
    set_text(s_system.rows[1], text);
    snprintf(text, sizeof text, "Scale slave  %u", (unsigned)profile->scale.slave);
    set_text(s_system.rows[2], text);
    snprintf(text, sizeof text, "I/O slave  %u", (unsigned)profile->io.slave);
    set_text(s_system.rows[3], text);
    snprintf(text, sizeof text, "Baud  %u", (unsigned)profile->uart.baud);
    set_text(s_system.rows[4], text);
    snprintf(text, sizeof text, "Last scale  %s",
             scale->status_known ? modbus_status_name(scale->status) : "--");
    set_text(s_system.rows[5], text);
    snprintf(text, sizeof text, "Last I/O  %s", io->attempted ? modbus_status_name(io->status) : "--");
    set_text(s_system.rows[6], text);
    ui_relation_text(io->relation, io->relation_value, text, sizeof text);
    set_text(s_system.rows[7], text);
    for (int i = 0; i < s_system.row_count; i++) {
        const char *text_now = lv_label_get_text(s_system.rows[i]);
        if (redraw_row_changed(&s_system.row_style[i].paint, false, false, text_now)) {
            paint_row(s_system.rows[i], &s_system.row_style[i], false, false);
        }
        set_text_color_if_changed(s_system.rows[i], &s_system.row_style[i].text_color, 0xBDBDBD);
    }
    paint_banner(s_system.banner, &s_system.banner_color, ui, view);
}

void ui_view_init(void) {
    lv_theme_default_init(lv_display_get_default(), lv_color_hex(0x43A047), lv_color_hex(0x121212), true,
                           &lv_font_montserrat_14);
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x121212), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xFFFFFF), 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    s_dash.page = make_page();
    lv_obj_t *title = make_label(s_dash.page, &lv_font_montserrat_20, 0xFFFFFF);
    lv_label_set_text(title, "FISH SHREDDER");
    s_dash.state = make_label(s_dash.page, &lv_font_montserrat_14, 0x9E9E9E);
    s_dash.weight = make_label(s_dash.page, &lv_font_montserrat_28, 0xFFFFFF);
    s_dash.info = make_label(s_dash.page, &lv_font_montserrat_14, 0xBDBDBD);
    s_dash.target = make_label(s_dash.page, &lv_font_montserrat_14, 0x9E9E9E);
    s_dash.bar = lv_bar_create(s_dash.page);
    lv_obj_set_width(s_dash.bar, LV_PCT(100));
    lv_obj_set_height(s_dash.bar, 12);
    lv_bar_set_range(s_dash.bar, 0, 100);
    lv_obj_set_style_bg_color(s_dash.bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_dash.bar, lv_color_hex(0x43A047), LV_PART_INDICATOR);
    s_dash.instruction = make_label(s_dash.page, &lv_font_montserrat_20, 0xFFFFFF);
    s_dash.banner = make_label(s_dash.page, &lv_font_montserrat_14, 0xF9A825);

    s_auto.page = make_page();
    lv_obj_t *auto_title = make_label(s_auto.page, &lv_font_montserrat_20, 0xFFFFFF);
    lv_label_set_text(auto_title, "AUTO");
    s_auto.weight = make_label(s_auto.page, &lv_font_montserrat_28, 0xFFFFFF);
    for (int i = 0; i < UI_STEP_COUNT; i++) {
        s_auto.steps[i] = make_label(s_auto.page, &lv_font_montserrat_14, 0x424242);
    }
    s_auto.banner = make_label(s_auto.page, &lv_font_montserrat_14, 0xF9A825);

    make_list(&s_menu, "MENU", 4);
    make_list(&s_manual, "MANUAL", 5);
    make_list(&s_settings, "SETTINGS", 3);
    make_list(&s_batch, "BATCH", 8);
    make_list(&s_process, "PROCESS", 9);
    make_list(&s_system, "SYSTEM", 8);

    s_pages[UI_SCREEN_DASHBOARD] = s_dash.page;
    s_pages[UI_SCREEN_MENU] = s_menu.page;
    s_pages[UI_SCREEN_AUTO] = s_auto.page;
    s_pages[UI_SCREEN_MANUAL] = s_manual.page;
    s_pages[UI_SCREEN_SETTINGS] = s_settings.page;
    s_pages[UI_SCREEN_BATCH] = s_batch.page;
    s_pages[UI_SCREEN_PROCESS] = s_process.page;
    s_pages[UI_SCREEN_SYSTEM] = s_system.page;
}

void ui_view_render(const ui_model_t *ui, const machine_status_t *machine, const scale_snapshot_t *scale,
                    const io_snapshot_t *io, uint32_t now_ms) {
    ui_view_t view = logic_view(machine, scale, io, now_ms);
    switch (ui->screen) {
    case UI_SCREEN_MENU:
        render_list(&s_menu, ui, &view);
        break;
    case UI_SCREEN_AUTO:
        render_auto(ui, &view);
        break;
    case UI_SCREEN_MANUAL:
        render_list(&s_manual, ui, &view);
        break;
    case UI_SCREEN_SETTINGS:
        render_list(&s_settings, ui, &view);
        break;
    case UI_SCREEN_BATCH:
        render_list(&s_batch, ui, &view);
        break;
    case UI_SCREEN_PROCESS:
        render_list(&s_process, ui, &view);
        break;
    case UI_SCREEN_SYSTEM:
        render_system(ui, &view, scale, io);
        break;
    case UI_SCREEN_DASHBOARD:
    default:
        render_dashboard(ui, &view);
        break;
    }
    show_page(ui->screen);
}
