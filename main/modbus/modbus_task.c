#include <stdbool.h>
#include <stdint.h>

#include "device/board.h"
#include "device/profile.h"
#include "device/scale_decode.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "modbus/boot_link.h"
#include "modbus/modbus_master.h"
#include "modbus/output_write.h"
#include "modbus/scale_tare.h"
#include "status/status_bus.h"

static const char *TAG = "modbus";

#define SCALE_REGS_MAX 8
#define COIL_SHREDDER_BIT 0x01
#define COIL_GRINDER_BIT 0x02
#define COIL_DOOR_BIT 0x04
#define COIL_DOOR_REV_BIT 0x08

void modbus_task(void *arg);

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static uint8_t coil_byte(const output_image_t *outputs) {
    uint8_t value = 0;
    if (outputs->shredder) {
        value |= COIL_SHREDDER_BIT;
    }
    if (outputs->grinder) {
        value |= COIL_GRINDER_BIT;
    }
    if (outputs->door_open) {
        value |= COIL_DOOR_BIT;
    }
    if (outputs->door_reverse) {
        value |= COIL_DOOR_REV_BIT;
    }
    return value;
}

/* One peel per peel_seq. The cancel value 0x0002 is never written. */
static void maybe_peel(const modbus_link_t *link, const profile_scale_t *cfg, uint32_t *sent_seq) {
    machine_status_t machine = status_bus_get_machine();
    if (!machine.peel_request || machine.peel_seq == 0 || machine.peel_seq == *sent_seq) {
        return;
    }
    modbus_status_t status = scale_tare_peel(link, cfg->slave);
    *sent_seq = machine.peel_seq;
    status_bus_set_peel_done(status == MODBUS_OK);
    if (status != MODBUS_OK) {
        ESP_LOGW(TAG, "tare peel failed (modbus status %d)", (int)status);
    }
}

static void poll_scale(const modbus_link_t *link, const profile_scale_t *cfg) {
    scale_snapshot_t snapshot = status_bus_get_scale();
    uint16_t regs[SCALE_REGS_MAX] = {0};
    int32_t grams = 0;

    modbus_status_t status = MODBUS_ERR_ARGUMENT;
    if (cfg->count > 0 && cfg->count <= SCALE_REGS_MAX) {
        status = modbus_read_registers(link, cfg->slave, cfg->function, cfg->reg, cfg->count, regs);
    }

    snapshot.status = status;
    snapshot.status_known = true;

    if (status == MODBUS_OK && scale_decode(cfg->decode, regs, cfg->count, &grams)) {
        snapshot.grams = grams;
        snapshot.last_ok = true;
        snapshot.have_sample = true;
        snapshot.sample_ms = now_ms();
    } else {
        snapshot.last_ok = false;
        ESP_LOGW(TAG, "scale read failed (modbus status %d)", (int)status);
    }
    status_bus_set_scale(&snapshot);
}

static void publish_link(bool link_ok, modbus_status_t status) {
    io_snapshot_t io = status_bus_get_io();
    io.link_ok = link_ok;
    io.attempted = true;
    io.status = status;
    status_bus_set_io(&io);
}

/* 0x00FD selects whether a button drives a relay by itself. Boot and link recovery
 * write 0x0000, then read it back. 0x00FE is the baud register and is never written
 * (value 5 is a factory reset back to self-locking). A failed read is a link failure,
 * not a wrong value.
 */
static void publish_relation(const profile_io_t *cfg, bool read_ok, uint16_t value) {
    io_snapshot_t io = status_bus_get_io();
    io.relation = io_relation_classify(read_ok, value, cfg->relation_required);
    if (read_ok) {
        io.relation_value = value;
    }
    status_bus_set_io(&io);
}

static void log_boot(const boot_link_result_t *boot, bool recovery) {
    if (boot->outcome == BOOT_LINK_WRITE_FAIL && boot->step == BOOT_STEP_CLOSE_ALL) {
        ESP_LOGW(TAG, "close-all failed (modbus status %d)", (int)boot->status);
        return;
    }
    if (!recovery) {
        ESP_LOGI(TAG, "close-all ok");
    }
    if (boot->outcome == BOOT_LINK_WRITE_FAIL && boot->step == BOOT_STEP_UNLINK) {
        ESP_LOGW(TAG, "unlink failed (modbus status %d)", (int)boot->status);
        return;
    }
    ESP_LOGI(TAG, "unlink ok");
    if (boot->outcome == BOOT_LINK_READ_FAIL) {
        ESP_LOGW(TAG, "relationship read failed (modbus status %d)", (int)boot->status);
    } else if (boot->outcome == BOOT_LINK_RELATION_WRONG) {
        ESP_LOGW(TAG, "relationship read-back 0x%04x", (unsigned)boot->value);
    } else {
        ESP_LOGI(TAG, "relationship read-back 0x%04x", (unsigned)boot->value);
    }
}

