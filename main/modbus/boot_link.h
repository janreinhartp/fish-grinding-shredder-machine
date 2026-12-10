#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "modbus/modbus_master.h"

/* Close-all command on register 0x0000. Datasheet: 0x0800 closes every channel. */
#define BOOT_CLOSE_ALL_REG 0x0000
#define BOOT_CLOSE_ALL_VALUE 0x0800
/* Unlink value written to the relationship register. 0x00FE is the baud register and is never written. */
#define BOOT_UNLINK_VALUE 0x0000
#define BOOT_BAUD_REG 0x00FE

typedef enum {
    BOOT_LINK_PASS = 0,
    BOOT_LINK_WRITE_FAIL,
    BOOT_LINK_READ_FAIL,
    BOOT_LINK_RELATION_WRONG,
} boot_link_outcome_t;

typedef enum {
    BOOT_STEP_NONE = 0,
    BOOT_STEP_CLOSE_ALL,
    BOOT_STEP_UNLINK,
    BOOT_STEP_READ,
} boot_step_t;

typedef struct {
    boot_link_outcome_t outcome;
    boot_step_t step;
    modbus_status_t status;
    uint16_t value; /* read-back when the read succeeded */
    bool confirmed; /* true only when the read-back matched `required` */
} boot_link_result_t;

/* Close-all, then write relation_reg = 0x0000, then read it back.
 * Each write is tried three times. A failed write stops the sequence and is not confirmed.
 * Register 0x00FE is refused and nothing is sent. */
boot_link_result_t boot_link_prepare(const modbus_link_t *link, uint8_t slave, uint16_t relation_reg,
                                     uint8_t read_function, uint16_t required);

/* Unlink and read-back only. Used when the I/O link returns after a boot that already closed all. */
boot_link_result_t boot_link_recover(const modbus_link_t *link, uint8_t slave, uint16_t relation_reg,
                                     uint8_t read_function, uint16_t required);

/* True only when the read-back matched. A wrong value or a failed read must not drive a channel. */
bool boot_link_allows_outputs(const boot_link_result_t *result);
