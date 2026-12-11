#pragma once
#include <stdint.h>

#include "modbus/modbus_master.h"

/* QLST peel. Function 0x06, register 0x0011, value 0x0001.
 * Slave 1 frame: 01 06 00 11 00 01 18 0F.
 * The cancel value 0x0002 is not sent. */
#define SCALE_TARE_REG 0x0011u
#define SCALE_TARE_PEEL 0x0001u

modbus_status_t scale_tare_peel(const modbus_link_t *link, uint8_t slave);
