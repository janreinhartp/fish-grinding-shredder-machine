#include "test_harness.h"
#include "common/crc16.h"
#include "machine/machine.h"
#include "modbus/boot_link.h"
#include "modbus/modbus_master.h"
#include "modbus/output_write.h"
#include "modbus/scale_tare.h"

#include <string.h>

int g_failures = 0;

typedef struct {
    uint8_t tx[64];
    size_t tx_len;
    uint8_t frames[12][16];
    size_t frame_len[12];
    int frame_count;
    int write_calls;
    int write_result;
    uint8_t rx[64];
    size_t rx_len;
    int read_result_override;
    bool use_override;
    bool echo_last_tx;
    int drop_reads;
    bool supply_read;
    uint16_t read_value;
    bool fail_reg_enable;
    uint16_t fail_reg;
} fake_t;

static int fake_write(void *ctx, const uint8_t *data, size_t len) {
    fake_t *f = (fake_t *)ctx;
    f->write_calls++;
    if (f->write_result != 0) {
        return f->write_result;
    }
    if (len > sizeof f->tx) {
        len = sizeof f->tx;
    }
    memcpy(f->tx, data, len);
    f->tx_len = len;
    if (f->frame_count < 12 && len <= 16) {
        memcpy(f->frames[f->frame_count], data, len);
        f->frame_len[f->frame_count] = len;
        f->frame_count++;
    }
    return 0;
}

static int fake_read(void *ctx, uint8_t *data, size_t max_len, uint32_t timeout_ms) {
    fake_t *f = (fake_t *)ctx;
    (void)timeout_ms;
    if (f->drop_reads > 0) {
        f->drop_reads--;
        return 0;
    }
    if (f->fail_reg_enable && f->tx_len >= 4 && f->tx[1] == 0x06) {
        uint16_t reg = (uint16_t)((f->tx[2] << 8) | f->tx[3]);
        if (reg == f->fail_reg) {
            return 0;
        }
    }
    if (f->supply_read && f->tx_len >= 2 && f->tx[1] == 0x03 && max_len >= 7) {
        uint8_t reply[7] = {f->tx[0], 0x03, 0x02, (uint8_t)(f->read_value >> 8), (uint8_t)f->read_value};
        uint16_t crc = crc16_modbus(reply, 5);
        reply[5] = (uint8_t)(crc & 0xFF);
        reply[6] = (uint8_t)(crc >> 8);
        memcpy(data, reply, sizeof reply);
        return (int)sizeof reply;
    }
    if (f->echo_last_tx) {
        if (f->tx_len < 6 || max_len < 8) {
            return 0;
        }
        uint8_t echo[8];
        memcpy(echo, f->tx, 6);
        uint16_t crc = crc16_modbus(echo, 6);
        echo[6] = (uint8_t)(crc & 0xFF);
        echo[7] = (uint8_t)(crc >> 8);
        memcpy(data, echo, 8);
        return 8;
    }
    if (f->use_override) {
        return f->read_result_override;
    }
    size_t n = f->rx_len < max_len ? f->rx_len : max_len;
    memcpy(data, f->rx, n);
    return (int)n;
}

static void fake_init(fake_t *f, const uint8_t *rx, size_t rx_len) {
    memset(f, 0, sizeof *f);
    if (rx_len > 0) {
        memcpy(f->rx, rx, rx_len);
    }
    f->rx_len = rx_len;
}

static modbus_link_t make_link(fake_t *f) {
    modbus_link_t link = {fake_write, fake_read, f, 100};
    return link;
}

/* Expect the recorded TX frame to be `body` plus CRC (low byte first). */
static void expect_tx(const fake_t *f, const uint8_t *body, size_t body_len) {
    uint16_t crc = crc16_modbus(body, body_len);
    EXPECT_EQ_INT(f->tx_len, body_len + 2);
    EXPECT(memcmp(f->tx, body, body_len) == 0);
    EXPECT_EQ_INT(f->tx[body_len], crc & 0xFF);
    EXPECT_EQ_INT(f->tx[body_len + 1], crc >> 8);
}

