#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "device/profile.h"
#include "esp_log.h"
#include "lvgl.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hmi/encoder_hw.h"
#include "hmi/ui_view.h"
#include "settings/settings_store.h"
#include "status/status_bus.h"
#include "ui/encoder_decode.h"
#include "ui/panel_buttons.h"
#include "ui/start_button.h"
#include "ui/ui_logic.h"

static const char *TAG = "hmi";

#define HMI_PERIOD_MS 33

void hmi_task(void *arg);

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static ui_view_t current_view(uint32_t now) {
    machine_status_t machine = status_bus_get_machine();
    scale_snapshot_t scale = status_bus_get_scale();
    io_snapshot_t io = status_bus_get_io();
    const device_profile_t *profile = device_profile();
    ui_view_t view;
    memset(&view, 0, sizeof view);
    view.state = machine.state;
    view.fault = machine.fault;
    view.settings = status_bus_get_settings();
    view.target_g = view.settings.target_g;
    view.link_ok = io.link_ok;
    view.relation = io.relation;
    view.scale_ok = scale.have_sample && scale.last_ok && (now - scale.sample_ms) <= profile->timing.stale_ms;
    view.stable = machine.stable;
    view.armed = machine.batch_armed;
    view.stopped = machine.stopped;
    view.cycle_complete = machine.cycle_complete;
    view.scale_warning = machine.scale_warning;
    view.tared = machine.tared;
    view.empty_scale = machine.empty_scale;
    view.grams = view.scale_ok ? scale.grams : machine.latest_g;
    view.shredder = machine.outputs.shredder;
    view.grinder = machine.outputs.grinder;
    view.door = machine.outputs.door_open;
    return view;
}

static void send_command(const operator_event_t *command) {
    if (command->type != CMD_NONE && !status_bus_send_command(command)) {
        ESP_LOGW(TAG, "operator command %d dropped; queue full", (int)command->type);
    }
}

static void handle_event(ui_model_t *ui, const enc_event_t *event, uint32_t now) {
    ui_view_t view = current_view(now);
    if (event->type == ENC_SHORT) {
        ESP_LOGI(TAG, "encoder short press");
    }
    operator_event_t command = {.type = CMD_NONE, .level = false};
    ui_on_encoder(ui, &view, event, &command);
    send_command(&command);
}

/* Feed one sample and drain every event it yields. Time never runs backwards. */
static void feed(encoder_decode_t *dec, ui_model_t *ui, uint32_t *last_ms, uint32_t t, uint8_t a, uint8_t b,
                 uint8_t sw) {
    if ((int32_t)(t - *last_ms) < 0) {
        t = *last_ms;
    }
    *last_ms = t;
    enc_event_t event;
    while (encoder_decode_step(dec, t, a, b, sw, &event)) {
        handle_event(ui, &event, t);
    }
}

static void service_save(ui_model_t *ui) {
    if (!ui->save_requested) {
        return;
    }
    bool ok = settings_store_save(&ui->settings);
    if (ok) {
        status_bus_set_settings(&ui->settings);
        status_bus_set_settings_reset(false);
        status_bus_set_settings_save_failed(false);
    } else {
        status_bus_set_settings_save_failed(true);
        ESP_LOGE(TAG, "settings save failed");
    }
    ui_on_settings_saved(ui, ok);
}

void hmi_task(void *arg) {
    (void)arg;

    ui_model_t ui;
    machine_settings_t published = status_bus_get_settings();
    ui_init(&ui, &published);

    encoder_decode_t decoder;
    encoder_decode_init(&decoder);
    ko_button_t ok_button;
    ko_button_init(&ok_button);
    panel_buttons_t panel;
    panel_buttons_init(&panel);
    uint32_t last_ms = now_ms();

    ui_view_init();

    TickType_t wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(HMI_PERIOD_MS);

    for (;;) {
        encoder_sample_t sample;
        while (encoder_hw_take(&sample)) {
            feed(&decoder, &ui, &last_ms, sample.ms, sample.a, sample.b, sample.sw);
        }
        /* One more look at the latest levels so a held button can reach the long-press time. */
        encoder_sample_t latest = encoder_hw_latest();
        uint32_t now = now_ms();
        feed(&decoder, &ui, &last_ms, now, latest.a, latest.b, latest.sw);

        ko_press_t ko = ko_button_step(&ok_button, now, encoder_hw_start_level(),
                                       device_profile()->timing.long_press_ms);
        if (ko != KO_NONE) {
            ui_view_t view = current_view(now);
            operator_event_t command = {.type = CMD_NONE, .level = false};
            if (ko == KO_LONG) {
                ui_on_ko_long(&ui, &view, &command);
            } else {
                ui_on_confirm(&ui, &view, &command);
            }
            send_command(&command);
        }

        io_snapshot_t buttons = status_bus_get_io();
        panel_press_t press = panel_buttons_step(&panel, buttons.input_seq, buttons.green_on, buttons.red_on);
        if (press.red || press.green) {
            ui_view_t view = current_view(now);
            operator_event_t command = {.type = CMD_NONE, .level = false};
            if (press.red) {
                ui_on_stop(&ui, &view, &command);
            } else {
                ui_on_start(&ui, &view, &command);
            }
            send_command(&command);
        }

        service_save(&ui);
        status_bus_set_start_allowed(ui_start_allowed(&ui) && buttons.relation == IO_RELATION_OK);

        machine_status_t machine = status_bus_get_machine();
        scale_snapshot_t scale = status_bus_get_scale();
        io_snapshot_t io = status_bus_get_io();
        ui_view_render(&ui, &machine, &scale, &io, now);
        lv_timer_handler();

        vTaskDelayUntil(&wake, period > 0 ? period : 1);
    }
}
