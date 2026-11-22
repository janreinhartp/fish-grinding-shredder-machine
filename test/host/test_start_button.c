#include "test_harness.h"
#include "ui/start_button.h"

int g_failures = 0;

static void test_press_after_20ms_fires_once(void) {
    start_button_t button;
    start_button_init(&button);
    EXPECT(!start_button_step(&button, 0, 1));
    EXPECT(!start_button_step(&button, 10, 0));
    EXPECT(!start_button_step(&button, 29, 0));
    EXPECT(start_button_step(&button, 30, 0));
    EXPECT(!start_button_step(&button, 40, 0));
    EXPECT(!start_button_step(&button, 100, 0));
}

static void test_bounce_shorter_than_20ms_does_not_fire(void) {
    start_button_t button;
    start_button_init(&button);
    start_button_step(&button, 0, 1);
    start_button_step(&button, 5, 0);
    EXPECT(!start_button_step(&button, 20, 1));
    EXPECT(!start_button_step(&button, 50, 1));
}

static void test_second_press_fires_again(void) {
    start_button_t button;
    start_button_init(&button);
    start_button_step(&button, 0, 1);
    start_button_step(&button, 20, 0);
    EXPECT(start_button_step(&button, 40, 0));
    start_button_step(&button, 50, 1);
    EXPECT(!start_button_step(&button, 69, 0));
    EXPECT(start_button_step(&button, 90, 0));
}

int main(void) {
    test_press_after_20ms_fires_once();
    test_bounce_shorter_than_20ms_does_not_fire();
    test_second_press_fires_again();
    if (g_failures != 0) {
        return 1;
    }
    return 0;
}
