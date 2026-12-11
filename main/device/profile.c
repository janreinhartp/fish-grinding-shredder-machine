#include "device/profile.h"

/* Edit these values and rebuild to commission a different scale or wiring. */
static const device_profile_t k_profile = {
    .uart = {
        .port = 1,
        .tx_pin = 15,
        .rx_pin = 16,
        .de_pin = 17,
        .use_de = true,
        .baud = 9600,
        .parity = PROFILE_PARITY_NONE,
    },
    .scale = {
        .slave = 1,
        .function = 0x03,
        .reg = 0,
        .count = 2,
        .decode = SCALE_DECODE_S32_LE_GRAMS,
    },
    .io = {
        .slave = 2,
        .function = 0x06, /* one register write per channel; address is 0x0001 + bit */
        .coil = 0,        /* unused by the 0x06 path */
        .count = 4,
        .input_function = 0x03,
        .input_reg = 0x0081,
        .input_count = 2,
        .relation_function = 0x03,
        .relation_reg = 0x00FD,
        .relation_count = 1,
        .relation_required = 0x0000,
    },
    .panel = {
        .width = 320,
        .height = 240,
        .sclk_pin = 4,
        .mosi_pin = 5,
        .miso_pin = 6,
        .cs_pin = 7,
        .dc_pin = 8,
        .rst_pin = 9,
        .backlight_pin = 10,
        .backlight_active_high = true,
        .swap_xy = true,
        .mirror_x = true,
        .mirror_y = false,
        .spi_host = 2,
    },
    .encoder = {
        .a_pin = 11,
        .b_pin = 12,
        .switch_pin = 13,
        .switch_active_low = true,
        .start_pin = 6,
        .start_active_low = true,
    },
    .timing = {
        .poll_ms = 100,
        .refresh_ms = 500,
        .stale_ms = 500,
        .timeout_ms = 100,
        .control_period_ms = 10,
        .long_press_ms = 800,
        .button_debounce_ms = 20,
        .quadrature_debounce_ms = 2,
        .steps_per_detent = 4,
    },
};

const device_profile_t *device_profile(void) {
    return &k_profile;
}
