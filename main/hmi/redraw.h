#pragma once

#include <stdbool.h>
#include <stdint.h>

#define REDRAW_TEXT_MAX 96

typedef struct {
    bool known;
    uint32_t value;
} redraw_u32_t;

typedef struct {
    bool known;
    bool selected;
    bool disabled;
    char text[REDRAW_TEXT_MAX];
} redraw_row_t;

typedef struct {
    bool known;
    int count;
} redraw_count_t;

/* True when the caller should apply `value`. The same value again is false. */
bool redraw_u32_changed(redraw_u32_t *slot, uint32_t value);

/* True when selection, the disabled state, or the text differs from the last paint. */
bool redraw_row_changed(redraw_row_t *slot, bool selected, bool disabled, const char *text);

/* True when the visible row count differs, including the first call. */
bool redraw_count_changed(redraw_count_t *slot, int count);