static void poll_inputs(const modbus_link_t *link, const profile_io_t *cfg) {
    if (cfg->input_count != 2) {
        return;
    }
    uint16_t regs[2] = {0, 0};
    modbus_status_t status =
        modbus_read_registers(link, cfg->slave, cfg->input_function, cfg->input_reg, cfg->input_count, regs);
    if (status != MODBUS_OK) {
        ESP_LOGW(TAG, "input read failed (modbus status %d)", (int)status);
        return;
    }
    io_snapshot_t io = status_bus_get_io();
    io.green_on = regs[0] == 0x0001;
    io.red_on = regs[1] == 0x0001;
    io.input_seq++;
    if (io.input_seq == 0) {
        io.input_seq = 1;
    }
    status_bus_set_io(&io);
}

static modbus_status_t write_outputs(const modbus_link_t *link, const profile_io_t *cfg, uint8_t byte) {
    return output_write_image(link, cfg->slave, byte, cfg->count);
}

void modbus_task(void *arg) {
    (void)arg;
    const device_profile_t *profile = device_profile();
    const modbus_link_t *link = board_modbus_link();

    output_confirm_t image = {0}; /* known only after the slave accepts image.byte */
    uint32_t last_write_ms = 0;
    bool boot_done = false;    /* close-all has completed once; later losses only unlink */
    bool inputs_trusted = false;
    bool link_was_ok = false; /* local; the snapshot starts true before any write */
    uint32_t sent_peel_seq = 0;

    TickType_t wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(profile->timing.poll_ms);

    for (;;) {
        poll_scale(link, &profile->scale);
        maybe_peel(link, &profile->scale, &sent_peel_seq);

        const profile_io_t *io_cfg = &profile->io;
        bool drive_outputs = link_was_ok;
        if (!link_was_ok) {
            /* Close-all, then unlink, then read-back, before any channel is driven.
             * After the first completed boot, a later link loss only unlinks and reads back. */
            boot_link_result_t boot = boot_done ? boot_link_recover(link, io_cfg->slave, io_cfg->relation_reg,
                                                                    io_cfg->relation_function, io_cfg->relation_required)
                                                : boot_link_prepare(link, io_cfg->slave, io_cfg->relation_reg,
                                                                    io_cfg->relation_function, io_cfg->relation_required);
            log_boot(&boot, boot_done);
            bool read_ok = boot.outcome == BOOT_LINK_PASS || boot.outcome == BOOT_LINK_RELATION_WRONG;
            publish_relation(io_cfg, read_ok, boot.value);
            output_confirm_apply(&image, image.byte, false);
            if (boot_link_allows_outputs(&boot)) {
                boot_done = true;
                inputs_trusted = true;
                drive_outputs = true;
            } else if (boot.outcome == BOOT_LINK_RELATION_WRONG) {
                /* Link answered. The relationship fault runs, and no channel is written. */
                boot_done = true;
                inputs_trusted = false;
                publish_link(true, boot.status);
                drive_outputs = false;
            } else {
                publish_link(false, boot.status);
                inputs_trusted = false;
                drive_outputs = false;
            }
        }

        if (drive_outputs) {
            machine_status_t machine = status_bus_get_machine();
            uint8_t wanted = coil_byte(&machine.outputs);
            uint32_t now = now_ms();
            bool refresh_due = (now - last_write_ms) >= profile->timing.refresh_ms;
            if (!image.known || wanted != image.byte || refresh_due) {
                modbus_status_t status = write_outputs(link, io_cfg, wanted);
                bool write_ok = output_write_accepted(status);
                publish_link(write_ok, status);
                link_was_ok = write_ok;
                output_confirm_apply(&image, wanted, write_ok);
                if (write_ok) {
                    last_write_ms = now;
                } else {
                    ESP_LOGW(TAG, "output write failed (modbus status %d)", (int)status);
                }
            }
        }

        if (inputs_trusted) {
            poll_inputs(link, io_cfg);
        }

        vTaskDelayUntil(&wake, period > 0 ? period : 1);
    }
}
