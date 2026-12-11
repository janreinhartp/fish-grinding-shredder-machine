#include "machine/machine.h"

#include <string.h>

enum { DOOR_OFF = 0, DOOR_FWD = 1, DOOR_REV = 2 };

static void outputs_off(machine_core_t *core) {
    core->status.outputs.shredder = false;
    core->status.outputs.grinder = false;
    core->status.outputs.door_open = false;
    core->status.outputs.door_reverse = false;
    core->door_goal = DOOR_OFF;
    core->door_wait = false;
    core->manual_timing = false;
}

static void clear_window(machine_core_t *core) {
    core->window_open = false;
    core->window_min_g = 0;
    core->window_max_g = 0;
    core->window_start_ms = 0;
    core->status.stable = false;
    core->status.stable_elapsed_ms = 0;
}

static void enter_state(machine_core_t *core, machine_state_t state, uint32_t now_ms) {
    core->status.state = state;
    core->state_entered_ms = now_ms;
}

static void enter_idle_disarmed(machine_core_t *core, uint32_t now_ms) {
    outputs_off(core);
    core->status.batch_armed = false;
    core->status.scale_warning = false;
    core->status.fault = FAULT_NONE;
    core->status.trigger_weight_g = 0;
    core->close_pending = false;
    core->cycle_homing = false;
    clear_window(core);
    enter_state(core, MACHINE_IDLE, now_ms);
}

static void enter_fault(machine_core_t *core, uint32_t now_ms, fault_cause_t cause) {
    outputs_off(core);
    core->status.fault = cause;
    core->status.cycle_complete = false;
    core->close_pending = true;
    core->cycle_homing = false;
    if (cause == FAULT_DISCHARGE_TIMEOUT) {
        core->status.batch_armed = false;
    }
    enter_state(core, MACHINE_FAULT, now_ms);
}

static void enter_manual(machine_core_t *core, uint32_t now_ms) {
    outputs_off(core);
    core->status.batch_armed = false;
    core->status.stopped = false;
    core->status.cycle_complete = false;
    core->status.scale_warning = false;
    core->status.fault = FAULT_NONE;
    clear_window(core);
    enter_state(core, MACHINE_MANUAL, now_ms);
}

static bool sample_ok(const machine_core_t *core, scale_sample_t scale) {
    return scale.valid && scale.grams >= -core->settings.tare_tolerance_g;
}

static void update_stability(machine_core_t *core, uint32_t now_ms, scale_sample_t scale) {
    if (!sample_ok(core, scale)) {
        clear_window(core);
        return;
    }
    core->status.latest_g = scale.grams;
    if (!core->window_open) {
        core->window_open = true;
        core->window_min_g = scale.grams;
        core->window_max_g = scale.grams;
        core->window_start_ms = now_ms;
    } else {
        if (scale.grams < core->window_min_g) {
            core->window_min_g = scale.grams;
        }
        if (scale.grams > core->window_max_g) {
            core->window_max_g = scale.grams;
        }
        if ((core->window_max_g - core->window_min_g) > core->settings.tolerance_g) {
            core->window_min_g = scale.grams;
            core->window_max_g = scale.grams;
            core->window_start_ms = now_ms;
        }
    }
    core->status.stable_elapsed_ms = now_ms - core->window_start_ms;
    core->status.stable = core->status.stable_elapsed_ms >= core->settings.stable_ms;
}

static bool batch_ready(const machine_core_t *core, scale_sample_t scale) {
    return sample_ok(core, scale) && scale.grams >= core->settings.minimum_batch_g &&
           scale.grams >= core->settings.target_g && core->status.stable;
}

static bool rearm_ready(const machine_core_t *core, scale_sample_t scale) {
    return core->status.tared && sample_ok(core, scale) && scale.grams < core->settings.reset_threshold_g &&
           core->status.stable;
}

static bool warns_on_scale_loss(machine_state_t state) {
    return state == MACHINE_OPEN_DOOR || state == MACHINE_DISCHARGING || state == MACHINE_CLOSE_DOOR ||
           state == MACHINE_MOTOR_RUNON || state == MACHINE_BATCH_COMPLETE;
}