static const uint8_t k_read_reply[] = {0x01, 0x03, 0x04, 0x00, 0x00, 0x67, 0x20, 0xD1, 0xDB};

static void test_read_ok(void) {
    fake_t f;
    fake_init(&f, k_read_reply, sizeof k_read_reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0xAAAA, 0xBBBB};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_OK);
    const uint8_t body[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x02};
    expect_tx(&f, body, sizeof body);
    EXPECT_EQ_INT(regs[0], 0x0000);
    EXPECT_EQ_INT(regs[1], 0x6720);
}

static void test_read_function_04(void) {
    uint8_t reply[9] = {0x01, 0x04, 0x04, 0x00, 0x00, 0x67, 0x20};
    uint16_t crc = crc16_modbus(reply, 7);
    reply[7] = crc & 0xFF;
    reply[8] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x04, 0, 2, regs), MODBUS_OK);
    EXPECT_EQ_INT(f.tx[1], 0x04);
    EXPECT_EQ_INT(regs[1], 0x6720);
}

static void test_read_bad_crc(void) {
    uint8_t reply[sizeof k_read_reply];
    memcpy(reply, k_read_reply, sizeof reply);
    reply[sizeof reply - 1] ^= 0xFF;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_CRC);
}

static void test_read_timeout(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_TIMEOUT);
}

static void test_read_exception(void) {
    const uint8_t reply[] = {0x01, 0x83, 0x02, 0xC0, 0xF1};
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_EXCEPTION);
}

static void test_read_short_frame(void) {
    const uint8_t reply[] = {0x01, 0x03, 0x04, 0x00};
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_LENGTH);
}

static void test_read_wrong_slave(void) {
    uint8_t reply[9] = {0x05, 0x03, 0x04, 0x00, 0x00, 0x67, 0x20};
    uint16_t crc = crc16_modbus(reply, 7);
    reply[7] = crc & 0xFF;
    reply[8] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_SLAVE);
}

static void test_read_wrong_function(void) {
    uint8_t reply[9] = {0x01, 0x04, 0x04, 0x00, 0x00, 0x67, 0x20};
    uint16_t crc = crc16_modbus(reply, 7);
    reply[7] = crc & 0xFF;
    reply[8] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_FUNCTION);
}

static void test_read_byte_count_mismatch(void) {
    /* Byte count 2 but caller asked for 2 registers (needs 4). Valid CRC. */
    uint8_t reply[7] = {0x01, 0x03, 0x02, 0x67, 0x20};
    uint16_t crc = crc16_modbus(reply, 5);
    reply[5] = crc & 0xFF;
    reply[6] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_LENGTH);
}

static void test_read_arguments(void) {
    fake_t f;
    fake_init(&f, k_read_reply, sizeof k_read_reply);
    modbus_link_t link = make_link(&f);
    uint16_t regs[9] = {0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 0, regs), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 9, regs), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x06, 0, 2, regs), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, NULL), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(modbus_read_registers(NULL, 1, 0x03, 0, 2, regs), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(f.write_calls, 0);
}

static void test_read_write_failure(void) {
    fake_t f;
    fake_init(&f, k_read_reply, sizeof k_read_reply);
    f.write_result = -1;
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_TRANSPORT);
}

static void test_read_negative_read(void) {
    fake_t f;
    fake_init(&f, k_read_reply, sizeof k_read_reply);
    f.use_override = true;
    f.read_result_override = -1;
    modbus_link_t link = make_link(&f);
    uint16_t regs[2] = {0, 0};
    EXPECT_EQ_INT(modbus_read_registers(&link, 1, 0x03, 0, 2, regs), MODBUS_ERR_TRANSPORT);
}

