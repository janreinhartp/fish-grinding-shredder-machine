#include "test_harness.h"
#include "ui/panel_buttons.h"

int g_failures = 0;

static panel_press_t step(panel_buttons_t *buttons, uint32_t seq, bool green, bool red) {
    return panel_buttons_step(buttons, seq, green, red);
}

static void test_two_polls_fire_once(void) {
    panel_buttons_t buttons;
    panel_buttons_init(&buttons);
    panel_press_t press = step(&buttons, 1, true, false);
    EXPECT(!press.green);
    EXPECT(!press.red);
    press = step(&buttons, 2, true, false);
    EXPECT(press.green);
    EXPECT(!press.red);
    press = step(&buttons, 3, true, false);
    EXPECT(!press.green);
    press = step(&buttons, 3, true, false);
    EXPECT(!press.green);
}

static void test_release_arms_the_next_press(void) {
    panel_buttons_t buttons;
    panel_buttons_init(&buttons);
    (void)step(&buttons, 1, true, false);
    (void)step(&buttons, 2, true, false);
    panel_press_t press = step(&buttons, 3, false, false);
    EXPECT(!press.green);
    press = step(&buttons, 4, true, false);
    EXPECT(!press.green);
    press = step(&buttons, 5, true, false);
    EXPECT(press.green);
}

static void test_red_is_independent(void) {
    panel_buttons_t buttons;
    panel_buttons_init(&buttons);
    (void)step(&buttons, 1, false, true);
    panel_press_t press = step(&buttons, 2, true, true);
    EXPECT(!press.green);
    EXPECT(press.red);
    press = step(&buttons, 3, true, true);
    EXPECT(press.green);
    EXPECT(!press.red);
}

static void test_failed_poll_does_not_count(void) {
    panel_buttons_t buttons;
    panel_buttons_init(&buttons);
    panel_press_t press = step(&buttons, 0, true, true);
    EXPECT(!press.green);
    EXPECT(!press.red);
    press = step(&buttons, 1, true, false);
    EXPECT(!press.green);
    press = step(&buttons, 1, true, false);
    EXPECT(!press.green);
    press = step(&buttons, 2, true, false);
    EXPECT(press.green);
}

int main(void) {
    test_two_polls_fire_once();
    test_release_arms_the_next_press();
    test_red_is_independent();
    test_failed_poll_does_not_count();
    return g_failures == 0 ? 0 : 1;
}
