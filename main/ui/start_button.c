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

void ko_button_init(ko_button_t *button) {
    memset(button, 0, sizeof(*button));
}

ko_press_t ko_button_step(ko_button_t *button, uint32_t now_ms, uint8_t level_high, uint32_t long_press_ms) {
    bool pressed = (level_high == 0);
    if (!button->have_baseline) {
        button->have_baseline = true;
        return KO_NONE;
    }
    if (!pressed) {
        ko_press_t event = KO_NONE;
        if (button->hold && !button->long_sent) {
            event = KO_SHORT;
        }
        button->pending = false;
        button->hold = false;
        button->long_sent = false;
        return event;
    }
    if (button->hold) {
        if (!button->long_sent && (uint32_t)(now_ms - button->hold_ms) >= long_press_ms) {
            button->long_sent = true;
            return KO_LONG;
        }
        return KO_NONE;
    }
    if (!button->pending) {
        button->pending = true;
        button->pending_ms = now_ms;
        return KO_NONE;
    }
    if ((uint32_t)(now_ms - button->pending_ms) >= START_DEBOUNCE_MS) {
        button->hold = true;
        button->hold_ms = button->pending_ms;
        button->pending = false;
        if (long_press_ms == 0) {
            button->long_sent = true;
            return KO_LONG;
        }
    }
    return KO_NONE;
}
