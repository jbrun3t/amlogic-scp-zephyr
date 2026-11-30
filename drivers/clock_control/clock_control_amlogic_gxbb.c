/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic GXBB clock controller, as the system control processor drives it: the A53 clock
 * (clock_control_amlogic_gx.c) and its SYS PLL, stopped and restarted through
 * clock_control_amlogic.c, as Amlogic's GXBB BL30 sets them (0x10000f60):
 * - SYS PLL from 1008 to 2016 MHz in 24 MHz steps, N = 1: M x 24 MHz from 1200 MHz, below it
 *   M x 12 MHz with OD = 1 (table 0x100062f0; the clamp to 2016 MHz at 0x10000f6a);
 * - once the A53 runs at the new rate, the A53 AXI clock divider (HHI_SYS_CPU_CLK_CNTL1
 *   AXI_CLK_MUX, S905 datasheet) set for it (0x10000ea8): A53 / 6 from 1.5 GHz, A53 / 4 from
 *   1 GHz, A53 / 2 below.
 */
#define DT_DRV_COMPAT amlogic_gxbb_clkc

#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/dt-bindings/clock/amlogic-gxbb-clkc.h>
#include <zephyr/arch/cpu.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "clock_control_amlogic_gx.h"

#define HHI_SYS_CPU_CLK_CNTL1	0x15c
#define CNTL1_AXI_CLK_MUX	GENMASK(11, 9)	/* AXI clock = A53 / (n + 1) */
#define AXI_DIV_1500MHZ		5
#define AXI_DIV_1000MHZ		3
#define AXI_DIV_LOW		1

/* CNTL register of each PLL, by clock ID */
static const uint16_t pll_cntl[] = {
	[AMLOGIC_GXBB_CLKID_SYS_PLL] = HHI_SYS_PLL_CNTL,
};

static void axi_div_set(mm_reg_t base, uint32_t hz)
{
	uint32_t div = hz >= 1500000000U ? AXI_DIV_1500MHZ :
		       hz >= 1000000000U ? AXI_DIV_1000MHZ : AXI_DIV_LOW;
	uint32_t cntl1 = sys_read32(base + HHI_SYS_CPU_CLK_CNTL1);

	sys_write32((cntl1 & ~CNTL1_AXI_CLK_MUX) | FIELD_PREP(CNTL1_AXI_CLK_MUX, div),
		    base + HHI_SYS_CPU_CLK_CNTL1);
}

static DEVICE_API(clock_control, clkc_api) = {
	.on = clkc_amlogic_gx_on,
	.off = clkc_amlogic_gx_off,
	.get_rate = clkc_amlogic_gx_get_rate,
	.set_rate = clkc_amlogic_gx_set_rate,
};

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) <= 1, "one GXBB clock controller");

static const struct clkc_amlogic_gx_config clkc_config = {
	.common = {
		.base = DT_INST_REG_ADDR(0),
		.pll_cntl = pll_cntl,
		.num_ids = ARRAY_SIZE(pll_cntl),
		.pll_en = PLL_EN,
		/* clk81 is not switched: no FIXED PLL clock */
		.clk81_pll = ARRAY_SIZE(pll_cntl),
	},
	.cpu_id = AMLOGIC_GXBB_CLKID_CPU,
	.pll_max_hz = 84U * XTAL_HZ,
	.pll_od1_max_hz = 49U * XTAL_HZ,
	.rate_done = axi_div_set,
};
static struct clkc_amlogic_gx_data clkc_data;

DEVICE_DT_INST_DEFINE(0, NULL, NULL, &clkc_data, &clkc_config, PRE_KERNEL_1,
		      CONFIG_CLOCK_CONTROL_INIT_PRIORITY, &clkc_api);
