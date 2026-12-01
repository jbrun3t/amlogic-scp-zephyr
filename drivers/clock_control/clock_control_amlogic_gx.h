/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * A53 clock rate shared by the Amlogic GX and AXG clock controllers.
 */
#ifndef ZEPHYR_DRIVERS_CLOCK_CONTROL_CLOCK_CONTROL_AMLOGIC_GX_H_
#define ZEPHYR_DRIVERS_CLOCK_CONTROL_CLOCK_CONTROL_AMLOGIC_GX_H_

#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>

#include "clock_control_amlogic.h"

#define HHI_SYS_PLL_CNTL	0x300
#define PLL_EN			BIT(30)
#define XTAL_HZ			24000000U

struct clkc_amlogic_gx_config {
	/* first: the PLL on and off of clock_control_amlogic.c take it as their config */
	struct clkc_amlogic_config common;
	/* Clock ID of the A53 clock */
	uintptr_t cpu_id;
	/* Fastest SYS PLL rate used */
	uint32_t pll_max_hz;
	/* SYS PLL rates up to this one run the DCO at twice the rate, OD = 1; 0 for none */
	uint32_t pll_od1_max_hz;
	/* What else the SoC sets once the A53 runs at hz, or NULL */
	void (*rate_done)(mm_reg_t base, uint32_t hz);
};

struct clkc_amlogic_gx_data {
	/* first: the PLL on and off of clock_control_amlogic.c take it as their data */
	struct clkc_amlogic_data common;
	/* Rate the A53 clock left for the crystal, 0 if it did not */
	uint32_t parked_hz;
};

/*
 * clock_control off and on. The A53 clock, turned off, runs from the crystal, which no PLL stop
 * touches, and turned back on returns to its rate; the PLLs are those of clock_control_amlogic.c.
 */
int clkc_amlogic_gx_off(const struct device *dev, clock_control_subsys_t sys);
int clkc_amlogic_gx_on(const struct device *dev, clock_control_subsys_t sys);

/* clock_control get_rate and set_rate of the A53 clock */
int clkc_amlogic_gx_get_rate(const struct device *dev, clock_control_subsys_t sys,
			     uint32_t *rate);
int clkc_amlogic_gx_set_rate(const struct device *dev, clock_control_subsys_t sys,
			     clock_control_subsys_rate_t rate);

#endif /* ZEPHYR_DRIVERS_CLOCK_CONTROL_CLOCK_CONTROL_AMLOGIC_GX_H_ */