static void test_fc06_slave1_channel1_datasheet(void) {
    const uint8_t open_frame[] = {0x01, 0x06, 0x00, 0x01, 0x01, 0x00, 0xD9, 0x9A};
    fake_t f;
    fake_init(&f, open_frame, sizeof open_frame);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_register(&link, 1, 0x0001, 0x0100), MODBUS_OK);
    EXPECT_EQ_INT(f.tx_len, 8);
    EXPECT(memcmp(f.tx, open_frame, sizeof open_frame) == 0);

    const uint8_t close_frame[] = {0x01, 0x06, 0x00, 0x01, 0x02, 0x00, 0xD9, 0x6A};
    fake_init(&f, close_frame, sizeof close_frame);
    link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_register(&link, 1, 0x0001, 0x0200), MODBUS_OK);
    EXPECT_EQ_INT(f.tx_len, 8);
    EXPECT(memcmp(f.tx, close_frame, sizeof close_frame) == 0);
}

static void test_fc06_slave2_open_close(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_register(&link, 2, 0x0001, 0x0100), MODBUS_OK);
    const uint8_t open_body[] = {0x02, 0x06, 0x00, 0x01, 0x01, 0x00};
    expect_tx(&f, open_body, sizeof open_body);

    EXPECT_EQ_INT(modbus_write_register(&link, 2, 0x0001, 0x0200), MODBUS_OK);
    const uint8_t close_body[] = {0x02, 0x06, 0x00, 0x01, 0x02, 0x00};
    expect_tx(&f, close_body, sizeof close_body);
}

static void test_fc06_bad_echo(void) {
    uint8_t reply[8] = {0x02, 0x06, 0x00, 0x01, 0x02, 0x00};
    uint16_t crc = crc16_modbus(reply, 6);
    reply[6] = (uint8_t)(crc & 0xFF);
    reply[7] = (uint8_t)(crc >> 8);
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_register(&link, 2, 0x0001, 0x0100), MODBUS_ERR_FUNCTION);
}

static void test_fc06_arguments(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_register(NULL, 2, 0x0001, 0x0100), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(f.write_calls, 0);
}

static void expect_channel_frame(const fake_t *f, int index, uint8_t slave, uint16_t reg, uint16_t value) {
    const uint8_t body[] = {slave, 0x06, (uint8_t)(reg >> 8), (uint8_t)reg,
                            (uint8_t)(value >> 8), (uint8_t)value};
    uint16_t crc = crc16_modbus(body, sizeof body);
    EXPECT(index < f->frame_count);
    if (index >= f->frame_count) {
        return;
    }
    EXPECT_EQ_INT(f->frame_len[index], 8);
    EXPECT(memcmp(f->frames[index], body, sizeof body) == 0);
    EXPECT_EQ_INT(f->frames[index][6], crc & 0xFF);
    EXPECT_EQ_INT(f->frames[index][7], crc >> 8);
    EXPECT_EQ_INT(f->frames[index][1], 0x06);
}

