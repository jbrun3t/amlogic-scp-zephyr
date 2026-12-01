/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic G12A, G12B and SM1 clock controller, as the system control processor drives it: its
 * PLLs, stopped and restarted by clock_control_amlogic.c. The FIXED PLL feeds clk81 (fclk_div4 / 3,
 * 166.67 MHz), which clocks the SCP and the AO and EE buses.
 *
 * The CPU clocks park on the crystal while the PLLs are stopped (the SYS PLLs, and the FIXED PLL
 * behind the fclk dividers of the dynamic mux): Amlogic's G12A BL30 moves the CPU off the SYS PLL
 * before it relocks it (0x10000f40) and clears HHI_SYS_CPU_CLK_CNTL0 when it powers the cluster
 * down (0x10004e98). They return to their setting once the PLLs run again.
 * A CPU clock register (Linux g12a.c): the final mux (bit 11) takes the PLL or the dynamic mux;
 * the dynamic mux (bit 10) takes one of two channels, each a pre-mux (0: crystal) and a post-mux
 * through an optional divider. Like Linux, only the idle channel is ever reconfigured.
 */
#define DT_DRV_COMPAT amlogic_g12a_clkc

#include <errno.h>
#include <stdbool.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/dt-bindings/clock/amlogic-g12a-clkc.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "clock_control_amlogic.h"

#define PLL_EN			BIT(28)

#define CPU_BUSY		BIT(28)		/* a mux switch is in progress */
#define CPU_FINAL_PLL		BIT(11)
#define CPU_DYN_CHANNEL1	BIT(10)
#define CPU_CHANNEL0		(BIT(2) | GENMASK(1, 0))	/* postmux, premux */
#define CPU_CHANNEL1		(BIT(18) | GENMASK(17, 16))

#define MUX_TIMEOUT_US		1000
#define MUX_SETTLE_US		100	/* what Linux waits around a CPU clock mux switch */

/* CPU clock register of each CPU clock ID */
static const struct {
	uintptr_t id;
	uint16_t reg;
} cpu_clks[] = {
	{ AMLOGIC_G12A_CLKID_CPU, 0x19c },	/* HHI_SYS_CPU_CLK_CNTL0 */
	{ AMLOGIC_G12A_CLKID_CPUB, 0x208 },	/* HHI_SYS_CPUB_CLK_CNTL */
};

struct clkc_g12a_data {
	/* first: the PLL on and off of clock_control_amlogic.c take it as their data */
	struct clkc_amlogic_data common;
	/* the register as it was before parking */
	uint32_t saved[ARRAY_SIZE(cpu_clks)];
	bool parked[ARRAY_SIZE(cpu_clks)];
};

/* CNTL0 register of each PLL, by clock ID */
static const uint16_t pll_cntl0[] = {
	[AMLOGIC_G12A_CLKID_SYS_PLL] = 0x2f4,
	[AMLOGIC_G12A_CLKID_SYS1_PLL] = 0x380,
	[AMLOGIC_G12A_CLKID_GP0_PLL] = 0x040,
	[AMLOGIC_G12A_CLKID_GP1_PLL] = 0x060,
	[AMLOGIC_G12A_CLKID_FIXED_PLL] = 0x2a0,
};

static int cpu_clk_index(uintptr_t id)
{
	for (size_t i = 0; i < ARRAY_SIZE(cpu_clks); i++) {
		if (cpu_clks[i].id == id) {
			return (int)i;
		}
	}

	return -1;
}

static int cpu_clk_write(mm_reg_t reg, uint32_t val)
{
	sys_write32(val, reg);
	if (!WAIT_FOR((sys_read32(reg) & CPU_BUSY) == 0U, MUX_TIMEOUT_US, k_busy_wait(1))) {
		return -ETIMEDOUT;
	}
	k_busy_wait(MUX_SETTLE_US);

	return 0;
}

/* The idle dynamic channel to the crystal, that channel selected, then the final mux to it */
static int cpu_clk_park(mm_reg_t reg)
{
	uint32_t val = sys_read32(reg);
	uint32_t idle = (val & CPU_DYN_CHANNEL1) != 0U ? CPU_CHANNEL0 : CPU_CHANNEL1;
	int ret;

	val &= ~idle;
	ret = cpu_clk_write(reg, val);
	if (ret == 0) {
		val ^= CPU_DYN_CHANNEL1;
		ret = cpu_clk_write(reg, val);
	}
	if (ret == 0 && (val & CPU_FINAL_PLL) != 0U) {
		ret = cpu_clk_write(reg, val & ~CPU_FINAL_PLL);
	}

	return ret;
}

static int clkc_g12a_off(const struct device *dev, clock_control_subsys_t sys)
{
	const struct clkc_amlogic_config *cfg = dev->config;
	struct clkc_g12a_data *data = dev->data;
	int i = cpu_clk_index((uintptr_t)sys);
	mm_reg_t reg;

	if (i < 0) {
		return clkc_amlogic_off(dev, sys);
	}
	if (data->parked[i]) {
		return 0;
	}
	/* recorded first: a park that stops part-way is still undone */
	reg = cfg->base + cpu_clks[i].reg;
	data->saved[i] = sys_read32(reg);
	data->parked[i] = true;

	return cpu_clk_park(reg);
}

/*
 * Back to the setting before parking: the dynamic mux to its channel, the final mux to its source,
 * then the channel the parking used, now idle.
 */
static int clkc_g12a_on(const struct device *dev, clock_control_subsys_t sys)
{
	const struct clkc_amlogic_config *cfg = dev->config;
	struct clkc_g12a_data *data = dev->data;
	int i = cpu_clk_index((uintptr_t)sys);
	mm_reg_t reg;
	uint32_t val;
	int ret;

	if (i < 0) {
		return clkc_amlogic_on(dev, sys);
	}
	if (!data->parked[i]) {
		return 0;
	}
	reg = cfg->base + cpu_clks[i].reg;
	data->parked[i] = false;
	val = sys_read32(reg);
	val = (val & ~CPU_DYN_CHANNEL1) | (data->saved[i] & CPU_DYN_CHANNEL1);
	ret = cpu_clk_write(reg, val);
	if (ret == 0) {
		val = (val & ~CPU_FINAL_PLL) | (data->saved[i] & CPU_FINAL_PLL);
		ret = cpu_clk_write(reg, val);
	}
	if (ret == 0) {
		ret = cpu_clk_write(reg, data->saved[i]);
	}

	return ret;
}

static DEVICE_API(clock_control, clkc_api) = {
	.on = clkc_g12a_on,
	.off = clkc_g12a_off,
};

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) <= 1, "one G12A clock controller");

static const struct clkc_amlogic_config clkc_config = {
	.base = DT_INST_REG_ADDR(0),
	.pll_cntl = pll_cntl0,
	.num_ids = ARRAY_SIZE(pll_cntl0),
	.pll_en = PLL_EN,
	.clk81_pll = AMLOGIC_G12A_CLKID_FIXED_PLL,
};
static struct clkc_g12a_data clkc_data;

DEVICE_DT_INST_DEFINE(0, NULL, NULL, &clkc_data, &clkc_config, PRE_KERNEL_1,
		      CONFIG_CLOCK_CONTROL_INIT_PRIORITY, &clkc_api);
