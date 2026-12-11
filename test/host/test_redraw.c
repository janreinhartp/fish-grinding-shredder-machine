#include "test_harness.h"
#include "hmi/redraw.h"

#include <string.h>

int g_failures = 0;

static void test_u32_same_value_is_unchanged(void) {
    redraw_u32_t slot;
    memset(&slot, 0, sizeof slot);
    EXPECT(redraw_u32_changed(&slot, 0xFFFFFF));
    EXPECT(!redraw_u32_changed(&slot, 0xFFFFFF));
    EXPECT(redraw_u32_changed(&slot, 0xE53935));
    EXPECT(!redraw_u32_changed(&slot, 0xE53935));
    EXPECT_EQ_INT(slot.value, 0xE53935);
}

static void test_row_paints_only_on_selection_disabled_or_text(void) {
    redraw_row_t row;
    memset(&row, 0, sizeof row);
    EXPECT(redraw_row_changed(&row, false, false, "Auto"));
    EXPECT(!redraw_row_changed(&row, false, false, "Auto"));
    EXPECT(redraw_row_changed(&row, true, false, "Auto"));
    EXPECT(!redraw_row_changed(&row, true, false, "Auto"));
    EXPECT(redraw_row_changed(&row, true, true, "Auto"));
    EXPECT(!redraw_row_changed(&row, true, true, "Auto"));
    EXPECT(redraw_row_changed(&row, true, true, "Manual"));
    EXPECT(!redraw_row_changed(&row, true, true, "Manual"));
}

static void test_row_count_changes_visibility(void) {
    redraw_count_t shown;
    memset(&shown, 0, sizeof shown);
    EXPECT(redraw_count_changed(&shown, 4));
    EXPECT(!redraw_count_changed(&shown, 4));
    EXPECT(redraw_count_changed(&shown, 3));
    EXPECT(!redraw_count_changed(&shown, 3));
}

int main(void) {
    test_u32_same_value_is_unchanged();
    test_row_paints_only_on_selection_disabled_or_text();
    test_row_count_changes_visibility();
    if (g_failures != 0) {
        fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
