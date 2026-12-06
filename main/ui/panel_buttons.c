#include "ui/panel_buttons.h"

void panel_buttons_init(panel_buttons_t *buttons) {
    buttons->seen_seq = 0;
    buttons->green_count = 0;
    buttons->red_count = 0;
    buttons->green_latched = false;
    buttons->red_latched = false;
}

static bool edge(uint8_t *count, bool *latched, bool on) {
    if (!on) {
        *count = 0;
        *latched = false;
        return false;
    }
    if (*count < 2) {
        (*count)++;
    }
    if (*count >= 2 && !*latched) {
        *latched = true;
        return true;
    }
    return false;
}

panel_press_t panel_buttons_step(panel_buttons_t *buttons, uint32_t seq, bool green_on, bool red_on) {
    panel_press_t press = {false, false};
    if (buttons == NULL || seq == 0 || seq == buttons->seen_seq) {
        return press;
    }
    buttons->seen_seq = seq;
    press.green = edge(&buttons->green_count, &buttons->green_latched, green_on);
    press.red = edge(&buttons->red_count, &buttons->red_latched, red_on);
    return press;
}
