#include "modbus/scale_tare.h"

modbus_status_t scale_tare_peel(const modbus_link_t *link, uint8_t slave) {
    return modbus_write_register(link, slave, SCALE_TARE_REG, SCALE_TARE_PEEL);
}
