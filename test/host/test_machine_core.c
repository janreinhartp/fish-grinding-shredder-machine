#include "test_harness.h"
#include "machine/machine.h"

int g_failures = 0;

static const operator_event_t START_CMD = {CMD_START, false};

static const machine_status_t *st(const machine_core_t *core) {
    return machine_core_status(core);
}

static void feed(machine_core_t *core, uint32_t *now, int32_t grams, bool valid,
                 bool io_ok, bool start_allowed, const operator_event_t *cmd,
                 uint32_t duration_ms) {
    uint32_t start = *now;
    const operator_event_t *next = cmd;
    while ((*now - start) <= duration_ms) {
        scale_sample_t sample = {.grams = grams, .valid = valid, .fresh = valid};
        machine_core_step(core, *now, sample, io_ok, IO_RELATION_OK, start_allowed, next);
        next = NULL;
        *now += 10;
    }
}

static void once(machine_core_t *core, uint32_t *now, int32_t grams, bool valid,
                 bool io_ok, bool start_allowed, const operator_event_t *cmd) {
    scale_sample_t sample = {.grams = grams, .valid = valid, .fresh = valid};
    machine_core_step(core, *now, sample, io_ok, IO_RELATION_OK, start_allowed, cmd);
    *now += 10;
}

static void step_rel(machine_core_t *core, uint32_t *now, int32_t grams, bool io_ok,
                     io_relation_t relation, const operator_event_t *cmd) {
    scale_sample_t sample = {.grams = grams, .valid = true, .fresh = true};
    machine_core_step(core, *now, sample, io_ok, relation, true, cmd);
    *now += 10;
}

static uint32_t step_until(machine_core_t *core, uint32_t *now, int32_t grams,
                           machine_state_t target, int limit) {
    for (int i = 0; i < limit; i++) {
        uint32_t at = *now;
        once(core, now, grams, true, true, true, NULL);
        if (st(core)->state == target) {
            return at;
        }
    }
    EXPECT(0);
    return 0;
}

static void finish_boot(machine_core_t *core, uint32_t *now) {
    int guard = 0;
    while (st(core)->state == MACHINE_HOMING && guard++ < 8000) {
        once(core, now, 0, true, true, true, NULL);
    }
    EXPECT_EQ_INT(st(core)->state, MACHINE_TARE_NEEDED);
    EXPECT(!st(core)->tared);
    operator_event_t tare = {.type = CMD_TARE, .level = false};
    once(core, now, 0, true, true, true, &tare);
    EXPECT(st(core)->peel_request);
    EXPECT(!st(core)->empty_scale);
    machine_core_peel_result(core, true);
    EXPECT(st(core)->tared);
    EXPECT(!st(core)->peel_request);
    EXPECT_EQ_INT(st(core)->state, MACHINE_IDLE);
}

static void arm_at(machine_core_t *core, uint32_t *now, uint32_t stable_ms) {
    if (st(core)->state == MACHINE_HOMING || st(core)->state == MACHINE_TARE_NEEDED) {
        finish_boot(core, now);
    }
    feed(core, now, 100, true, true, true, NULL, stable_ms);
    EXPECT(st(core)->batch_armed);
    EXPECT_EQ_INT(st(core)->state, MACHINE_IDLE);
}

static void fast_motion(machine_settings_t *s) {
    s->grinder_startup_ms = 0;
    s->shredder_startup_ms = 0;
    s->door_dead_time_ms = 0;
}

/* Caller is on the step that just entered START_GRINDER. Startups, dead time, and door_open_ms are 0. */
static void reach_discharge(machine_core_t *core, uint32_t *now) {
    once(core, now, 26000, true, true, true, NULL);
    EXPECT_EQ_INT(st(core)->state, MACHINE_START_SHREDDER);
    EXPECT(st(core)->outputs.grinder);
    EXPECT(st(core)->outputs.shredder);
    once(core, now, 26000, true, true, true, NULL);
    EXPECT_EQ_INT(st(core)->state, MACHINE_OPEN_DOOR);
    EXPECT(!st(core)->outputs.door_open);
    once(core, now, 26000, true, true, true, NULL);
    EXPECT_EQ_INT(st(core)->state, MACHINE_OPEN_DOOR);
    EXPECT(st(core)->outputs.door_open);
    EXPECT(!st(core)->outputs.door_reverse);
    once(core, now, 26000, true, true, true, NULL);
    EXPECT_EQ_INT(st(core)->state, MACHINE_DISCHARGING);
    EXPECT(!st(core)->outputs.door_open);
    EXPECT(!st(core)->outputs.door_reverse);
    EXPECT(st(core)->outputs.grinder);
    EXPECT(st(core)->outputs.shredder);
}

