/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic AXG clock controller, as the system control processor drives it: the A53 clock
 * (clock_control_amlogic_gx.c), its SYS PLL at M x 24 MHz from 1008 to 1488 MHz, the range of
 * Amlogic's AXG BL30 table, and the PLLs (SYS, and FIXED: the MPLL, source of clk81) stopped and
 * restarted through clock_control_amlogic.c. Amlogic's AXG BL30 sets nothing else once the A53
 * runs at a new rate.
 */
#define DT_DRV_COMPAT amlogic_axg_clkc

#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/dt-bindings/clock/amlogic-axg-clkc.h>
#include <zephyr/sys/util.h>

#include "clock_control_amlogic_gx.h"

#define HHI_MPLL_CNTL		0x280

/* CNTL register of each PLL, by clock ID */
static const uint16_t pll_cntl[] = {
	[AMLOGIC_AXG_CLKID_SYS_PLL] = HHI_SYS_PLL_CNTL,
	[AMLOGIC_AXG_CLKID_FIXED_PLL] = HHI_MPLL_CNTL,
};

static DEVICE_API(clock_control, clkc_api) = {
	.on = clkc_amlogic_gx_on,
	.off = clkc_amlogic_gx_off,
	.get_rate = clkc_amlogic_gx_get_rate,
	.set_rate = clkc_amlogic_gx_set_rate,
};

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) <= 1, "one AXG clock controller");

static const struct clkc_amlogic_gx_config clkc_config = {
	.common = {
		.base = DT_INST_REG_ADDR(0),
		.pll_cntl = pll_cntl,
		.num_ids = ARRAY_SIZE(pll_cntl),
		.pll_en = PLL_EN,
		.clk81_pll = AMLOGIC_AXG_CLKID_FIXED_PLL,
	},
	.cpu_id = AMLOGIC_AXG_CLKID_CPU,
	.pll_max_hz = 62U * XTAL_HZ,
};
static struct clkc_amlogic_gx_data clkc_data;

DEVICE_DT_INST_DEFINE(0, NULL, NULL, &clkc_data, &clkc_config, PRE_KERNEL_1,
		      CONFIG_CLOCK_CONTROL_INIT_PRIORITY, &clkc_api);
