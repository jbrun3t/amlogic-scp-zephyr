/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT amlogic_meson_gx_uart

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/arch/cpu.h>

#define AMLOGIC_WFIFO	0x00
#define AMLOGIC_RFIFO	0x04
#define AMLOGIC_STATUS	0x0c
#define AMLOGIC_RX_EMPTY	BIT(20)
#define AMLOGIC_TX_FULL	BIT(21)

struct uart_amlogic_config {
	mm_reg_t base;
};

static int uart_amlogic_poll_in(const struct device *dev, unsigned char *c)
{
	const struct uart_amlogic_config *cfg = dev->config;

	if (sys_read32(cfg->base + AMLOGIC_STATUS) & AMLOGIC_RX_EMPTY) {
		return -1;
	}

	*c = sys_read32(cfg->base + AMLOGIC_RFIFO) & 0xff;

	return 0;
}

static void uart_amlogic_poll_out(const struct device *dev, unsigned char c)
{
	const struct uart_amlogic_config *cfg = dev->config;

	while (sys_read32(cfg->base + AMLOGIC_STATUS) & AMLOGIC_TX_FULL) {
	}

	sys_write32(c, cfg->base + AMLOGIC_WFIFO);
}

static DEVICE_API(uart, uart_amlogic_api) = {
	.poll_in = uart_amlogic_poll_in,
	.poll_out = uart_amlogic_poll_out,
};

#define UART_AMLOGIC_INIT(n)								\
	static const struct uart_amlogic_config uart_amlogic_config_##n = {		\
		.base = DT_INST_REG_ADDR(n),						\
	};										\
	DEVICE_DT_INST_DEFINE(n, NULL, NULL, NULL, &uart_amlogic_config_##n,		\
			      PRE_KERNEL_1, CONFIG_SERIAL_INIT_PRIORITY, &uart_amlogic_api);

DT_INST_FOREACH_STATUS_OKAY(UART_AMLOGIC_INIT)
