#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Green and red are N4D8B08 inputs. A press is two fresh on polls, once per hold. */

typedef struct {
    uint32_t seen_seq;
    uint8_t green_count;
    uint8_t red_count;
    bool green_latched;
    bool red_latched;
} panel_buttons_t;

typedef struct {
    bool green;
    bool red;
} panel_press_t;

void panel_buttons_init(panel_buttons_t *buttons);

/* seq 0, and a repeated seq, are not new polls and cannot make a press. */
panel_press_t panel_buttons_step(panel_buttons_t *buttons, uint32_t seq, bool green_on, bool red_on);