static bool tracks_stability(machine_state_t state) {
    return state == MACHINE_IDLE || state == MACHINE_START_GRINDER || state == MACHINE_START_SHREDDER ||
           state == MACHINE_OPEN_DOOR || state == MACHINE_DISCHARGING || state == MACHINE_CLOSE_DOOR ||
           state == MACHINE_MOTOR_RUNON || state == MACHINE_BATCH_COMPLETE;
}

static void motors(machine_core_t *core, bool shredder, bool grinder) {
    core->status.outputs.shredder = shredder;
    core->status.outputs.grinder = grinder;
}

static void set_door_outputs(machine_core_t *core, uint8_t dir) {
    core->status.outputs.door_open = dir == DOOR_FWD;
    core->status.outputs.door_reverse = dir == DOOR_REV;
}

static uint8_t output_dir(const machine_core_t *core) {
    if (core->status.outputs.door_open) {
        return DOOR_FWD;
    }
    if (core->status.outputs.door_reverse) {
        return DOOR_REV;
    }
    return DOOR_OFF;
}

/* Forward and reverse are never both on. A reversal waits door_dead_time_ms with both off.
 * Turning a direction off is immediate. Starting the same direction again does not wait.
 */
static void service_door(machine_core_t *core, uint32_t now_ms) {
    if (core->status.outputs.door_open && core->status.outputs.door_reverse) {
        set_door_outputs(core, DOOR_OFF);
    }
    if (core->door_wait) {
        set_door_outputs(core, DOOR_OFF);
        if ((now_ms - core->door_wait_since) >= core->settings.door_dead_time_ms) {
            core->door_wait = false;
            set_door_outputs(core, core->door_goal);
            if (core->door_goal != DOOR_OFF) {
                core->door_last_on = core->door_goal;
                core->door_on_since = now_ms;
            }
        }
        return;
    }
    if (output_dir(core) == core->door_goal) {
        return;
    }
    if (core->door_goal == DOOR_OFF) {
        set_door_outputs(core, DOOR_OFF);
        return;
    }
    if (core->door_last_on != DOOR_OFF && core->door_last_on != core->door_goal &&
        core->settings.door_dead_time_ms > 0) {
        set_door_outputs(core, DOOR_OFF);
        core->door_wait = true;
        core->door_wait_since = now_ms;
        return;
    }
    set_door_outputs(core, core->door_goal);
    core->door_last_on = core->door_goal;
    core->door_on_since = now_ms;
}

static bool door_running(const machine_core_t *core, uint8_t dir) {
    return !core->door_wait && output_dir(core) == dir;
}

static bool door_ran_for(const machine_core_t *core, uint32_t now_ms, uint8_t dir, uint32_t duration_ms) {
    return door_running(core, dir) && (now_ms - core->door_on_since) >= duration_ms;
}

static void begin_grinder(machine_core_t *core, uint32_t now_ms) {
    core->cycle = core->settings;
    core->status.batch_armed = false;
    core->status.stopped = false;
    core->status.cycle_complete = false;
    core->status.trigger_weight_g = core->status.latest_g;
    core->status.scale_warning = false;
    motors(core, false, true);
    core->door_goal = DOOR_OFF;
    enter_state(core, MACHINE_START_GRINDER, now_ms);
}

static void finish_boot_home(machine_core_t *core, uint32_t now_ms) {
    core->boot_pending = false;
    core->door_goal = DOOR_OFF;
    core->status.fault = FAULT_NONE;
    enter_state(core, MACHINE_TARE_NEEDED, now_ms);
}

static void finish_cycle_home(machine_core_t *core, uint32_t now_ms) {
    core->cycle_homing = false;
    core->door_goal = DOOR_OFF;
    outputs_off(core);
    core->status.cycle_complete = true;
    core->status.fault = FAULT_NONE;
    clear_window(core);
    enter_state(core, MACHINE_BATCH_COMPLETE, now_ms);
}

static void enter_idle_armed_after_cycle(machine_core_t *core, uint32_t now_ms) {
    outputs_off(core);
    core->status.batch_armed = true;
    core->status.stopped = false;
    core->status.cycle_complete = true;
    core->status.scale_warning = false;
    core->status.fault = FAULT_NONE;
    clear_window(core);
    enter_state(core, MACHINE_IDLE, now_ms);
}

static bool due(const machine_core_t *core, uint32_t now_ms, uint32_t duration_ms) {
    return (now_ms - core->state_entered_ms) >= duration_ms;
}