static void enter_discharge(machine_core_t *core, uint32_t *now, const machine_settings_t *s) {
    machine_settings_t local = *s;
    fast_motion(&local);
    local.door_open_ms = 0;
    machine_core_init(core, &local);
    arm_at(core, now, local.stable_ms);
    feed(core, now, 26000, true, true, true, NULL, local.stable_ms);
    EXPECT_EQ_INT(st(core)->state, MACHINE_START_GRINDER);
    EXPECT(st(core)->outputs.grinder);
    EXPECT(!st(core)->outputs.door_open);
    reach_discharge(core, now);
}

static void test_boot_outputs_off_and_disarmed(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    EXPECT(machine_core_init(&core, &s));
    EXPECT_EQ_INT(st(&core)->state, MACHINE_HOMING);
    EXPECT(!st(&core)->tared);
    EXPECT(!st(&core)->batch_armed);
    EXPECT(!st(&core)->stopped);
    EXPECT(!st(&core)->cycle_complete);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    const char *name = machine_state_name(MACHINE_IDLE);
    EXPECT(name[0] == 'I' && name[1] == 'd' && name[2] == 'l' && name[3] == 'e' && name[4] == '\0');
}

static void test_invalid_settings_fall_back_to_defaults(void) {
    machine_core_t core;
    machine_settings_t bad = machine_settings_defaults();
    bad.tolerance_g = 0;
    EXPECT(!machine_core_init(&core, &bad));
    EXPECT_EQ_INT(core.settings.target_g, 25000);
    bad = machine_settings_defaults();
    EXPECT(machine_core_init(&core, &bad));
    bad.reset_threshold_g = bad.target_g;
    EXPECT(!machine_core_set_settings(&core, &bad));
    EXPECT_EQ_INT(core.settings.reset_threshold_g, 500);
    bad = machine_settings_defaults();
    bad.discharge_ms = 0;
    EXPECT(!machine_core_init(&core, &bad));
    EXPECT_EQ_INT(core.settings.discharge_ms, 10000);
}

static void test_stable_when_spread_within_tolerance(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    feed(&core, &now, 26000, true, true, false, NULL, 1900);
    EXPECT(!st(&core)->stable);
    feed(&core, &now, 26050, true, true, false, NULL, 100);
    EXPECT(st(&core)->stable);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->batch_armed);
}

static void test_window_resets_when_spread_exceeds_tolerance(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    feed(&core, &now, 26000, true, true, false, NULL, 0);
    feed(&core, &now, 26200, true, true, false, NULL, 1990);
    EXPECT(!st(&core)->stable);
    feed(&core, &now, 26200, true, true, false, NULL, 10);
    EXPECT(st(&core)->stable);
}

static void test_not_ready_when_latest_below_target(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    feed(&core, &now, 25050, true, true, true, NULL, 1000);
    feed(&core, &now, 24900, true, true, true, NULL, 2000);
    EXPECT(st(&core)->stable);
    EXPECT(st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
}

static void test_overshoot_runs_one_cycle(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.grinder_startup_ms = 0;
    s.shredder_startup_ms = 0;
    s.door_open_ms = 100;
    s.door_close_ms = 100;
    s.door_dead_time_ms = 0;
    s.discharge_ms = 5000;
    s.shredder_run_on_ms = 100;
    s.grinder_run_on_ms = 100;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 100);
    feed(&core, &now, 26400, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT_EQ_INT(st(&core)->trigger_weight_g, 26400);
    once(&core, &now, 26400, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_SHREDDER);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    once(&core, &now, 26400, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_OPEN_DOOR);
    EXPECT(!st(&core)->outputs.door_open);
    once(&core, &now, 26400, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    uint32_t open_at = now - 10;
    uint32_t process_at = step_until(&core, &now, 26400, MACHINE_DISCHARGING, 40);
    EXPECT_EQ_INT(process_at - open_at, 100);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    feed(&core, &now, 100, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    (void)step_until(&core, &now, 100, MACHINE_MOTOR_RUNON, 40);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    (void)step_until(&core, &now, 100, MACHINE_HOMING, 40);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    (void)step_until(&core, &now, 100, MACHINE_BATCH_COMPLETE, 40);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(st(&core)->cycle_complete);
    EXPECT_EQ_INT(machine_state_name(MACHINE_BATCH_COMPLETE)[0], 'C');
    feed(&core, &now, 100, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(st(&core)->batch_armed);
    EXPECT(st(&core)->cycle_complete);
    once(&core, &now, 600, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->cycle_complete);
}

static void test_shredder_stops_before_grinder(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.door_open_ms = 0;
    s.door_close_ms = 0;
    s.door_dead_time_ms = 0;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    feed(&core, &now, 100, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    once(&core, &now, 100, true, true, true, NULL);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_MOTOR_RUNON);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    uint32_t entered = now - 10;
    while (st(&core)->outputs.shredder) {
        once(&core, &now, 100, true, true, true, NULL);
    }
    EXPECT_EQ_INT((now - 10) - entered, 5000);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_MOTOR_RUNON);
    while (st(&core)->state == MACHINE_MOTOR_RUNON) {
        once(&core, &now, 100, true, true, true, NULL);
    }
    EXPECT_EQ_INT((now - 10) - entered, 8000);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_HOMING);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_BATCH_COMPLETE);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
}

static void test_zero_delay_one_step_per_state(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 10;
    fast_motion(&s);
    s.door_open_ms = 0;
    s.door_close_ms = 0;
    s.shredder_run_on_ms = 0;
    s.grinder_run_on_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 10);
    feed(&core, &now, 26000, true, true, true, NULL, 10);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    reach_discharge(&core, &now);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_MOTOR_RUNON);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_HOMING);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_BATCH_COMPLETE);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
}

