#include "modbus/boot_link.h"

#if defined(ESP_PLATFORM)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#define BOOT_WRITE_ATTEMPTS 3

static void pause_before_retry(void) {
#if defined(ESP_PLATFORM)
    vTaskDelay(pdMS_TO_TICKS(20));
#endif
}

static boot_link_result_t fail_write(boot_step_t step, modbus_status_t status) {
    boot_link_result_t result = {0};
    result.outcome = BOOT_LINK_WRITE_FAIL;
    result.step = step;
    result.status = status;
    result.confirmed = false;
    return result;
}

static modbus_status_t write_retry(const modbus_link_t *link, uint8_t slave, uint16_t reg,
                                   uint16_t value) {
    modbus_status_t status = MODBUS_ERR_ARGUMENT;
    for (int attempt = 0; attempt < BOOT_WRITE_ATTEMPTS; attempt++) {
        status = modbus_write_register(link, slave, reg, value);
        if (status == MODBUS_OK || status == MODBUS_ERR_ARGUMENT) {
            return status;
        }
        if (attempt + 1 < BOOT_WRITE_ATTEMPTS) {
            pause_before_retry();
        }
    }
    return status;
}

static boot_link_result_t read_back(const modbus_link_t *link, uint8_t slave, uint16_t relation_reg,
                                    uint8_t read_function, uint16_t required) {
    uint16_t value = 0;
    modbus_status_t status = modbus_read_registers(link, slave, read_function, relation_reg, 1, &value);
    boot_link_result_t result = {0};
    result.step = BOOT_STEP_READ;
    result.status = status;
    result.confirmed = false;
    if (status != MODBUS_OK) {
        result.outcome = BOOT_LINK_READ_FAIL;
        return result;
    }
    result.value = value;
    if (value != required) {
        result.outcome = BOOT_LINK_RELATION_WRONG;
        return result;
    }
    result.outcome = BOOT_LINK_PASS;
    result.confirmed = true;
    return result;
}

/* 0x00FE selects the baud. Value 5 is a factory reset back to self-locking. Never write it. */
static bool relation_reg_allowed(uint16_t relation_reg) {
    return relation_reg != BOOT_BAUD_REG;
}

static boot_link_result_t unlink_and_read(const modbus_link_t *link, uint8_t slave, uint16_t relation_reg,
                                          uint8_t read_function, uint16_t required) {
    if (!relation_reg_allowed(relation_reg)) {
        return fail_write(BOOT_STEP_UNLINK, MODBUS_ERR_ARGUMENT);
    }
    modbus_status_t status = write_retry(link, slave, relation_reg, BOOT_UNLINK_VALUE);
    if (status != MODBUS_OK) {
        return fail_write(BOOT_STEP_UNLINK, status);
    }
    return read_back(link, slave, relation_reg, read_function, required);
}

boot_link_result_t boot_link_prepare(const modbus_link_t *link, uint8_t slave, uint16_t relation_reg,
                                     uint8_t read_function, uint16_t required) {
    if (!relation_reg_allowed(relation_reg)) {
        return fail_write(BOOT_STEP_UNLINK, MODBUS_ERR_ARGUMENT);
    }
    modbus_status_t status = write_retry(link, slave, BOOT_CLOSE_ALL_REG, BOOT_CLOSE_ALL_VALUE);
    if (status != MODBUS_OK) {
        return fail_write(BOOT_STEP_CLOSE_ALL, status);
    }
    return unlink_and_read(link, slave, relation_reg, read_function, required);
}

boot_link_result_t boot_link_recover(const modbus_link_t *link, uint8_t slave, uint16_t relation_reg,
                                     uint8_t read_function, uint16_t required) {
    return unlink_and_read(link, slave, relation_reg, read_function, required);
}

bool boot_link_allows_outputs(const boot_link_result_t *result) {
    return result != NULL && result->outcome == BOOT_LINK_PASS && result->confirmed;
}
