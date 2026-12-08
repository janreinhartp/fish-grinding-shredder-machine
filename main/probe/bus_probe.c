#include "sdkconfig.h"
#include "probe/bus_probe.h"

#if CONFIG_BUS_PROBE

#include <stdio.h>

#include "common/crc16.h"
#include "device/board.h"
#include "device/profile.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "probe";

#define PROBE_PERIOD_MS 2000
#define PROBE_RX_WINDOW_MS 200
/* One 200 ms window at 9600 8N1 is at most 192 bytes. Stay under the UART RX buffer. */
#define PROBE_RX_MAX 240
#define PROBE_HEX_PER_LINE 16

/* Scale slave 1: read holding registers 0 and 1, function 0x03.
 * N4D8B08 slave 2: read register 0x00FD, count 1, function 0x03.
 * These are the only frames this task sends. */
static const uint8_t k_scale_frame[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x02, 0xC4, 0x0B};
static const uint8_t k_io_frame[] = {0x02, 0x03, 0x00, 0xFD, 0x00, 0x01, 0x15, 0xC9};

_Static_assert(sizeof k_scale_frame == 8, "scale probe frame length");
_Static_assert(sizeof k_io_frame == 8, "io probe frame length");

static uint8_t s_rx[PROBE_RX_MAX];

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* Function 0x03 only. 0x05, 0x06, 0x0F, and 0x10 are writes and are refused. */
static bool is_allowed_read(const uint8_t *frame, size_t len) {
    if (frame == NULL || len < 2) {
        return false;
    }
    uint8_t function = frame[1];
    if (function == 0x05 || function == 0x06 || function == 0x0F || function == 0x10) {
        return false;
    }
    return function == 0x03;
}

static void format_hex(char *out, size_t out_len, const uint8_t *data, size_t len) {
    size_t pos = 0;
    if (out_len == 0) {
        return;
    }
    out[0] = '\0';
    for (size_t i = 0; i < len; i++) {
        int wrote = snprintf(out + pos, out_len - pos, "%s%02X", (i == 0) ? "" : " ", data[i]);
        if (wrote < 0 || (size_t)wrote >= out_len - pos) {
            return;
        }
        pos += (size_t)wrote;
    }
}

static void log_tx(uint32_t t_ms, const uint8_t *tx, size_t tx_len) {
    char hex[3 * sizeof k_scale_frame + 1];
    format_hex(hex, sizeof hex, tx, tx_len);
    ESP_LOGI(TAG, "send t=%lu tx=%s", (unsigned long)t_ms, hex);
}

static void log_rx_bytes(const uint8_t *rx, int n) {
    char hex[3 * PROBE_HEX_PER_LINE + 1];
    for (int off = 0; off < n; off += PROBE_HEX_PER_LINE) {
        int chunk = n - off;
        if (chunk > PROBE_HEX_PER_LINE) {
            chunk = PROBE_HEX_PER_LINE;
        }
        format_hex(hex, sizeof hex, rx + off, (size_t)chunk);
        if (off == 0) {
            ESP_LOGI(TAG, "rx bytes=%s", hex);
        } else {
            ESP_LOGI(TAG, "rx bytes +%d=%s", off, hex);
        }
    }
}

static void classify(const uint8_t *rx, int n, const char **crc_label, const char **result) {
    bool crc_valid = false;
    if (n >= 2) {
        uint16_t crc = crc16_modbus(rx, (size_t)n - 2);
        crc_valid = rx[n - 2] == (uint8_t)(crc & 0xFF) && rx[n - 1] == (uint8_t)(crc >> 8);
        *crc_label = crc_valid ? "valid" : "invalid";
    } else {
        *crc_label = "none";
    }

    if (n == 0) {
        *result = "TIMEOUT";
    } else if (n < 5) {
        *result = "SHORT";
    } else if (!crc_valid) {
        *result = "CRC_BAD";
    } else {
        *result = "OK";
    }
}

/* Send one read, then log every byte that arrives in the next 200 ms.
 * The link write waits for TX done and flushes RX, which is the normal
 * firmware's transmit path. The window starts after that flush. */
static void exchange(const modbus_link_t *link, const uint8_t *tx, size_t tx_len) {
    uint32_t t_ms = now_ms();
    if (!is_allowed_read(tx, tx_len)) {
        uint8_t function = (tx != NULL && tx_len >= 2) ? tx[1] : 0;
        ESP_LOGI(TAG, "send t=%lu refused function 0x%02X", (unsigned long)t_ms, function);
        return;
    }

    log_tx(t_ms, tx, tx_len);
    if (link == NULL || link->write == NULL || link->write(link->ctx, tx, tx_len) != 0) {
        ESP_LOGI(TAG, "send t=%lu write=fail", (unsigned long)t_ms);
        return;
    }

    uart_port_t port = (uart_port_t)device_profile()->uart.port;
    int n = uart_read_bytes(port, s_rx, PROBE_RX_MAX, pdMS_TO_TICKS(PROBE_RX_WINDOW_MS));
    if (n < 0) {
        ESP_LOGI(TAG, "rx t=%lu read=fail", (unsigned long)t_ms);
        return;
    }

    const char *crc_label = "none";
    const char *result = "TIMEOUT";
    classify(s_rx, n, &crc_label, &result);
    ESP_LOGI(TAG, "rx t=%lu n=%d crc=%s result=%s%s", (unsigned long)t_ms, n, crc_label, result,
             (n == PROBE_RX_MAX) ? " truncated" : "");
    if (n > 0) {
        log_rx_bytes(s_rx, n);
    }
}

void bus_probe_task(void *arg) {
    (void)arg;
    const modbus_link_t *link = board_modbus_link();
    TickType_t wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(PROBE_PERIOD_MS);

    for (;;) {
        exchange(link, k_scale_frame, sizeof k_scale_frame);
        exchange(link, k_io_frame, sizeof k_io_frame);
        vTaskDelayUntil(&wake, period > 0 ? period : 1);
    }
}

#endif
