/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC reset. The watchdog reset leaves the AO pads as they are: the CPU and VDDEE PWM pins on
 * GPIOE go back to inputs first, so the rails return to the boot voltage their regulators strap, as
 * Amlogic's BL30 releases them.
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_reset.h"
#include "g12_reset.h"

/* GPIOE_n: mux slot [16 + 4n + 3:16 + 4n], direction, output and pull bit 16 + n */
#define AO_RTI_PINMUX_REG1	0xff800018
#define AO_GPIO_O_EN_N		0xff800024
#define AO_RTI_PULL_UP_EN_REG	0xff800030

/* Any reboot type resets the whole SoC: the AP depends on the SCP. */
void sys_arch_reboot(int type)
{
	unsigned int pins = g12_pwm_gpioe_pins;
	uint32_t bits = GENMASK(16U + pins - 1U, 16U);

	ARG_UNUSED(type);

	aml_rmw(AO_RTI_PINMUX_REG1, GENMASK(16U + 4U * pins - 1U, 16U), 0);	/* GPIO function */
	aml_rmw(AO_GPIO_O_EN_N, 0, bits);					/* inputs */
	aml_rmw(AO_RTI_PULL_UP_EN_REG, bits, 0);				/* no pull */

	aml_soc_reset();
}