static void test_scale_loss_before_latch_does_not_start(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    feed(&core, &now, 30000, false, true, true, NULL, 5000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->batch_armed);
    arm_at(&core, &now, 2000);
    feed(&core, &now, 30000, false, true, true, NULL, 5000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(st(&core)->batch_armed);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
}

static void test_scale_loss_during_process_does_not_finish(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.discharge_ms = 5000;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    feed(&core, &now, 0, false, true, true, NULL, 2000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    EXPECT(st(&core)->scale_warning);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->cycle_complete);
}

static void test_weight_stays_high_does_not_start_second_batch(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.discharge_ms = 5000;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->cycle_complete);
}

static void test_io_fault_and_ack(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    fast_motion(&s);
    s.door_open_ms = 5000;
    s.door_close_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 100);
    feed(&core, &now, 26400, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    once(&core, &now, 26400, true, true, true, NULL);
    once(&core, &now, 26400, true, true, true, NULL);
    once(&core, &now, 26400, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_OPEN_DOOR);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    once(&core, &now, 26400, true, false, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_LINK);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    operator_event_t ack = {.type = CMD_ACK_FAULT, .level = false};
    once(&core, &now, 26400, true, false, true, &ack);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 26400, true, true, true, &ack);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(!st(&core)->outputs.door_reverse);
}

static void test_stop_cancels_cycle(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    fast_motion(&s);
    s.door_open_ms = 5000;
    s.door_close_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 100);
    feed(&core, &now, 26400, true, true, true, NULL, 100);
    once(&core, &now, 26400, true, true, true, NULL);
    once(&core, &now, 26400, true, true, true, NULL);
    once(&core, &now, 26400, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_OPEN_DOOR);
    EXPECT(st(&core)->outputs.door_open);
    operator_event_t stop = {.type = CMD_STOP_CONFIRMED, .level = false};
    once(&core, &now, 26400, true, true, true, &stop);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->batch_armed);
    EXPECT(st(&core)->stopped);
    feed(&core, &now, 26400, true, true, true, NULL, 500);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(st(&core)->stopped);
    EXPECT(!st(&core)->batch_armed);
    feed(&core, &now, 100, true, true, true, NULL, 100);
    EXPECT(st(&core)->batch_armed);
    EXPECT(!st(&core)->stopped);
}

static void test_manual_only_from_idle_and_exit_forces_off(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.door_close_ms = 0;
    s.door_dead_time_ms = 0;
    s.discharge_ms = 5000;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    operator_event_t enter = {.type = CMD_ENTER_MANUAL, .level = false};
    once(&core, &now, 0, true, true, true, &enter);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_MANUAL);
    EXPECT(!st(&core)->batch_armed);
    operator_event_t shredder = {.type = CMD_SET_SHREDDER, .level = true};
    operator_event_t door = {.type = CMD_SET_DOOR, .level = true};
    once(&core, &now, 0, true, true, true, &shredder);
    once(&core, &now, 0, true, true, true, &door);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.grinder);
    operator_event_t leave = {.type = CMD_EXIT_MANUAL, .level = false};
    once(&core, &now, 0, true, true, true, &leave);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->batch_armed);

    fast_motion(&s);
    s.door_open_ms = 0;
    s.door_close_ms = 0;
    s.discharge_ms = 5000;
    EXPECT(machine_core_set_settings(&core, &s));
    arm_at(&core, &now, 100);
    feed(&core, &now, 26000, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    reach_discharge(&core, &now);
    once(&core, &now, 26000, true, true, true, &enter);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
}

