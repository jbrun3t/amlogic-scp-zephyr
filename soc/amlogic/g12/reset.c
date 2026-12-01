/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC reset. The watchdog reset leaves the AO pads as they are: the CPU and VDDEE PWM pins of the
 * reboot node go back to inputs first, so the rails return to the boot voltage their regulators
 * strap, as Amlogic's BL30 releases them.
 */
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>

#include "aml_reset.h"

static const struct gpio_dt_spec release[] = {
	DT_FOREACH_PROP_ELEM_SEP(DT_NODELABEL(reboot), release_gpios, GPIO_DT_SPEC_GET_BY_IDX, (,))
};

/* Any reboot type resets the whole SoC: the AP depends on the SCP. */
void sys_arch_reboot(int type)
{
	ARG_UNUSED(type);

	for (size_t i = 0; i < ARRAY_SIZE(release); i++) {
		(void)gpio_pin_configure_dt(&release[i], GPIO_INPUT);
	}

	aml_soc_reset();
}
