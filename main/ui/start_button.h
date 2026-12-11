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

typedef struct {
    bool have_baseline;
    bool pending;
    bool hold;
    bool long_sent;
    uint32_t pending_ms;
    uint32_t hold_ms;
} ko_button_t;

typedef enum { KO_NONE = 0, KO_SHORT, KO_LONG } ko_press_t;

void ko_button_init(ko_button_t *button);
/* Short is a release before long_press_ms. Long fires once when the hold reaches it. */
ko_press_t ko_button_step(ko_button_t *button, uint32_t now_ms, uint8_t level_high, uint32_t long_press_ms);