static void request_peel(machine_core_t *core, scale_sample_t scale) {
    if (!scale.fresh) {
        return;
    }
    if (scale.grams > core->settings.tare_tolerance_g) {
        core->status.peel_request = false;
        core->status.empty_scale = true;
        return;
    }
    core->status.empty_scale = false;
    if (!core->status.peel_request) {
        core->status.peel_seq++;
        if (core->status.peel_seq == 0) {
            core->status.peel_seq = 1;
        }
        core->status.peel_request = true;
    }
}

static void start_manual_door(machine_core_t *core, uint8_t dir) {
    core->door_goal = dir;
    core->manual_timing = true;
}

bool machine_core_init(machine_core_t *core, const machine_settings_t *settings) {
    memset(core, 0, sizeof(*core));
    bool accepted = settings != NULL && machine_settings_valid(settings);
    core->settings = accepted ? *settings : machine_settings_defaults();
    core->cycle = core->settings;
    core->status.state = MACHINE_HOMING;
    core->status.fault = FAULT_NONE;
    core->boot_pending = true;
    return accepted;
}

bool machine_core_set_settings(machine_core_t *core, const machine_settings_t *settings) {
    if (settings == NULL || !machine_settings_valid(settings)) {
        return false;
    }
    core->settings = *settings;
    return true;
}

void machine_core_peel_result(machine_core_t *core, bool ok) {
    if (core == NULL) {
        return;
    }
    core->status.peel_request = false;
    if (!ok) {
        return;
    }
    core->status.tared = true;
    core->status.empty_scale = false;
    if (core->status.state == MACHINE_TARE_NEEDED) {
        enter_state(core, MACHINE_IDLE, core->state_entered_ms);
    }
}

const machine_status_t *machine_core_status(const machine_core_t *core) {
    return &core->status;
}

io_relation_t io_relation_classify(bool read_ok, uint16_t value, uint16_t required) {
    if (!read_ok) {
        return IO_RELATION_UNKNOWN;
    }
    return value == required ? IO_RELATION_OK : IO_RELATION_WRONG;
}

const char *machine_state_name(machine_state_t state) {
    switch (state) {
    case MACHINE_IDLE: return "Idle";
    case MACHINE_WEIGHT_VALIDATION: return "Weight check";
    case MACHINE_START_GRINDER: return "Start grinder";
    case MACHINE_START_SHREDDER: return "Start shredder";
    case MACHINE_OPEN_DOOR: return "Open door";
    case MACHINE_DISCHARGING: return "Process";
    case MACHINE_CLOSE_DOOR: return "Close door";
    case MACHINE_MOTOR_RUNON: return "Finish";
    case MACHINE_BATCH_COMPLETE: return "Cycle complete";
    case MACHINE_MANUAL: return "Manual";
    case MACHINE_HOMING: return "Homing door";
    case MACHINE_TARE_NEEDED: return "Tare needed";
    case MACHINE_FAULT: return "Fault";
    default: return "Unknown";
    }
}

static bool relationship_clear_ok(fault_cause_t fault, bool io_ok, io_relation_t relation) {
    if (!io_ok) {
        return false;
    }
    if (fault == FAULT_IO_RELATIONSHIP) {
        return relation == IO_RELATION_OK;
    }
    return true;
}

static void leave_fault_after_close(machine_core_t *core, uint32_t now_ms) {
    if (!core->status.tared) {
        core->boot_pending = false;
        core->status.fault = FAULT_NONE;
        core->status.batch_armed = false;
        enter_state(core, MACHINE_TARE_NEEDED, now_ms);
        return;
    }
    enter_idle_disarmed(core, now_ms);
}

static void service_fault(machine_core_t *core, uint32_t now_ms, bool io_ok, io_relation_t relation,
                          const operator_event_t *command) {
    motors(core, false, false);
    if (!io_ok) {
        /* The close cannot be sent until the link returns. */
        core->door_goal = DOOR_OFF;
        core->door_wait = false;
        set_door_outputs(core, DOOR_OFF);
    } else if (core->close_pending) {
        core->door_goal = DOOR_REV;
        service_door(core, now_ms);
        if (core->cycle.door_close_ms == 0) {
            if (!core->door_wait) {
                core->door_goal = DOOR_OFF;
                core->close_pending = false;
                service_door(core, now_ms);
            }
        } else if (door_ran_for(core, now_ms, DOOR_REV, core->cycle.door_close_ms)) {
            core->door_goal = DOOR_OFF;
            core->close_pending = false;
            service_door(core, now_ms);
        }
    } else {
        service_door(core, now_ms);
    }

    if (!core->close_pending && core->boot_pending && core->status.fault == FAULT_IO_LINK && io_ok) {
        finish_boot_home(core, now_ms);
        return;
    }
    if (!core->close_pending && command->type == CMD_ACK_FAULT &&
        relationship_clear_ok(core->status.fault, io_ok, relation)) {
        leave_fault_after_close(core, now_ms);
    }
}

