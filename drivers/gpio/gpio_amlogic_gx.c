/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic GX GPIO bank: one bit per pin in an output-disable (EN_N), an output and an input
 * register (S905X datasheet, GPIO Register Information II). The AO bank keeps EN_N and the output
 * in one register, at different bits. The GX pin mux has one bit per function, not per pin: the
 * driver leaves it alone, and a pin routed to a function does not follow the driver.
 */

#define DT_DRV_COMPAT amlogic_meson_gx_gpio

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_utils.h>
#include <zephyr/irq.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

struct gpio_amlogic_gx_config {
	struct gpio_driver_config common;
	mm_reg_t en_n;
	mm_reg_t out;
	mm_reg_t in;
	uint8_t shift;		/* bit of pin 0 in en_n and in */
	uint8_t out_shift;	/* bit of pin 0 in out */
};

struct gpio_amlogic_gx_data {
	struct gpio_driver_data common;
};

static void rmw(mm_reg_t addr, uint32_t clr, uint32_t set)
{
	unsigned int key = irq_lock();

	sys_write32((sys_read32(addr) & ~clr) | set, addr);
	irq_unlock(key);
}

static void gpio_amlogic_gx_drive(const struct device *port, gpio_port_pins_t pins,
				  gpio_port_pins_t high)
{
	const struct gpio_amlogic_gx_config *cfg = port->config;

	rmw(cfg->out, pins << cfg->out_shift, (pins & high) << cfg->out_shift);
}

static int gpio_amlogic_gx_pin_configure(const struct device *port, gpio_pin_t pin,
					 gpio_flags_t flags)
{
	const struct gpio_amlogic_gx_config *cfg = port->config;
	gpio_port_pins_t bit = BIT(pin);

	if ((flags & (GPIO_SINGLE_ENDED | GPIO_PULL_UP | GPIO_PULL_DOWN)) != 0U ||
	    (flags & (GPIO_INPUT | GPIO_OUTPUT)) == 0U) {
		return -ENOTSUP;
	}

	if (flags & GPIO_OUTPUT) {
		if (flags & (GPIO_OUTPUT_INIT_HIGH | GPIO_OUTPUT_INIT_LOW)) {
			gpio_amlogic_gx_drive(port, bit, (flags & GPIO_OUTPUT_INIT_HIGH) ? bit : 0);
		}
		rmw(cfg->en_n, bit << cfg->shift, 0);
	} else {
		rmw(cfg->en_n, 0, bit << cfg->shift);
	}

	return 0;
}

static int gpio_amlogic_gx_port_get_raw(const struct device *port, gpio_port_value_t *value)
{
	const struct gpio_amlogic_gx_config *cfg = port->config;

	*value = (sys_read32(cfg->in) >> cfg->shift) & cfg->common.port_pin_mask;

	return 0;
}

static int gpio_amlogic_gx_port_set_masked_raw(const struct device *port, gpio_port_pins_t mask,
					       gpio_port_value_t value)
{
	gpio_amlogic_gx_drive(port, mask, value & mask);

	return 0;
}

static int gpio_amlogic_gx_port_set_bits_raw(const struct device *port, gpio_port_pins_t pins)
{
	gpio_amlogic_gx_drive(port, pins, pins);

	return 0;
}

static int gpio_amlogic_gx_port_clear_bits_raw(const struct device *port, gpio_port_pins_t pins)
{
	gpio_amlogic_gx_drive(port, pins, 0);

	return 0;
}

/* The datasheet gives the output bits as write-only: toggle from the pad level. */
static int gpio_amlogic_gx_port_toggle_bits(const struct device *port, gpio_port_pins_t pins)
{
	gpio_port_value_t level;

	gpio_amlogic_gx_port_get_raw(port, &level);
	gpio_amlogic_gx_drive(port, pins, ~level & pins);

	return 0;
}

static DEVICE_API(gpio, gpio_amlogic_gx_api) = {
	.pin_configure = gpio_amlogic_gx_pin_configure,
	.port_get_raw = gpio_amlogic_gx_port_get_raw,
	.port_set_masked_raw = gpio_amlogic_gx_port_set_masked_raw,
	.port_set_bits_raw = gpio_amlogic_gx_port_set_bits_raw,
	.port_clear_bits_raw = gpio_amlogic_gx_port_clear_bits_raw,
	.port_toggle_bits = gpio_amlogic_gx_port_toggle_bits,
};

#define GPIO_AMLOGIC_GX_INIT(n)								\
	static const struct gpio_amlogic_gx_config gpio_amlogic_gx_config_##n = {	\
		.common = GPIO_COMMON_CONFIG_FROM_DT_INST(n),				\
		.en_n = DT_INST_REG_ADDR_BY_NAME(n, en_n),				\
		.out = DT_INST_REG_ADDR_BY_NAME(n, out),				\
		.in = DT_INST_REG_ADDR_BY_NAME(n, in),					\
		.shift = DT_INST_PROP(n, amlogic_bit_offset),				\
		.out_shift = DT_INST_PROP(n, amlogic_out_bit_offset),			\
	};										\
	static struct gpio_amlogic_gx_data gpio_amlogic_gx_data_##n;			\
	DEVICE_DT_INST_DEFINE(n, NULL, NULL, &gpio_amlogic_gx_data_##n,			\
			      &gpio_amlogic_gx_config_##n, PRE_KERNEL_1,		\
			      CONFIG_GPIO_INIT_PRIORITY, &gpio_amlogic_gx_api);

DT_INST_FOREACH_STATUS_OKAY(GPIO_AMLOGIC_GX_INIT)
