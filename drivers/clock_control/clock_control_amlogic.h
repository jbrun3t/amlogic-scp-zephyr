/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * PLL stop and restart shared by the Amlogic clock controllers.
 */
#ifndef ZEPHYR_DRIVERS_CLOCK_CONTROL_CLOCK_CONTROL_AMLOGIC_H_
#define ZEPHYR_DRIVERS_CLOCK_CONTROL_CLOCK_CONTROL_AMLOGIC_H_

#include <stddef.h>
#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>

struct clkc_amlogic_config {
	mm_reg_t base;
	/* CNTL register of each PLL by clock ID, 0 for a clock that is not a PLL */
	const uint16_t *pll_cntl;
	size_t num_ids;
	/* Enable bit of a PLL CNTL register */
	uint32_t pll_en;
	/* Clock ID of the PLL clk81 runs from */
	uintptr_t clk81_pll;
};

struct clkc_amlogic_data {
	uint32_t plls_stopped;	/* by clock ID */
	uint32_t mpeg_clk_cntl;
};

/* Start a PLL with the settings in its CNTL register; 0 once locked or -ETIMEDOUT */
int clkc_amlogic_pll_start(mm_reg_t cntl, uint32_t en);
/* Stop a PLL, held in reset */
void clkc_amlogic_pll_stop(mm_reg_t cntl, uint32_t en);

/* clock_control on and off of the PLLs */
int clkc_amlogic_on(const struct device *dev, clock_control_subsys_t sys);
int clkc_amlogic_off(const struct device *dev, clock_control_subsys_t sys);

#endif /* ZEPHYR_DRIVERS_CLOCK_CONTROL_CLOCK_CONTROL_AMLOGIC_H_ */
