/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wake sources of standby and suspend: the wakeup-gpios of the amlogic,scp-standby node, the
 * virtual RTC alarm, and in standby a key on the console.
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>

#include "scp.h"

#define WAKE_POLL_MS 20

/* The virtual RTC driver writes the alarm as seconds from now. */
uint32_t scp_wake_alarm(void)
{
	return sys_read32(AO_DEBUG_REG2);
}

void scp_wake_alarm_clear(void)
{
	sys_write32(0U, AO_DEBUG_REG2);
}

/* Timer E remains at 1 MHz when the SCP switches to the crystal. */
static uint64_t timer_us(void)
{
	uint32_t hi;
	uint32_t lo;

	do {
		hi = sys_read32(ISA_TIMERE_HI);
		lo = sys_read32(ISA_TIMERE);
	} while (hi != sys_read32(ISA_TIMERE_HI));

	return (uint64_t)hi << 32 | lo;
}

#define WAKE_INPUT(node, prop, idx) GPIO_DT_SPEC_GET_BY_IDX(node, prop, idx),

static const struct gpio_dt_spec wake_inputs[] = {
	IF_ENABLED(DT_NODE_HAS_PROP(STANDBY_NODE, wakeup_gpios),
		   (DT_FOREACH_PROP_ELEM(STANDBY_NODE, wakeup_gpios, WAKE_INPUT)))
};

static bool board_wake_active(void)
{
	for (size_t i = 0U; i < ARRAY_SIZE(wake_inputs); i++) {
		const struct gpio_dt_spec *input = &wake_inputs[i];
		/* Do not reconfigure a wake pin that still serves another function. */
		int raw = gpio_pin_get_raw(input->port, input->pin);

		if (raw >= 0 && (raw != 0) != ((input->dt_flags & GPIO_ACTIVE_LOW) != 0U)) {
			return true;
		}
	}

	return false;
}

const char *scp_wait_wake(bool console_key)
{
	const struct device *console = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
	uint32_t alarm = scp_wake_alarm();
	uint64_t deadline = timer_us() + (uint64_t)alarm * USEC_PER_SEC;
	unsigned char c;

	scp_wake_alarm_clear();
	if (console_key) {
		while (uart_poll_in(console, &c) == 0) {
		}
	}

	for (;;) {
		if (console_key && uart_poll_in(console, &c) == 0) {
			return "key";
		}
		if (board_wake_active()) {
			return "wake-up input";
		}
		if (alarm != 0U && timer_us() >= deadline) {
			return "alarm";
		}
		k_msleep(WAKE_POLL_MS);
	}
}
