#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "modbus/modbus_master.h"

#define OUTPUT_CHANNEL_COUNT 4

typedef struct {
    bool known; /* true only after the slave has accepted `byte` */
    uint8_t byte;
} output_confirm_t;

/* Bit 0 is register 0x0001 (shredder), bit 1 is 0x0002 (grinder), bit 2 is 0x0003
 * (door forward), bit 3 is 0x0004 (door reverse). A set bit sends 0x0100 (open).
 * A clear bit sends 0x0200 (close). Forward and reverse are never both set by the core. */
bool output_channel_command(unsigned bit, bool on, uint16_t *reg, uint16_t *value);

/* One function 0x06 write, tried three times. Returns the first success or the last error. */
modbus_status_t output_write_channel_retry(const modbus_link_t *link, uint8_t slave,
                                           unsigned bit, bool on);

/* Writes bits 0 .. count-1. Returns the first failure, or MODBUS_OK when every channel is accepted. */
modbus_status_t output_write_image(const modbus_link_t *link, uint8_t slave, uint8_t byte,
                                   uint16_t count);

bool output_write_accepted(modbus_status_t status);

/* On accept, stores `wanted` and marks it known. On reject, clears known and leaves `byte`. */
void output_confirm_apply(output_confirm_t *image, uint8_t wanted, bool accepted);
