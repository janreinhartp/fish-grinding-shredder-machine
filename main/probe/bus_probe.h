#pragma once

/* Read-only RS485 probe. The app starts this instead of modbus_task when
 * CONFIG_BUS_PROBE is on. The task sends only the two function 0x03 frames. */
void bus_probe_task(void *arg);