static void test_settings_change_does_not_alter_latched_cycle(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    fast_motion(&s);
    s.door_open_ms = 2000;
    s.door_close_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 100);
    feed(&core, &now, 26400, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    once(&core, &now, 26400, true, true, true, NULL);
    once(&core, &now, 26400, true, true, true, NULL);
    once(&core, &now, 26400, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_open);
    uint32_t opened = now - 10;
    s.door_open_ms = 9000;
    EXPECT(machine_core_set_settings(&core, &s));
    uint32_t process_at = step_until(&core, &now, 26400, MACHINE_DISCHARGING, 400);
    EXPECT_EQ_INT(process_at - opened, 2000);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
}

static void test_start_not_allowed_blocks_start(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    feed(&core, &now, 26400, true, true, false, NULL, 2000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->batch_armed);
}

static void test_ready_weight_does_not_start_without_button(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    EXPECT(st(&core)->stable);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->batch_armed);
}

static void test_start_command_begins_cycle_when_ready(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT_EQ_INT(st(&core)->trigger_weight_g, 26400);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
}

static void test_start_command_ignored_until_armed(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    once(&core, &now, 26400, true, true, true, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->batch_armed);
    EXPECT(!st(&core)->outputs.grinder);
}

static void test_start_command_ignored_during_fault(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 2000);
    once(&core, &now, 100, true, false, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    once(&core, &now, 26400, true, true, true, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT(!st(&core)->outputs.grinder);
}

static void test_door_close_outlasts_run_on(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.door_open_ms = 0;
    s.door_close_ms = 300;
    s.door_dead_time_ms = 0;
    s.shredder_run_on_ms = 100;
    s.grinder_run_on_ms = 100;
    s.discharge_ms = 5000;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    feed(&core, &now, 100, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(st(&core)->outputs.grinder);
    uint32_t on_at = now - 10;
    uint32_t run_at = step_until(&core, &now, 100, MACHINE_MOTOR_RUNON, 80);
    EXPECT_EQ_INT(run_at - on_at, 300);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(st(&core)->outputs.grinder);
    uint32_t run_entered = now - 10;
    while (st(&core)->outputs.shredder || st(&core)->outputs.grinder) {
        once(&core, &now, 100, true, true, true, NULL);
    }
    EXPECT_EQ_INT((now - 10) - run_entered, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_HOMING);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    on_at = now - 10;
    while (st(&core)->outputs.door_reverse) {
        once(&core, &now, 100, true, true, true, NULL);
    }
    EXPECT_EQ_INT((now - 10) - on_at, 300);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_BATCH_COMPLETE);
    EXPECT(st(&core)->cycle_complete);
}

static void test_discharge_timeout_faults(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 500;
    s.door_open_ms = 0;
    s.discharge_ms = 1000;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    uint32_t entered = now - 10;
    while (st(&core)->state == MACHINE_DISCHARGING) {
        once(&core, &now, 26000, true, true, true, NULL);
    }
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_DISCHARGE_TIMEOUT);
    EXPECT_EQ_INT((now - 10) - entered, 1000);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->batch_armed);
}

static void test_empty_before_discharge_timeout_runs_on(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 200;
    s.door_open_ms = 0;
    s.door_close_ms = 0;
    s.discharge_ms = 1500;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    uint32_t entered = now - 10;
    while ((now - entered) < 1000) {
        once(&core, &now, 26000, true, true, true, NULL);
    }
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    feed(&core, &now, 100, true, true, true, NULL, 200);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(st(&core)->outputs.grinder);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_MOTOR_RUNON);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(st(&core)->outputs.grinder);
}

