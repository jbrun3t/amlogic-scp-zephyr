/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic Meson GPIO bank: one bit per pin in an output-disable (EN_N), an output and an input
 * register, and a 4-bit function select per pin in the pin mux registers (8 pins per register,
 * function 0 is GPIO). Open-drain pins drive low by enabling their output at 0 and release by
 * disabling it.
 */

#define DT_DRV_COMPAT amlogic_meson_gpio

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_utils.h>
#include <zephyr/irq.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

struct gpio_amlogic_config {
	struct gpio_driver_config common;
	mm_reg_t en_n;
	mm_reg_t out;
	mm_reg_t in;
	mm_reg_t mux;
	mm_reg_t pull_en;	/* 0 if not described */
	uint8_t shift;		/* bit of pin 0 in en_n/out/in */
	uint8_t mux_slot;	/* 4-bit mux slot of pin 0, counted from mux */
};

struct gpio_amlogic_data {
	struct gpio_driver_data common;
	gpio_port_pins_t open_drain;
};

static void rmw(mm_reg_t addr, uint32_t clr, uint32_t set)
{
	unsigned int key = irq_lock();

	sys_write32((sys_read32(addr) & ~clr) | set, addr);
	irq_unlock(key);
}

static void gpio_amlogic_drive(const struct device *port, gpio_port_pins_t pins,
			     gpio_port_pins_t high)
{
	const struct gpio_amlogic_config *cfg = port->config;
	struct gpio_amlogic_data *data = port->data;
	gpio_port_pins_t od = pins & data->open_drain;
	gpio_port_pins_t pp = pins & ~data->open_drain;

	rmw(cfg->out, (pins & ~high) << cfg->shift, (pp & high) << cfg->shift);
	/* open drain: released (output disabled) when high */
	rmw(cfg->en_n, (od & ~high) << cfg->shift, (od & high) << cfg->shift);
}

static int gpio_amlogic_pin_configure(const struct device *port, gpio_pin_t pin, gpio_flags_t flags)
{
	const struct gpio_amlogic_config *cfg = port->config;
	struct gpio_amlogic_data *data = port->data;
	unsigned int slot = cfg->mux_slot + pin;
	gpio_port_pins_t bit = BIT(pin);
	bool open_drain = (flags & GPIO_SINGLE_ENDED) && (flags & GPIO_LINE_OPEN_DRAIN);

	if (((flags & GPIO_SINGLE_ENDED) && !open_drain) ||
	    (flags & (GPIO_PULL_UP | GPIO_PULL_DOWN)) != 0U ||
	    (flags & (GPIO_INPUT | GPIO_OUTPUT)) == 0U) {
		return -ENOTSUP;
	}

	rmw(cfg->mux + 4 * (slot / 8), 0xfu << (4 * (slot % 8)), 0);

	if (flags & GPIO_OUTPUT) {
		if (open_drain) {
			data->open_drain |= bit;
		} else {
			data->open_drain &= ~bit;
		}
		if (flags & (GPIO_OUTPUT_INIT_HIGH | GPIO_OUTPUT_INIT_LOW)) {
			gpio_amlogic_drive(port, bit, (flags & GPIO_OUTPUT_INIT_HIGH) ? bit : 0);
		}
		if (!(data->open_drain & bit)) {
			rmw(cfg->en_n, bit << cfg->shift, 0);
		}
	} else {
		data->open_drain &= ~bit;
		rmw(cfg->en_n, 0, bit << cfg->shift);
	}

	if (cfg->pull_en != 0U) {
		rmw(cfg->pull_en, bit << cfg->shift, 0);
	}

	return 0;
}

static int gpio_amlogic_port_get_raw(const struct device *port, gpio_port_value_t *value)
{
	const struct gpio_amlogic_config *cfg = port->config;

	*value = (sys_read32(cfg->in) >> cfg->shift) & cfg->common.port_pin_mask;

	return 0;
}

static int gpio_amlogic_port_set_masked_raw(const struct device *port, gpio_port_pins_t mask,
					  gpio_port_value_t value)
{
	gpio_amlogic_drive(port, mask, value & mask);

	return 0;
}

static int gpio_amlogic_port_set_bits_raw(const struct device *port, gpio_port_pins_t pins)
{
	gpio_amlogic_drive(port, pins, pins);

	return 0;
}

static int gpio_amlogic_port_clear_bits_raw(const struct device *port, gpio_port_pins_t pins)
{
	gpio_amlogic_drive(port, pins, 0);

	return 0;
}

static int gpio_amlogic_port_toggle_bits(const struct device *port, gpio_port_pins_t pins)
{
	const struct gpio_amlogic_config *cfg = port->config;
	struct gpio_amlogic_data *data = port->data;
	gpio_port_pins_t high = (sys_read32(cfg->out) >> cfg->shift) & ~data->open_drain;

	high |= (sys_read32(cfg->en_n) >> cfg->shift) & data->open_drain;
	gpio_amlogic_drive(port, pins, ~high & pins);

	return 0;
}

static DEVICE_API(gpio, gpio_amlogic_api) = {
	.pin_configure = gpio_amlogic_pin_configure,
	.port_get_raw = gpio_amlogic_port_get_raw,
	.port_set_masked_raw = gpio_amlogic_port_set_masked_raw,
	.port_set_bits_raw = gpio_amlogic_port_set_bits_raw,
	.port_clear_bits_raw = gpio_amlogic_port_clear_bits_raw,
	.port_toggle_bits = gpio_amlogic_port_toggle_bits,
};

#define GPIO_AMLOGIC_REG(n, name) DT_INST_REG_ADDR_BY_NAME(n, name)

#define GPIO_AMLOGIC_INIT(n)								\
	static const struct gpio_amlogic_config gpio_amlogic_config_##n = {		\
		.common = GPIO_COMMON_CONFIG_FROM_DT_INST(n),				\
		.en_n = GPIO_AMLOGIC_REG(n, en_n),					\
		.out = GPIO_AMLOGIC_REG(n, out),					\
		.in = GPIO_AMLOGIC_REG(n, in),						\
		.mux = GPIO_AMLOGIC_REG(n, mux),					\
		.pull_en = DT_INST_REG_ADDR_BY_NAME_OR(n, pull_en, 0),			\
		.shift = DT_INST_PROP(n, amlogic_bit_offset),				\
		.mux_slot = DT_INST_PROP(n, amlogic_mux_slot),				\
	};										\
	static struct gpio_amlogic_data gpio_amlogic_data_##n;				\
	DEVICE_DT_INST_DEFINE(n, NULL, NULL, &gpio_amlogic_data_##n, &gpio_amlogic_config_##n, \
			      PRE_KERNEL_1, CONFIG_GPIO_INIT_PRIORITY, &gpio_amlogic_api);

DT_INST_FOREACH_STATUS_OKAY(GPIO_AMLOGIC_INIT)
