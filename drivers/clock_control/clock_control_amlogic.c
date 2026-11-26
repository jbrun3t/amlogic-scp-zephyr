/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * PLLs of the Amlogic clock controllers, as the system control processor drives them: they stop
 * and restart with the settings the SPL programmed, only their enable and reset change. clk81 runs
 * from the 24 MHz crystal while its PLL is off. A PLL that was off already stays off.
 */
#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "clock_control_amlogic.h"

#define HHI_MPEG_CLK_CNTL	0x174
#define MPEG_CLK81_PLL		BIT(8)	/* clk81 from its PLL divider, else the crystal */
#define PLL_LOCK		BIT(31)
#define PLL_RESET		BIT(29)

#define PLL_LOCK_TRIES		10
#define PLL_STEP_US		100	/* the SPL's waits around the reset release */

int clkc_amlogic_pll_start(mm_reg_t cntl, uint32_t en)
{
	uint32_t val = sys_read32(cntl) & ~PLL_LOCK;

	for (int i = 0; i < PLL_LOCK_TRIES; i++) {
		sys_write32(val | en | PLL_RESET, cntl);
		k_busy_wait(PLL_STEP_US);
		sys_write32((val | en) & ~PLL_RESET, cntl);
		k_busy_wait(PLL_STEP_US);
		if ((sys_read32(cntl) & PLL_LOCK) != 0U) {
			return 0;
		}
	}

	return -ETIMEDOUT;
}

/* Without the reset, the DCO keeps running unlocked */
void clkc_amlogic_pll_stop(mm_reg_t cntl, uint32_t en)
{
	uint32_t val = sys_read32(cntl);

	sys_write32(val | PLL_RESET, cntl);
	sys_write32((val | PLL_RESET) & ~en, cntl);
}

static mm_reg_t pll_cntl(const struct clkc_amlogic_config *cfg, uintptr_t id)
{
	if (id >= cfg->num_ids || cfg->pll_cntl[id] == 0U) {
		return 0;
	}

	return cfg->base + cfg->pll_cntl[id];
}

int clkc_amlogic_off(const struct device *dev, clock_control_subsys_t sys)
{
	const struct clkc_amlogic_config *cfg = dev->config;
	struct clkc_amlogic_data *data = dev->data;
	uintptr_t id = (uintptr_t)sys;
	mm_reg_t cntl = pll_cntl(cfg, id);

	if (cntl == 0U) {
		return -ENOTSUP;
	}
	if ((sys_read32(cntl) & cfg->pll_en) == 0U) {
		return 0;
	}
	if (id == cfg->clk81_pll) {
		data->mpeg_clk_cntl = sys_read32(cfg->base + HHI_MPEG_CLK_CNTL);
		sys_write32(data->mpeg_clk_cntl & ~MPEG_CLK81_PLL, cfg->base + HHI_MPEG_CLK_CNTL);
	}
	clkc_amlogic_pll_stop(cntl, cfg->pll_en);
	data->plls_stopped |= BIT(id);

	return 0;
}

int clkc_amlogic_on(const struct device *dev, clock_control_subsys_t sys)
{
	const struct clkc_amlogic_config *cfg = dev->config;
	struct clkc_amlogic_data *data = dev->data;
	uintptr_t id = (uintptr_t)sys;
	mm_reg_t cntl = pll_cntl(cfg, id);
	int ret;

	if (cntl == 0U) {
		return -ENOTSUP;
	}
	if ((data->plls_stopped & BIT(id)) == 0U) {
		return 0;
	}
	ret = clkc_amlogic_pll_start(cntl, cfg->pll_en);
	if (ret != 0) {
		return ret;
	}
	if (id == cfg->clk81_pll) {
		sys_write32(data->mpeg_clk_cntl, cfg->base + HHI_MPEG_CLK_CNTL);
	}
	data->plls_stopped &= ~BIT(id);

	return 0;
}