static void test_discharge_timeout_clear_needs_healthy_link(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 500;
    s.door_open_ms = 0;
    s.door_close_ms = 0;
    s.discharge_ms = 1000;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    while (st(&core)->state == MACHINE_DISCHARGING) {
        once(&core, &now, 26000, true, true, true, NULL);
    }
    EXPECT_EQ_INT(st(&core)->fault, FAULT_DISCHARGE_TIMEOUT);
    operator_event_t ack = {.type = CMD_ACK_FAULT, .level = false};
    once(&core, &now, 26000, true, false, true, &ack);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_DISCHARGE_TIMEOUT);
    once(&core, &now, 26000, true, true, true, &ack);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(!st(&core)->batch_armed);
    feed(&core, &now, 26000, true, true, true, NULL, 500);
    EXPECT(!st(&core)->batch_armed);
    feed(&core, &now, 100, true, true, true, NULL, 500);
    EXPECT(st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
}

static void test_discharge_timeout_uses_latched_cycle(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 500;
    s.door_open_ms = 0;
    s.discharge_ms = 2000;
    uint32_t now = 0;
    enter_discharge(&core, &now, &s);
    uint32_t entered = now - 10;
    s.discharge_ms = 1000;
    EXPECT(machine_core_set_settings(&core, &s));
    EXPECT_EQ_INT(core.cycle.discharge_ms, 2000);
    EXPECT_EQ_INT(core.settings.discharge_ms, 1000);
    while ((now - entered) < 1200) {
        once(&core, &now, 26000, true, true, true, NULL);
    }
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    while (st(&core)->state == MACHINE_DISCHARGING) {
        once(&core, &now, 26000, true, true, true, NULL);
    }
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_DISCHARGE_TIMEOUT);
    EXPECT_EQ_INT((now - 10) - entered, 2000);
}

static void ready_for_start(machine_core_t *core, uint32_t *now) {
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    s.door_dead_time_ms = 0;
    machine_core_init(core, &s);
    arm_at(core, now, 2000);
    EXPECT(st(core)->batch_armed);
    EXPECT_EQ_INT(st(core)->state, MACHINE_IDLE);
}

static void test_relation_wrong_faults_and_blocks_start(void) {
    machine_core_t core;
    uint32_t now = 0;
    ready_for_start(&core, &now);
    step_rel(&core, &now, 26400, true, IO_RELATION_WRONG, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_RELATIONSHIP);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
}

static void test_relation_unknown_blocks_start_without_fault(void) {
    machine_core_t core;
    uint32_t now = 0;
    ready_for_start(&core, &now);
    step_rel(&core, &now, 26400, true, IO_RELATION_UNKNOWN, &START_CMD);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(st(&core)->batch_armed);
    EXPECT(!st(&core)->outputs.door_open);

    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 500;
    s.door_open_ms = 0;
    s.discharge_ms = 5000;
    now = 0;
    enter_discharge(&core, &now, &s);
    step_rel(&core, &now, 26000, true, IO_RELATION_UNKNOWN, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_DISCHARGING);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
}

static void test_relation_ok_starts(void) {
    machine_core_t core;
    uint32_t now = 0;
    ready_for_start(&core, &now);
    feed(&core, &now, 26400, true, true, true, NULL, 2000);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
}

static void test_relation_clear_refused_until_ok(void) {
    machine_core_t core;
    uint32_t now = 0;
    ready_for_start(&core, &now);
    step_rel(&core, &now, 26400, true, IO_RELATION_WRONG, NULL);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_RELATIONSHIP);
    operator_event_t ack = {.type = CMD_ACK_FAULT, .level = false};
    step_rel(&core, &now, 26400, true, IO_RELATION_WRONG, &ack);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_RELATIONSHIP);
    step_rel(&core, &now, 26400, true, IO_RELATION_UNKNOWN, &ack);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_RELATIONSHIP);
    step_rel(&core, &now, 26400, false, IO_RELATION_OK, &ack);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_RELATIONSHIP);
    step_rel(&core, &now, 26400, true, IO_RELATION_OK, &ack);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(!st(&core)->batch_armed);
}

static void test_relation_fault_priority(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    machine_core_init(&core, &s);
    uint32_t now = 0;
    step_rel(&core, &now, 0, false, IO_RELATION_WRONG, &START_CMD);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_LINK);
    EXPECT(!st(&core)->outputs.door_open);

    s.stable_ms = 500;
    s.door_open_ms = 0;
    s.discharge_ms = 5000;
    now = 0;
    enter_discharge(&core, &now, &s);
    EXPECT(st(&core)->outputs.shredder);
    step_rel(&core, &now, 26000, true, IO_RELATION_WRONG, NULL);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_RELATIONSHIP);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);

    s.discharge_ms = 1000;
    now = 0;
    enter_discharge(&core, &now, &s);
    uint32_t entered = now - 10;
    while (st(&core)->state == MACHINE_DISCHARGING) {
        step_rel(&core, &now, 26000, true, IO_RELATION_OK, NULL);
    }
    EXPECT_EQ_INT(st(&core)->fault, FAULT_DISCHARGE_TIMEOUT);
    EXPECT_EQ_INT((now - 10) - entered, 1000);
}

