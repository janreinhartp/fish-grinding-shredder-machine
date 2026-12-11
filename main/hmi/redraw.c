#include "hmi/redraw.h"

#include <string.h>

bool redraw_u32_changed(redraw_u32_t *slot, uint32_t value) {
    if (slot->known && slot->value == value) {
        return false;
    }
    slot->known = true;
    slot->value = value;
    return true;
}

bool redraw_row_changed(redraw_row_t *slot, bool selected, bool disabled, const char *text) {
    if (text == NULL) {
        text = "";
    }
    if (slot->known && slot->selected == selected && slot->disabled == disabled &&
        strcmp(slot->text, text) == 0) {
        return false;
    }
    slot->known = true;
    slot->selected = selected;
    slot->disabled = disabled;
    strncpy(slot->text, text, REDRAW_TEXT_MAX - 1);
    slot->text[REDRAW_TEXT_MAX - 1] = '\0';
    return true;
}

bool redraw_count_changed(redraw_count_t *slot, int count) {
    if (slot->known && slot->count == count) {
        return false;
    }
    slot->known = true;
    slot->count = count;
    return true;
}
