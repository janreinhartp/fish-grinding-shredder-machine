#include "modbus/output_write.h"

#if defined(ESP_PLATFORM)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#define OUTPUT_WRITE_ATTEMPTS 3
#define OUTPUT_CMD_OPEN 0x0100
#define OUTPUT_CMD_CLOSE 0x0200

static void pause_before_retry(void) {
#if defined(ESP_PLATFORM)
    vTaskDelay(pdMS_TO_TICKS(20));
#else
    /* Host tests count the attempts and do not sleep. */
#endif
}

bool output_channel_command(unsigned bit, bool on, uint16_t *reg, uint16_t *value) {
    if (reg == NULL || value == NULL || bit >= OUTPUT_CHANNEL_COUNT) {
        return false;
    }
    *reg = (uint16_t)(bit + 1);
    *value = on ? OUTPUT_CMD_OPEN : OUTPUT_CMD_CLOSE;
    return true;
}

modbus_status_t output_write_channel_retry(const modbus_link_t *link, uint8_t slave,
                                           unsigned bit, bool on) {
    uint16_t reg = 0;
    uint16_t value = 0;
    if (!output_channel_command(bit, on, &reg, &value)) {
        return MODBUS_ERR_ARGUMENT;
    }
    modbus_status_t status = MODBUS_ERR_ARGUMENT;
    for (int attempt = 0; attempt < OUTPUT_WRITE_ATTEMPTS; attempt++) {
        status = modbus_write_register(link, slave, reg, value);
        if (status == MODBUS_OK || status == MODBUS_ERR_ARGUMENT) {
            return status;
        }
        if (attempt + 1 < OUTPUT_WRITE_ATTEMPTS) {
            pause_before_retry();
        }
    }
    return status;
}

modbus_status_t output_write_image(const modbus_link_t *link, uint8_t slave, uint8_t byte,
                                   uint16_t count) {
    if (count == 0 || count > OUTPUT_CHANNEL_COUNT) {
        return MODBUS_ERR_ARGUMENT;
    }
    modbus_status_t first_failure = MODBUS_OK;
    for (uint16_t bit = 0; bit < count; bit++) {
        bool on = ((byte >> bit) & 0x01) != 0;
        modbus_status_t status = output_write_channel_retry(link, slave, bit, on);
        if (status != MODBUS_OK && first_failure == MODBUS_OK) {
            first_failure = status;
        }
    }
    return first_failure;
}

bool output_write_accepted(modbus_status_t status) {
    return status == MODBUS_OK;
}

void output_confirm_apply(output_confirm_t *image, uint8_t wanted, bool accepted) {
    if (image == NULL) {
        return;
    }
    if (accepted) {
        image->known = true;
        image->byte = wanted;
    } else {
        image->known = false;
    }
}