static void test_relation_classify(void) {
    EXPECT_EQ_INT(io_relation_classify(false, 0x0001, 0x0000), IO_RELATION_UNKNOWN);
    EXPECT_EQ_INT(io_relation_classify(true, 0x0000, 0x0000), IO_RELATION_OK);
    EXPECT_EQ_INT(io_relation_classify(true, 0x0001, 0x0000), IO_RELATION_WRONG);
    EXPECT_EQ_INT(io_relation_classify(true, 0x0002, 0x0000), IO_RELATION_WRONG);
    EXPECT_EQ_INT(io_relation_classify(true, 0x0003, 0x0000), IO_RELATION_WRONG);
}

static void test_boot_homing_reverse_then_off(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 200;
    s.door_dead_time_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    once(&core, &now, 0, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_HOMING);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    uint32_t on_at = now - 10;
    uint32_t done = step_until(&core, &now, 0, MACHINE_TARE_NEEDED, 80);
    EXPECT_EQ_INT(done - on_at, 200);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->tared);
    EXPECT_EQ_INT(machine_state_name(MACHINE_HOMING)[0], 'H');
    EXPECT_EQ_INT(machine_state_name(MACHINE_TARE_NEEDED)[0], 'T');
}

static void test_boot_homing_waits_for_link(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 100;
    s.door_dead_time_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    once(&core, &now, 0, true, false, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_LINK);
    EXPECT(!st(&core)->outputs.door_reverse);
    feed(&core, &now, 0, true, false, true, NULL, 500);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 0, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    (void)step_until(&core, &now, 0, MACHINE_TARE_NEEDED, 40);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_NONE);
    EXPECT(!st(&core)->tared);
    EXPECT(!st(&core)->outputs.door_reverse);
}

static void test_tare_above_tolerance_sends_nothing(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    once(&core, &now, 0, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_TARE_NEEDED);
    operator_event_t tare = {.type = CMD_TARE, .level = false};
    once(&core, &now, 80, true, true, true, &tare);
    EXPECT(!st(&core)->peel_request);
    EXPECT(st(&core)->empty_scale);
    EXPECT(!st(&core)->tared);
    once(&core, &now, -40, true, true, true, &tare);
    EXPECT(st(&core)->peel_request);
    EXPECT(!st(&core)->empty_scale);
    machine_core_peel_result(&core, false);
    EXPECT(!st(&core)->tared);
    EXPECT(!st(&core)->peel_request);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_TARE_NEEDED);
}

static void test_interlock_dead_time(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    s.door_dead_time_ms = 500;
    s.door_manual_ms = 5000;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    operator_event_t enter = {.type = CMD_ENTER_MANUAL, .level = false};
    once(&core, &now, 0, true, true, true, &enter);
    operator_event_t fwd = {.type = CMD_DOOR_FORWARD, .level = false};
    once(&core, &now, 0, true, true, true, &fwd);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    operator_event_t rev = {.type = CMD_DOOR_REVERSE, .level = false};
    once(&core, &now, 0, true, true, true, &rev);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    feed(&core, &now, 0, true, true, true, NULL, 480);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 0, true, true, true, NULL);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(st(&core)->outputs.door_reverse);
}

static void test_auto_run_order(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.grinder_startup_ms = 100;
    s.shredder_startup_ms = 100;
    s.door_open_ms = 100;
    s.door_close_ms = 100;
    s.door_dead_time_ms = 0;
    s.discharge_ms = 1000;
    s.shredder_run_on_ms = 100;
    s.grinder_run_on_ms = 200;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 100);
    feed(&core, &now, 26000, true, true, false, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_START_GRINDER);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    (void)step_until(&core, &now, 26000, MACHINE_START_SHREDDER, 40);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.door_open);
    (void)step_until(&core, &now, 26000, MACHINE_OPEN_DOOR, 40);
    EXPECT(!st(&core)->outputs.door_open);
    once(&core, &now, 26000, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_OPEN_DOOR);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    (void)step_until(&core, &now, 26000, MACHINE_DISCHARGING, 40);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    feed(&core, &now, 100, true, true, true, NULL, 100);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_CLOSE_DOOR);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    (void)step_until(&core, &now, 100, MACHINE_MOTOR_RUNON, 40);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    (void)step_until(&core, &now, 100, MACHINE_HOMING, 40);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 100, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_HOMING);
    EXPECT(st(&core)->outputs.door_reverse);
    (void)step_until(&core, &now, 100, MACHINE_BATCH_COMPLETE, 40);
    EXPECT(!st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(st(&core)->cycle_complete);
}