static void test_channel_mapping_and_image(void) {
    uint16_t reg = 0;
    uint16_t value = 0;
    EXPECT(output_channel_command(0, true, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0001);
    EXPECT_EQ_INT(value, 0x0100);
    EXPECT(output_channel_command(0, false, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0001);
    EXPECT_EQ_INT(value, 0x0200);
    EXPECT(output_channel_command(1, true, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0002);
    EXPECT_EQ_INT(value, 0x0100);
    EXPECT(output_channel_command(1, false, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0002);
    EXPECT_EQ_INT(value, 0x0200);
    EXPECT(output_channel_command(2, true, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0003);
    EXPECT_EQ_INT(value, 0x0100);
    EXPECT(output_channel_command(2, false, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0003);
    EXPECT_EQ_INT(value, 0x0200);
    EXPECT(output_channel_command(3, true, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0004);
    EXPECT_EQ_INT(value, 0x0100);
    EXPECT(output_channel_command(3, false, &reg, &value));
    EXPECT_EQ_INT(reg, 0x0004);
    EXPECT_EQ_INT(value, 0x0200);
    EXPECT(!output_channel_command(4, true, &reg, &value));

    fake_t f;
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    modbus_link_t link = make_link(&f);
    /* Bit 0 shredder on, bit 1 grinder off, bit 2 door on. */
    EXPECT_EQ_INT(output_write_image(&link, 2, 0x05, 3), MODBUS_OK);
    EXPECT_EQ_INT(f.write_calls, 3);
    EXPECT_EQ_INT(f.frame_count, 3);
    expect_channel_frame(&f, 0, 2, 0x0001, 0x0100);
    expect_channel_frame(&f, 1, 2, 0x0002, 0x0200);
    expect_channel_frame(&f, 2, 2, 0x0003, 0x0100);

    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    link = make_link(&f);
    EXPECT_EQ_INT(output_write_image(&link, 1, 0x02, 3), MODBUS_OK);
    expect_channel_frame(&f, 0, 1, 0x0001, 0x0200);
    expect_channel_frame(&f, 1, 1, 0x0002, 0x0100);
    expect_channel_frame(&f, 2, 1, 0x0003, 0x0200);

    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    link = make_link(&f);
    /* Bit 3 is door reverse. The other channels are closed. */
    EXPECT_EQ_INT(output_write_image(&link, 2, 0x08, 4), MODBUS_OK);
    EXPECT_EQ_INT(f.frame_count, 4);
    expect_channel_frame(&f, 0, 2, 0x0001, 0x0200);
    expect_channel_frame(&f, 1, 2, 0x0002, 0x0200);
    expect_channel_frame(&f, 2, 2, 0x0003, 0x0200);
    expect_channel_frame(&f, 3, 2, 0x0004, 0x0100);

    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    link = make_link(&f);
    EXPECT_EQ_INT(output_write_image(&link, 2, 0x04, 4), MODBUS_OK);
    expect_channel_frame(&f, 2, 2, 0x0003, 0x0100);
    expect_channel_frame(&f, 3, 2, 0x0004, 0x0200);
}

static void test_fc06_retries_three_times(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    f.drop_reads = 2;
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(output_write_channel_retry(&link, 2, 0, true), MODBUS_OK);
    EXPECT_EQ_INT(f.write_calls, 3);

    fake_init(&f, NULL, 0);
    link = make_link(&f);
    EXPECT_EQ_INT(output_write_channel_retry(&link, 2, 0, true), MODBUS_ERR_TIMEOUT);
    EXPECT_EQ_INT(f.write_calls, 3);
    EXPECT_EQ_INT(output_write_image(&link, 2, 0x07, 0), MODBUS_ERR_ARGUMENT);
    EXPECT_EQ_INT(output_write_channel_retry(&link, 2, 4, true), MODBUS_ERR_ARGUMENT);
}

static void test_failed_write_does_not_confirm_and_faults(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    modbus_link_t link = make_link(&f);
    modbus_status_t status = output_write_image(&link, 2, 0x07, 3);
    EXPECT_EQ_INT(status, MODBUS_ERR_TIMEOUT);
    EXPECT(!output_write_accepted(status));
    EXPECT_EQ_INT(f.write_calls, 9);

    output_confirm_t image = {.known = true, .byte = 0x01};
    output_confirm_apply(&image, 0x07, output_write_accepted(status));
    EXPECT(!image.known);
    EXPECT_EQ_INT(image.byte, 0x01);

    machine_core_t core;
    machine_settings_t settings = machine_settings_defaults();
    EXPECT(machine_core_init(&core, &settings));
    scale_sample_t sample = {.grams = 0, .valid = true};
    machine_core_step(&core, 0, sample, output_write_accepted(status), IO_RELATION_OK, true, NULL);
    EXPECT_EQ_INT(machine_core_status(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(machine_core_status(&core)->fault, FAULT_IO_LINK);
    EXPECT(!machine_core_status(&core)->outputs.shredder);
    EXPECT(!machine_core_status(&core)->outputs.grinder);
    EXPECT(!machine_core_status(&core)->outputs.door_open);

    output_confirm_apply(&image, 0x07, true);
    EXPECT(image.known);
    EXPECT_EQ_INT(image.byte, 0x07);
}

static void test_write_single_coil_on(void) {
    uint8_t reply[8] = {0x02, 0x05, 0x00, 0x00, 0xFF, 0x00};
    uint16_t crc = crc16_modbus(reply, 6);
    reply[6] = crc & 0xFF;
    reply[7] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_single_coil(&link, 2, 0, true), MODBUS_OK);
    const uint8_t body[] = {0x02, 0x05, 0x00, 0x00, 0xFF, 0x00};
    expect_tx(&f, body, sizeof body);
}

static void test_write_single_coil_off(void) {
    uint8_t reply[8] = {0x02, 0x05, 0x00, 0x01, 0x00, 0x00};
    uint16_t crc = crc16_modbus(reply, 6);
    reply[6] = crc & 0xFF;
    reply[7] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_single_coil(&link, 2, 1, false), MODBUS_OK);
    const uint8_t body[] = {0x02, 0x05, 0x00, 0x01, 0x00, 0x00};
    expect_tx(&f, body, sizeof body);
}

static void test_write_single_coil_mismatch(void) {
    /* Echo says OFF though ON was sent; valid CRC. */
    uint8_t reply[8] = {0x02, 0x05, 0x00, 0x00, 0x00, 0x00};
    uint16_t crc = crc16_modbus(reply, 6);
    reply[6] = crc & 0xFF;
    reply[7] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_single_coil(&link, 2, 0, true), MODBUS_ERR_FUNCTION);
}

static void expect_exact_frame(const fake_t *f, int index, const uint8_t *frame, size_t len) {
    EXPECT(index < f->frame_count);
    if (index >= f->frame_count) {
        return;
    }
    EXPECT_EQ_INT(f->frame_len[index], len);
    EXPECT(memcmp(f->frames[index], frame, len) == 0);
}

static void test_boot_frames_and_order(void) {
    const uint8_t unlink_slave2[] = {0x02, 0x06, 0x00, 0xFD, 0x00, 0x00, 0x18, 0x09};
    const uint8_t read_slave2[] = {0x02, 0x03, 0x00, 0xFD, 0x00, 0x01, 0x15, 0xC9};
    const uint8_t close_body[] = {0x02, 0x06, 0x00, 0x00, 0x08, 0x00};
    uint16_t close_crc = crc16_modbus(close_body, sizeof close_body);
    uint8_t close_frame[8];
    memcpy(close_frame, close_body, sizeof close_body);
    close_frame[6] = (uint8_t)(close_crc & 0xFF);
    close_frame[7] = (uint8_t)(close_crc >> 8);

    fake_t f;
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    f.supply_read = true;
    f.read_value = 0x0000;
    modbus_link_t link = make_link(&f);
    boot_link_result_t boot = boot_link_prepare(&link, 2, 0x00FD, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_PASS);
    EXPECT(boot.confirmed);
    EXPECT(boot_link_allows_outputs(&boot));
    EXPECT_EQ_INT(boot.value, 0x0000);
    EXPECT_EQ_INT(f.frame_count, 3);
    expect_exact_frame(&f, 0, close_frame, sizeof close_frame);
    expect_exact_frame(&f, 1, unlink_slave2, sizeof unlink_slave2);
    expect_exact_frame(&f, 2, read_slave2, sizeof read_slave2);

    const uint8_t unlink_slave1[] = {0x01, 0x06, 0x00, 0xFD, 0x00, 0x00, 0x18, 0x3A};
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    f.supply_read = true;
    f.read_value = 0x0000;
    link = make_link(&f);
    boot = boot_link_prepare(&link, 1, 0x00FD, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_PASS);
    expect_exact_frame(&f, 1, unlink_slave1, sizeof unlink_slave1);

    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    f.supply_read = true;
    f.read_value = 0x0000;
    link = make_link(&f);
    boot = boot_link_recover(&link, 2, 0x00FD, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_PASS);
    EXPECT_EQ_INT(f.frame_count, 2);
    expect_exact_frame(&f, 0, unlink_slave2, sizeof unlink_slave2);
    expect_exact_frame(&f, 1, read_slave2, sizeof read_slave2);
}

static void test_boot_failed_write_does_not_pass(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    modbus_link_t link = make_link(&f);
    boot_link_result_t boot = boot_link_prepare(&link, 2, 0x00FD, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_WRITE_FAIL);
    EXPECT_EQ_INT(boot.step, BOOT_STEP_CLOSE_ALL);
    EXPECT(!boot.confirmed);
    EXPECT_EQ_INT(f.write_calls, 3);
    EXPECT_EQ_INT(f.frame_count, 3);
    for (int i = 0; i < f.frame_count; i++) {
        EXPECT_EQ_INT(f.frames[i][1], 0x06);
        EXPECT_EQ_INT(f.frames[i][2], 0x00);
        EXPECT_EQ_INT(f.frames[i][3], 0x00);
    }

    output_confirm_t image = {.known = true, .byte = 0x01};
    output_confirm_apply(&image, 0x07, boot.confirmed);
    EXPECT(!image.known);
    EXPECT_EQ_INT(image.byte, 0x01);

    machine_core_t core;
    machine_settings_t settings = machine_settings_defaults();
    EXPECT(machine_core_init(&core, &settings));
    scale_sample_t sample = {.grams = 0, .valid = true};
    machine_core_step(&core, 0, sample, false, IO_RELATION_UNKNOWN, true, NULL);
    EXPECT_EQ_INT(machine_core_status(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(machine_core_status(&core)->fault, FAULT_IO_LINK);
    EXPECT(!machine_core_status(&core)->outputs.shredder);
    EXPECT(!machine_core_status(&core)->outputs.grinder);
    EXPECT(!machine_core_status(&core)->outputs.door_open);

    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    f.fail_reg_enable = true;
    f.fail_reg = 0x00FD;
    link = make_link(&f);
    boot = boot_link_prepare(&link, 2, 0x00FD, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_WRITE_FAIL);
    EXPECT_EQ_INT(boot.step, BOOT_STEP_UNLINK);
    EXPECT(!boot.confirmed);
    EXPECT_EQ_INT(f.frames[0][3], 0x00);
    EXPECT(f.frame_count >= 2);
    EXPECT_EQ_INT(f.frames[1][2], 0x00);
    EXPECT_EQ_INT(f.frames[1][3], 0xFD);
    for (int i = 0; i < f.frame_count; i++) {
        EXPECT(f.frames[i][1] != 0x03);
    }

    fake_init(&f, NULL, 0);
    link = make_link(&f);
    boot = boot_link_prepare(&link, 2, 0x00FE, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_WRITE_FAIL);
    EXPECT_EQ_INT(boot.status, MODBUS_ERR_ARGUMENT);
    EXPECT(!boot.confirmed);
    EXPECT_EQ_INT(f.write_calls, 0);
}

static void test_boot_readback_0001_faults(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    f.supply_read = true;
    f.read_value = 0x0001;
    modbus_link_t link = make_link(&f);
    boot_link_result_t boot = boot_link_prepare(&link, 2, 0x00FD, 0x03, 0x0000);
    EXPECT_EQ_INT(boot.outcome, BOOT_LINK_RELATION_WRONG);
    EXPECT(!boot.confirmed);
    EXPECT_EQ_INT(boot.value, 0x0001);
    EXPECT(!boot_link_allows_outputs(&boot));
    EXPECT_EQ_INT(io_relation_classify(true, boot.value, 0x0000), IO_RELATION_WRONG);
    int writes_after_boot = f.write_calls;
    if (boot_link_allows_outputs(&boot)) {
        output_write_image(&link, 2, 0x07, 3);
    }
    EXPECT_EQ_INT(f.write_calls, writes_after_boot);
    for (int i = 0; i < f.frame_count; i++) {
        if (f.frames[i][1] != 0x06) {
            continue;
        }
        uint16_t reg = (uint16_t)((f.frames[i][2] << 8) | f.frames[i][3]);
        EXPECT(reg == 0x0000 || reg == 0x00FD);
    }

    machine_core_t core;
    machine_settings_t settings = machine_settings_defaults();
    EXPECT(machine_core_init(&core, &settings));
    scale_sample_t sample = {.grams = 0, .valid = true};
    machine_core_step(&core, 0, sample, true, io_relation_classify(true, boot.value, 0x0000), true, NULL);
    EXPECT_EQ_INT(machine_core_status(&core)->state, MACHINE_FAULT);
    EXPECT_EQ_INT(machine_core_status(&core)->fault, FAULT_IO_RELATIONSHIP);
    EXPECT(!machine_core_status(&core)->outputs.shredder);
    EXPECT(!machine_core_status(&core)->outputs.grinder);
    EXPECT(!machine_core_status(&core)->outputs.door_open);
}

static void test_write_single_coil_exception(void) {
    uint8_t reply[5] = {0x02, 0x85, 0x02};
    uint16_t crc = crc16_modbus(reply, 3);
    reply[3] = crc & 0xFF;
    reply[4] = crc >> 8;
    fake_t f;
    fake_init(&f, reply, sizeof reply);
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(modbus_write_single_coil(&link, 2, 0, true), MODBUS_ERR_EXCEPTION);
}

static void test_scale_peel_frame(void) {
    fake_t f;
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    modbus_link_t link = make_link(&f);
    EXPECT_EQ_INT(scale_tare_peel(&link, 1), MODBUS_OK);
    EXPECT_EQ_INT(f.frame_count, 1);
    const uint8_t frame[] = {0x01, 0x06, 0x00, 0x11, 0x00, 0x01, 0x18, 0x0F};
    EXPECT(memcmp(f.frames[0], frame, sizeof frame) == 0);
    expect_channel_frame(&f, 0, 1, 0x0011, 0x0001);

    machine_core_t core;
    machine_settings_t settings = machine_settings_defaults();
    settings.door_close_ms = 0;
    settings.door_dead_time_ms = 0;
    machine_core_init(&core, &settings);
    uint32_t now = 0;
    scale_sample_t sample = {.grams = 0, .valid = true, .fresh = true};
    machine_core_step(&core, now, sample, true, IO_RELATION_OK, true, NULL);
    EXPECT_EQ_INT(machine_core_status(&core)->state, MACHINE_TARE_NEEDED);
    EXPECT(!machine_core_status(&core)->tared);
    operator_event_t tare = {.type = CMD_TARE, .level = false};
    sample.grams = 40;
    machine_core_step(&core, now + 10, sample, true, IO_RELATION_OK, true, &tare);
    EXPECT(machine_core_status(&core)->peel_request);
    EXPECT(!machine_core_status(&core)->empty_scale);
    fake_init(&f, NULL, 0);
    f.echo_last_tx = true;
    link = make_link(&f);
    EXPECT_EQ_INT(scale_tare_peel(&link, 1), MODBUS_OK);
    EXPECT(memcmp(f.frames[0], frame, sizeof frame) == 0);
    machine_core_peel_result(&core, true);
    EXPECT(machine_core_status(&core)->tared);
    EXPECT(!machine_core_status(&core)->peel_request);

    machine_core_init(&core, &settings);
    machine_core_step(&core, 0, sample, true, IO_RELATION_OK, true, NULL);
    sample.grams = 80;
    machine_core_step(&core, 10, sample, true, IO_RELATION_OK, true, &tare);
    EXPECT(!machine_core_status(&core)->peel_request);
    EXPECT(machine_core_status(&core)->empty_scale);
    EXPECT(!machine_core_status(&core)->tared);
    EXPECT_EQ_INT(f.write_calls, 1);
}

int main(void) {
    test_read_ok();
    test_read_function_04();
    test_read_bad_crc();
    test_read_timeout();
    test_read_exception();
    test_read_short_frame();
    test_read_wrong_slave();
    test_read_wrong_function();
    test_read_byte_count_mismatch();
    test_read_arguments();
    test_read_write_failure();
    test_read_negative_read();
    test_fc06_slave1_channel1_datasheet();
    test_fc06_slave2_open_close();
    test_fc06_bad_echo();
    test_fc06_arguments();
    test_channel_mapping_and_image();
    test_scale_peel_frame();
    test_fc06_retries_three_times();
    test_failed_write_does_not_confirm_and_faults();
    test_write_single_coil_on();
    test_write_single_coil_off();
    test_write_single_coil_mismatch();
    test_write_single_coil_exception();
    test_boot_frames_and_order();
    test_boot_failed_write_does_not_pass();
    test_boot_readback_0001_faults();
    if (g_failures != 0) {
        fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
