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

static void test_ko_short_on_release_and_long_once(void) {
    ko_button_t button;
    ko_button_init(&button);
    EXPECT_EQ_INT(ko_button_step(&button, 0, 1, 800), KO_NONE);
    EXPECT_EQ_INT(ko_button_step(&button, 10, 0, 800), KO_NONE);
    EXPECT_EQ_INT(ko_button_step(&button, 30, 0, 800), KO_NONE);
    EXPECT_EQ_INT(ko_button_step(&button, 100, 1, 800), KO_SHORT);
    ko_button_init(&button);
    ko_button_step(&button, 0, 1, 800);
    ko_button_step(&button, 10, 0, 800);
    EXPECT_EQ_INT(ko_button_step(&button, 30, 0, 800), KO_NONE);
    EXPECT_EQ_INT(ko_button_step(&button, 810, 0, 800), KO_LONG);
    EXPECT_EQ_INT(ko_button_step(&button, 900, 0, 800), KO_NONE);
    EXPECT_EQ_INT(ko_button_step(&button, 910, 1, 800), KO_NONE);
}

int main(void) {
    test_press_after_20ms_fires_once();
    test_bounce_shorter_than_20ms_does_not_fire();
    test_second_press_fires_again();
    test_ko_short_on_release_and_long_once();
    if (g_failures != 0) {
        return 1;
    }
    return 0;
}