static void test_fault_during_door_runs_reverse(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.stable_ms = 100;
    s.grinder_startup_ms = 0;
    s.shredder_startup_ms = 0;
    s.door_open_ms = 5000;
    s.door_close_ms = 200;
    s.door_dead_time_ms = 0;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    arm_at(&core, &now, 100);
    feed(&core, &now, 26000, true, true, true, NULL, 100);
    (void)step_until(&core, &now, 26000, MACHINE_OPEN_DOOR, 20);
    EXPECT(!st(&core)->outputs.door_open);
    once(&core, &now, 26000, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_OPEN_DOOR);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(st(&core)->outputs.grinder);
    EXPECT(st(&core)->outputs.shredder);
    once(&core, &now, 26000, true, false, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_LINK);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    once(&core, &now, 26000, true, true, true, NULL);
    EXPECT(st(&core)->outputs.door_reverse);
    EXPECT(!st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.shredder);
    EXPECT(!st(&core)->outputs.grinder);
    uint32_t on_at = now - 10;
    while (st(&core)->outputs.door_reverse) {
        once(&core, &now, 26000, true, true, true, NULL);
    }
    EXPECT_EQ_INT((now - 10) - on_at, 200);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(st(&core)->fault, FAULT_IO_LINK);
}

static void test_manual_door_is_timed(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    s.door_dead_time_ms = 0;
    s.door_manual_ms = 200;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    operator_event_t enter = {.type = CMD_ENTER_MANUAL, .level = false};
    once(&core, &now, 0, true, true, true, &enter);
    operator_event_t fwd = {.type = CMD_DOOR_FORWARD, .level = false};
    once(&core, &now, 0, true, true, true, &fwd);
    EXPECT(st(&core)->outputs.door_open);
    EXPECT(!st(&core)->outputs.door_reverse);
    uint32_t on_at = now - 10;
    while (st(&core)->outputs.door_open) {
        once(&core, &now, 0, true, true, true, NULL);
        EXPECT(!st(&core)->outputs.door_reverse);
    }
    EXPECT_EQ_INT((now - 10) - on_at, 200);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_MANUAL);
}

static void test_tare_refuses_only_above_positive_tolerance(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    s.tare_tolerance_g = 100;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    once(&core, &now, 0, true, true, true, NULL);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_TARE_NEEDED);
    operator_event_t tare = {.type = CMD_TARE, .level = false};

    once(&core, &now, -120, true, true, true, &tare);
    EXPECT(st(&core)->peel_request);
    EXPECT(!st(&core)->empty_scale);
    machine_core_peel_result(&core, true);
    EXPECT(st(&core)->tared);
    EXPECT(!st(&core)->peel_request);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);

    once(&core, &now, 101, true, true, true, &tare);
    EXPECT(!st(&core)->peel_request);
    EXPECT(st(&core)->empty_scale);
    EXPECT(st(&core)->tared);

    once(&core, &now, 100, true, true, true, NULL);
    EXPECT(!st(&core)->empty_scale);
    EXPECT(!st(&core)->peel_request);

    once(&core, &now, 100, true, true, true, &tare);
    EXPECT(st(&core)->peel_request);
    EXPECT(!st(&core)->empty_scale);
    machine_core_peel_result(&core, true);
    EXPECT(st(&core)->tared);

    once(&core, &now, 101, true, true, true, &tare);
    EXPECT(!st(&core)->peel_request);
    EXPECT(st(&core)->empty_scale);
    once(&core, &now, -120, true, true, true, &tare);
    EXPECT(st(&core)->peel_request);
    EXPECT(!st(&core)->empty_scale);
    machine_core_peel_result(&core, true);
    EXPECT(st(&core)->tared);
}

