#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool have_baseline;
    bool down;
    bool pending;
    bool pending_down;
    uint32_t pending_ms;
} start_button_t;

void start_button_init(start_button_t *button);
/* level_high is the raw GPIO level. Active low: pressed when level_high is 0.
 * Returns true once when the debounced state becomes pressed. No repeat while held. */
bool start_button_step(start_button_t *button, uint32_t now_ms, uint8_t level_high);
