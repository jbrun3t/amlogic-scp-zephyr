/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic G12A, G12B and SM1 clock controller, as the system control processor drives it: its
 * PLLs, stopped and restarted by clock_control_amlogic.c. The FIXED PLL feeds clk81 (fclk_div4 / 3,
 * 166.67 MHz), which clocks the SCP and the AO and EE buses.
 */
#define DT_DRV_COMPAT amlogic_g12a_clkc

#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/dt-bindings/clock/amlogic-g12a-clkc.h>
#include <zephyr/sys/util.h>

#include "clock_control_amlogic.h"

#define PLL_EN			BIT(28)

/* CNTL0 register of each PLL, by clock ID */
static const uint16_t pll_cntl0[] = {
	[AMLOGIC_G12A_CLKID_SYS_PLL] = 0x2f4,
	[AMLOGIC_G12A_CLKID_SYS1_PLL] = 0x380,
	[AMLOGIC_G12A_CLKID_GP0_PLL] = 0x040,
	[AMLOGIC_G12A_CLKID_GP1_PLL] = 0x060,
	[AMLOGIC_G12A_CLKID_FIXED_PLL] = 0x2a0,
};

static DEVICE_API(clock_control, clkc_api) = {
	.on = clkc_amlogic_on,
	.off = clkc_amlogic_off,
};

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) <= 1, "one G12A clock controller");

static const struct clkc_amlogic_config clkc_config = {
	.base = DT_INST_REG_ADDR(0),
	.pll_cntl = pll_cntl0,
	.num_ids = ARRAY_SIZE(pll_cntl0),
	.pll_en = PLL_EN,
	.clk81_pll = AMLOGIC_G12A_CLKID_FIXED_PLL,
};
static struct clkc_amlogic_data clkc_data;

DEVICE_DT_INST_DEFINE(0, NULL, NULL, &clkc_data, &clkc_config, PRE_KERNEL_1,
		      CONFIG_CLOCK_CONTROL_INIT_PRIORITY, &clkc_api);
