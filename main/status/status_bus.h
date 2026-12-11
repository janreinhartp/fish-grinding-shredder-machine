#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "machine/machine.h"
#include "modbus/modbus_master.h"

typedef struct {
    bool link_ok;
    bool attempted;
    modbus_status_t status; /* last output-write result; meaningful once attempted */
    bool green_on;          /* N4D8B08 input 1, register 0x0081, 0x0001 means pressed */
    bool red_on;            /* N4D8B08 input 2, register 0x0082 */
    uint32_t input_seq;     /* increments on a successful input read; 0 means none yet */
    io_relation_t relation; /* unknown until a 0x00FD read succeeds */
    uint16_t relation_value; /* last successful read; shown when relation is not unknown */
} io_snapshot_t;

typedef struct {
    int32_t grams;
    bool last_ok;
    bool have_sample;
    uint32_t sample_ms;
    modbus_status_t status; /* last modbus_read_registers result; meaningful once status_known */
    bool status_known;      /* false until the first scale transaction finishes */
} scale_snapshot_t;

/* Creates the mutex and the 8-deep operator event queue. Returns false on failure. */
bool status_bus_init(void);

void status_bus_set_machine(const machine_status_t *status);
machine_status_t status_bus_get_machine(void);

void status_bus_set_io(const io_snapshot_t *io);
io_snapshot_t status_bus_get_io(void);

void status_bus_set_scale(const scale_snapshot_t *scale);
scale_snapshot_t status_bus_get_scale(void);

void status_bus_set_settings(const machine_settings_t *settings);
machine_settings_t status_bus_get_settings(void);

void status_bus_set_start_allowed(bool allowed);
bool status_bus_get_start_allowed(void);

void status_bus_set_settings_save_failed(bool failed);
bool status_bus_get_settings_save_failed(void);

void status_bus_set_settings_reset(bool reset);
bool status_bus_get_settings_reset(void);

/* Non-blocking. send returns false when the queue is full; take returns false when empty. */
bool status_bus_send_command(const operator_event_t *event);
bool status_bus_take_command(operator_event_t *event);

/* Modbus reports one peel write. Control applies it once. */
void status_bus_set_peel_done(bool ok);
bool status_bus_take_peel_done(bool *ok);