static void service_manual(machine_core_t *core, uint32_t now_ms, const operator_event_t *command) {
    if (command->type == CMD_EXIT_MANUAL) {
        enter_idle_disarmed(core, now_ms);
        return;
    }
    if (command->type == CMD_SET_SHREDDER) {
        core->status.outputs.shredder = command->level;
    } else if (command->type == CMD_SET_GRINDER) {
        core->status.outputs.grinder = command->level;
    } else if (command->type == CMD_DOOR_FORWARD ||
               (command->type == CMD_SET_DOOR && command->level)) {
        start_manual_door(core, DOOR_FWD);
    } else if (command->type == CMD_DOOR_REVERSE ||
               (command->type == CMD_SET_DOOR && !command->level)) {
        start_manual_door(core, DOOR_REV);
    }
    if (core->manual_timing && door_running(core, core->door_goal) &&
        (now_ms - core->door_on_since) >= core->settings.door_manual_ms) {
        core->door_goal = DOOR_OFF;
        core->manual_timing = false;
    }
    service_door(core, now_ms);
}

void machine_core_step(machine_core_t *core, uint32_t now_ms, scale_sample_t scale, bool io_ok,
                       io_relation_t relation, bool start_allowed, const operator_event_t *command) {
    (void)start_allowed;
    operator_event_t none = {.type = CMD_NONE, .level = false};
    if (command == NULL) {
        command = &none;
    }

    if (sample_ok(core, scale)) {
        core->status.latest_g = scale.grams;
    }

    /* Link first, then a wrong relationship, then a discharge timeout inside that state. */
    if (!io_ok && core->status.state != MACHINE_FAULT) {
        enter_fault(core, now_ms, FAULT_IO_LINK);
        return;
    }
    if (relation == IO_RELATION_WRONG && core->status.state != MACHINE_FAULT) {
        enter_fault(core, now_ms, FAULT_IO_RELATIONSHIP);
        return;
    }

    if (core->status.state == MACHINE_FAULT) {
        service_fault(core, now_ms, io_ok, relation, command);
        return;
    }

    if (command->type == CMD_STOP_CONFIRMED && core->status.state != MACHINE_MANUAL &&
        core->status.state != MACHINE_TARE_NEEDED) {
        if (core->boot_pending && core->status.state == MACHINE_HOMING) {
            outputs_off(core);
            finish_boot_home(core, now_ms);
            return;
        }
        enter_idle_disarmed(core, now_ms);
        core->status.stopped = true;
        core->status.cycle_complete = false;
        return;
    }

    if (command->type == CMD_ENTER_MANUAL && core->status.state == MACHINE_IDLE) {
        enter_manual(core, now_ms);
        return;
    }

    if (core->status.state == MACHINE_MANUAL) {
        service_manual(core, now_ms, command);
        return;
    }

    if ((core->status.state == MACHINE_TARE_NEEDED || core->status.state == MACHINE_IDLE) &&
        command->type == CMD_TARE) {
        request_peel(core, scale);
    }

    if (tracks_stability(core->status.state)) {
        update_stability(core, now_ms, scale);
    }
    if (!sample_ok(core, scale) && warns_on_scale_loss(core->status.state)) {
        core->status.scale_warning = true;
    }
    if (core->status.empty_scale && scale.valid &&
        scale.grams <= core->settings.tare_tolerance_g) {
        core->status.empty_scale = false;
    }

    switch (core->status.state) {
    case MACHINE_HOMING:
        motors(core, false, false);
        if (core->cycle.door_close_ms == 0) {
            core->door_goal = DOOR_OFF;
            if (core->cycle_homing) {
                finish_cycle_home(core, now_ms);
            } else {
                finish_boot_home(core, now_ms);
            }
            break;
        }
        core->door_goal = DOOR_REV;
        if (door_ran_for(core, now_ms, DOOR_REV, core->cycle.door_close_ms)) {
            core->door_goal = DOOR_OFF;
            if (core->cycle_homing) {
                finish_cycle_home(core, now_ms);
            } else {
                finish_boot_home(core, now_ms);
            }
        }
        break;
    case MACHINE_TARE_NEEDED:
        motors(core, false, false);
        core->door_goal = DOOR_OFF;
        break;
    case MACHINE_IDLE:
        if (core->status.cycle_complete && sample_ok(core, scale) &&
            scale.grams >= core->settings.reset_threshold_g) {
            core->status.cycle_complete = false;
        }
        if (!core->status.batch_armed && rearm_ready(core, scale)) {
            core->status.batch_armed = true;
            core->status.stopped = false;
            core->status.scale_warning = false;
            clear_window(core);
        } else if (relation == IO_RELATION_OK && core->status.batch_armed && batch_ready(core, scale)) {
            begin_grinder(core, now_ms);
        }
        break;
    case MACHINE_START_GRINDER:
        motors(core, false, true);
        core->door_goal = DOOR_OFF;
        if (due(core, now_ms, core->cycle.grinder_startup_ms)) {
            motors(core, true, true);
            enter_state(core, MACHINE_START_SHREDDER, now_ms);
        }
        break;
    case MACHINE_START_SHREDDER:
        motors(core, true, true);
        core->door_goal = DOOR_OFF;
        if (due(core, now_ms, core->cycle.shredder_startup_ms)) {
            enter_state(core, MACHINE_OPEN_DOOR, now_ms);
        }
        break;
    case MACHINE_OPEN_DOOR:
        motors(core, true, true);
        core->door_goal = DOOR_FWD;
        if (core->cycle.door_open_ms == 0) {
            if (!core->door_wait && output_dir(core) == DOOR_FWD) {
                core->door_goal = DOOR_OFF;
                enter_state(core, MACHINE_DISCHARGING, now_ms);
            }
        } else if (door_ran_for(core, now_ms, DOOR_FWD, core->cycle.door_open_ms)) {
            core->door_goal = DOOR_OFF;
            enter_state(core, MACHINE_DISCHARGING, now_ms);
        }
        break;
    case MACHINE_DISCHARGING:
        motors(core, true, true);
        core->door_goal = DOOR_OFF;
        if (rearm_ready(core, scale)) {
            enter_state(core, MACHINE_CLOSE_DOOR, now_ms);
        } else if (due(core, now_ms, core->cycle.discharge_ms)) {
            enter_fault(core, now_ms, FAULT_DISCHARGE_TIMEOUT);
            return;
        }
        break;
    case MACHINE_CLOSE_DOOR:
        motors(core, true, true);
        core->door_goal = DOOR_REV;
        if (core->cycle.door_close_ms == 0) {
            if (!core->door_wait && output_dir(core) == DOOR_REV) {
                core->door_goal = DOOR_OFF;
                enter_state(core, MACHINE_MOTOR_RUNON, now_ms);
            }
        } else if (door_ran_for(core, now_ms, DOOR_REV, core->cycle.door_close_ms)) {
            core->door_goal = DOOR_OFF;
            enter_state(core, MACHINE_MOTOR_RUNON, now_ms);
        }
        break;
    case MACHINE_MOTOR_RUNON: {
        core->door_goal = DOOR_OFF;
        uint32_t elapsed = now_ms - core->state_entered_ms;
        core->status.outputs.shredder = elapsed < core->cycle.shredder_run_on_ms;
        core->status.outputs.grinder = elapsed < core->cycle.grinder_run_on_ms;
        if (!core->status.outputs.shredder && !core->status.outputs.grinder) {
            core->cycle_homing = true;
            core->door_goal = DOOR_OFF;
            enter_state(core, MACHINE_HOMING, now_ms);
        }
        break;
    }
    case MACHINE_BATCH_COMPLETE:
        motors(core, false, false);
        core->door_goal = DOOR_OFF;
        if (rearm_ready(core, scale)) {
            enter_idle_armed_after_cycle(core, now_ms);
        }
        break;
    case MACHINE_WEIGHT_VALIDATION:
    case MACHINE_MANUAL:
    case MACHINE_FAULT:
        break;
    }
    service_door(core, now_ms);
}
