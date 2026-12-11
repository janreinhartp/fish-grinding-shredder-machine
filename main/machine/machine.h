#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MACHINE_IDLE = 0,
    MACHINE_WEIGHT_VALIDATION,
    MACHINE_START_GRINDER,
    MACHINE_START_SHREDDER,
    MACHINE_OPEN_DOOR,
    MACHINE_DISCHARGING,
    MACHINE_CLOSE_DOOR,
    MACHINE_MOTOR_RUNON,
    MACHINE_BATCH_COMPLETE,
    MACHINE_MANUAL,
    MACHINE_HOMING,
    MACHINE_TARE_NEEDED,
    MACHINE_FAULT
} machine_state_t;

typedef enum {
    FAULT_NONE = 0,
    FAULT_IO_LINK,
    FAULT_DISCHARGE_TIMEOUT,
    FAULT_IO_RELATIONSHIP
} fault_cause_t;

/* Last read of the I/O module's input-to-output relationship (0x00FD). */
typedef enum {
    IO_RELATION_UNKNOWN = 0, /* not read yet, or the read failed */
    IO_RELATION_OK,          /* value is the required unrelated mode */
    IO_RELATION_WRONG        /* any other value */
} io_relation_t;

typedef enum {
    CMD_NONE = 0,
    CMD_START,
    CMD_ACK_FAULT,
    CMD_STOP_CONFIRMED,
    CMD_ENTER_MANUAL,
    CMD_EXIT_MANUAL,
    CMD_SET_SHREDDER,
    CMD_SET_GRINDER,
    CMD_SET_DOOR,
    CMD_DOOR_FORWARD,
    CMD_DOOR_REVERSE,
    CMD_TARE
} operator_cmd_t;

typedef struct {
    operator_cmd_t type;
    bool level;
} operator_event_t;

typedef struct {
    bool shredder;
    bool grinder;
    bool door_open;    /* channel 3, door forward */
    bool door_reverse; /* channel 4, door reverse */
} output_image_t;

typedef struct {
    int32_t grams;
    bool valid; /* fresh and at or above -tare_tolerance_g; control uses this */
    bool fresh; /* last successful read within stale_ms; no negative floor */
} scale_sample_t;

typedef struct {
    int32_t target_g;
    int32_t minimum_batch_g;
    int32_t tolerance_g;
    uint32_t stable_ms;
    int32_t reset_threshold_g;
    uint32_t grinder_startup_ms;
    uint32_t shredder_startup_ms;
    uint32_t door_open_ms;
    uint32_t discharge_ms;
    uint32_t door_close_ms;
    uint32_t shredder_run_on_ms;
    uint32_t grinder_run_on_ms;
    int32_t tare_tolerance_g;   /* placeholder grams; not a measured limit */
    uint32_t door_manual_ms;    /* placeholder; manual door run */
    uint32_t door_dead_time_ms; /* placeholder, TBD; both door channels off before a reversal */
} machine_settings_t;

typedef struct {
    machine_state_t state;
    fault_cause_t fault;
    output_image_t outputs;
    bool batch_armed;
    bool scale_warning;
    bool stopped;         /* set by a red stop; cleared when the machine arms again */
    bool cycle_complete;  /* set when a cycle finishes; cleared once weight rises to the reset threshold */
    bool stable;
    uint32_t stable_elapsed_ms;
    int32_t latest_g;
    int32_t trigger_weight_g;
    bool tared;          /* QLST peel accepted this power cycle; cleared on init */
    bool peel_request;   /* core wants one peel write; cleared when the result is applied */
    uint32_t peel_seq;   /* increments on each new peel request */
    bool empty_scale;    /* banner: weight was above +tare_tolerance_g */
} machine_status_t;

typedef struct {
    machine_settings_t settings;
    machine_settings_t cycle;
    machine_status_t status;
    uint32_t state_entered_ms;
    int32_t window_min_g;
    int32_t window_max_g;
    uint32_t window_start_ms;
    bool window_open;
    uint8_t door_goal;     /* 0 off, 1 forward, 2 reverse */
    uint8_t door_last_on;  /* last direction that was energized */
    bool door_wait;
    uint32_t door_wait_since;
    uint32_t door_on_since;
    bool boot_pending;
    bool cycle_homing;
    bool close_pending;
    bool manual_timing;
} machine_core_t;

machine_settings_t machine_settings_defaults(void);
bool machine_settings_valid(const machine_settings_t *settings);

bool machine_core_init(machine_core_t *core, const machine_settings_t *settings);
bool machine_core_set_settings(machine_core_t *core, const machine_settings_t *settings);

/* A failed read is unknown, not wrong. required is the unrelated value, 0x0000. */
io_relation_t io_relation_classify(bool read_ok, uint16_t value, uint16_t required);

void machine_core_step(machine_core_t *core, uint32_t now_ms, scale_sample_t scale, bool io_ok,
                       io_relation_t relation, bool start_allowed, const operator_event_t *command);

/* A failed peel leaves tare unset. ok sets Tared and leaves "Tare needed". */
void machine_core_peel_result(machine_core_t *core, bool ok);

const machine_status_t *machine_core_status(const machine_core_t *core);
const char *machine_state_name(machine_state_t state);