static void test_below_floor_fresh_tare_sends_peel(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    s.tare_tolerance_g = 100;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    scale_sample_t zero = {.grams = 0, .valid = true, .fresh = true};
    machine_core_step(&core, now, zero, true, IO_RELATION_OK, true, NULL);
    now += 10;
    EXPECT_EQ_INT(st(&core)->state, MACHINE_TARE_NEEDED);

    operator_event_t tare = {.type = CMD_TARE, .level = false};
    scale_sample_t stale = {.grams = -120, .valid = false, .fresh = false};
    machine_core_step(&core, now, stale, true, IO_RELATION_OK, true, &tare);
    now += 10;
    EXPECT(!st(&core)->peel_request);
    EXPECT(!st(&core)->tared);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_TARE_NEEDED);

    scale_sample_t below = {.grams = -120, .valid = false, .fresh = true};
    machine_core_step(&core, now, below, true, IO_RELATION_OK, true, &tare);
    EXPECT(st(&core)->peel_request);
    EXPECT(!st(&core)->empty_scale);
    machine_core_peel_result(&core, true);
    EXPECT(st(&core)->tared);
    EXPECT(!st(&core)->peel_request);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
}

static void test_negative_weight_floor(void) {
    machine_core_t core;
    machine_settings_t s = machine_settings_defaults();
    s.door_close_ms = 0;
    s.stable_ms = 100;
    s.tare_tolerance_g = 50;
    machine_core_init(&core, &s);
    uint32_t now = 0;
    finish_boot(&core, &now);
    EXPECT(!st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->latest_g, 0);

    feed(&core, &now, -51, true, true, true, NULL, 100);
    EXPECT(!st(&core)->stable);
    EXPECT(!st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->latest_g, 0);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.grinder);

    feed(&core, &now, -20, true, true, true, NULL, 100);
    EXPECT(st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->latest_g, -20);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT(!st(&core)->outputs.shredder);

    feed(&core, &now, -20, true, true, true, NULL, 100);
    EXPECT(st(&core)->stable);
    EXPECT(st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.grinder);
    EXPECT_EQ_INT(st(&core)->latest_g, -20);

    feed(&core, &now, -50, true, true, true, NULL, 100);
    EXPECT(st(&core)->stable);
    EXPECT(st(&core)->batch_armed);
    EXPECT_EQ_INT(st(&core)->latest_g, -50);
    EXPECT_EQ_INT(st(&core)->state, MACHINE_IDLE);
    EXPECT(!st(&core)->outputs.grinder);
}

static void test_state_names(void) {
    EXPECT_EQ_INT(machine_state_name(MACHINE_START_GRINDER)[0], 'S');
    EXPECT_EQ_INT(machine_state_name(MACHINE_FAULT)[0], 'F');
    EXPECT_EQ_INT(machine_state_name(MACHINE_MANUAL)[0], 'M');
}

int main(void) {
    test_boot_outputs_off_and_disarmed();
    test_invalid_settings_fall_back_to_defaults();
    test_stable_when_spread_within_tolerance();
    test_window_resets_when_spread_exceeds_tolerance();
    test_not_ready_when_latest_below_target();
    test_overshoot_runs_one_cycle();
    test_shredder_stops_before_grinder();
    test_door_close_outlasts_run_on();
    test_zero_delay_one_step_per_state();
    test_scale_loss_before_latch_does_not_start();
    test_scale_loss_during_process_does_not_finish();
    test_weight_stays_high_does_not_start_second_batch();
    test_io_fault_and_ack();
    test_stop_cancels_cycle();
    test_manual_only_from_idle_and_exit_forces_off();
    test_settings_change_does_not_alter_latched_cycle();
    test_start_not_allowed_blocks_start();
    test_ready_weight_does_not_start_without_button();
    test_start_command_begins_cycle_when_ready();
    test_start_command_ignored_until_armed();
    test_start_command_ignored_during_fault();
    test_discharge_timeout_faults();
    test_empty_before_discharge_timeout_runs_on();
    test_discharge_timeout_clear_needs_healthy_link();
    test_discharge_timeout_uses_latched_cycle();
    test_relation_wrong_faults_and_blocks_start();
    test_relation_unknown_blocks_start_without_fault();
    test_relation_ok_starts();
    test_relation_clear_refused_until_ok();
    test_relation_fault_priority();
    test_relation_classify();
    test_boot_homing_reverse_then_off();
    test_boot_homing_waits_for_link();
    test_tare_above_tolerance_sends_nothing();
    test_tare_refuses_only_above_positive_tolerance();
    test_below_floor_fresh_tare_sends_peel();
    test_interlock_dead_time();
    test_auto_run_order();
    test_fault_during_door_runs_reverse();
    test_manual_door_is_timed();
    test_negative_weight_floor();
    test_state_names();
    if (g_failures != 0) {
        fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
