#include "ui/start_button.h"

#include <string.h>

enum { START_DEBOUNCE_MS = 20 };

void start_button_init(start_button_t *button) {
    memset(button, 0, sizeof(*button));
}

bool start_button_step(start_button_t *button, uint32_t now_ms, uint8_t level_high) {
    bool pressed = (level_high == 0);
    if (!button->have_baseline) {
        button->have_baseline = true;
        button->down = pressed;
        return false;
    }
    if (!pressed) {
        button->down = false;
        button->pending = false;
        return false;
    }
    if (button->down) {
        button->pending = false;
        return false;
    }
    if (!button->pending || !button->pending_down) {
        button->pending = true;
        button->pending_down = true;
        button->pending_ms = now_ms;
        return false;
    }
    if ((uint32_t)(now_ms - button->pending_ms) >= START_DEBOUNCE_MS) {
        button->down = true;
        button->pending = false;
        return true;
    }
    return false;
}
