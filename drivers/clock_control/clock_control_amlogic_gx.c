/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * A53 clock of the Amlogic GX and AXG clock controllers. HHI_SYS_CPU_CLK_CNTL0: the final mux
 * takes the SYS PLL or the dynamic mux; the dynamic mux takes one of two channels, each a pre-mux
 * (crystal, fclk_div2, fclk_div3) and an optional divider. Rates up to 1 GHz come from the dynamic
 * mux: the idle channel is set up, then selected. Above, the CPU runs from the dynamic mux at 1 GHz
 * while the SYS PLL relocks, then from the PLL. A rate is rounded down to the closest one
 * reachable; the caller keeps the A53 supply high enough for both the old and the new rate.
 */
#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "clock_control_amlogic_gx.h"

#define HHI_SYS_CPU_CLK_CNTL0	0x19c
#define CNTL0_BUSY		BIT(28)		/* a mux switch is in progress */
#define CNTL0_FINAL_PLL		BIT(11)
#define CNTL0_DYN_CHANNEL1	BIT(10)
#define CNTL0_PREMUX0		GENMASK(1, 0)
#define CNTL0_POSTMUX0		BIT(2)		/* through the divider */
#define CNTL0_DIV0		GENMASK(9, 4)	/* divide by n + 1 */
#define CNTL0_PREMUX1		GENMASK(17, 16)
#define CNTL0_POSTMUX1		BIT(18)
#define CNTL0_DIV1		GENMASK(25, 20)

#define PLL_OD			GENMASK(17, 16)	/* divide by 2^n */
#define PLL_N			GENMASK(13, 9)
#define PLL_M			GENMASK(8, 0)

#define FCLK_HZ			2000000000U
#define DYN_MAX_HZ		(FCLK_HZ / 2U)
/* Lowest SYS PLL rate used, the first of Amlogic's tables on GXBB, GXL and AXG */
#define PLL_MIN_HZ		(42U * XTAL_HZ)

#define MUX_TIMEOUT_US		1000
#define MUX_SETTLE_US		100	/* what Linux waits around a CPU clock mux switch */

enum premux {
	PREMUX_XTAL,
	PREMUX_FCLK_DIV2,
	PREMUX_FCLK_DIV3,
};

struct dyn_setting {
	enum premux premux;
	bool postmux;
	unsigned int div;
};

static const uint32_t premux_hz[] = {
	[PREMUX_XTAL] = XTAL_HZ,
	[PREMUX_FCLK_DIV2] = FCLK_HZ / 2U,
	[PREMUX_FCLK_DIV3] = FCLK_HZ / 3U,
};

static uint32_t sys_pll_rate(mm_reg_t base)
{
	uint32_t cntl = sys_read32(base + HHI_SYS_PLL_CNTL);
	uint32_t n = FIELD_GET(PLL_N, cntl);

	if (n == 0U) {
		return 0;
	}

	return (uint32_t)((uint64_t)XTAL_HZ * FIELD_GET(PLL_M, cntl) / n) >>
	       FIELD_GET(PLL_OD, cntl);
}

static uint32_t dyn_rate(const struct dyn_setting *s)
{
	if (s->premux >= ARRAY_SIZE(premux_hz)) {
		return 0;
	}

	return s->postmux ? premux_hz[s->premux] / (s->div + 1U) : premux_hz[s->premux];
}

static uint32_t cpu_rate(mm_reg_t base)
{
	uint32_t cntl0 = sys_read32(base + HHI_SYS_CPU_CLK_CNTL0);
	struct dyn_setting s;

	if ((cntl0 & CNTL0_FINAL_PLL) != 0U) {
		return sys_pll_rate(base);
	}
	if ((cntl0 & CNTL0_DYN_CHANNEL1) != 0U) {
		s = (struct dyn_setting){ FIELD_GET(CNTL0_PREMUX1, cntl0),
					  (cntl0 & CNTL0_POSTMUX1) != 0U,
					  FIELD_GET(CNTL0_DIV1, cntl0) };
	} else {
		s = (struct dyn_setting){ FIELD_GET(CNTL0_PREMUX0, cntl0),
					  (cntl0 & CNTL0_POSTMUX0) != 0U,
					  FIELD_GET(CNTL0_DIV0, cntl0) };
	}

	return dyn_rate(&s);
}

/* Fastest fclk_div2 or fclk_div3 setting not above hz */
static uint32_t dyn_round(uint32_t hz, struct dyn_setting *best)
{
	uint32_t best_hz = 0;

	for (enum premux p = PREMUX_FCLK_DIV2; p <= PREMUX_FCLK_DIV3; p++) {
		for (unsigned int div = 0; div <= FIELD_GET(CNTL0_DIV0, CNTL0_DIV0); div++) {
			struct dyn_setting s = { p, div != 0U, div };
			uint32_t rate = dyn_rate(&s);

			if (rate <= hz && rate > best_hz) {
				best_hz = rate;
				*best = s;
			}
		}
	}

	return best_hz;
}

static uint32_t cpu_round_rate(const struct clkc_amlogic_gx_config *cfg, uint32_t hz)
{
	struct dyn_setting s;

	if (hz >= PLL_MIN_HZ) {
		return MIN(hz, cfg->pll_max_hz) / XTAL_HZ * XTAL_HZ;
	}

	return dyn_round(hz, &s);
}

static int cntl0_update(mm_reg_t base, uint32_t mask, uint32_t val)
{
	uint32_t cntl0 = sys_read32(base + HHI_SYS_CPU_CLK_CNTL0);

	sys_write32((cntl0 & ~mask) | val, base + HHI_SYS_CPU_CLK_CNTL0);
	if (!WAIT_FOR((sys_read32(base + HHI_SYS_CPU_CLK_CNTL0) & CNTL0_BUSY) == 0U, MUX_TIMEOUT_US,
		      k_busy_wait(1))) {
		return -ETIMEDOUT;
	}
	k_busy_wait(MUX_SETTLE_US);

	return 0;
}

/* Set up the idle channel of the dynamic mux, then switch to it */
static int dyn_set(mm_reg_t base, const struct dyn_setting *s)
{
	uint32_t cntl0 = sys_read32(base + HHI_SYS_CPU_CLK_CNTL0);
	int ret;

	if ((cntl0 & CNTL0_DYN_CHANNEL1) != 0U) {
		ret = cntl0_update(base, CNTL0_PREMUX0 | CNTL0_POSTMUX0 | CNTL0_DIV0,
				   FIELD_PREP(CNTL0_PREMUX0, s->premux) |
				   (s->postmux ? CNTL0_POSTMUX0 : 0U) |
				   FIELD_PREP(CNTL0_DIV0, s->div));
	} else {
		ret = cntl0_update(base, CNTL0_PREMUX1 | CNTL0_POSTMUX1 | CNTL0_DIV1,
				   FIELD_PREP(CNTL0_PREMUX1, s->premux) |
				   (s->postmux ? CNTL0_POSTMUX1 : 0U) |
				   FIELD_PREP(CNTL0_DIV1, s->div));
	}
	if (ret != 0) {
		return ret;
	}

	return cntl0_update(base, CNTL0_DYN_CHANNEL1, ~cntl0 & CNTL0_DYN_CHANNEL1);
}

/*
 * Relock the SYS PLL, not feeding the CPU, at hz: M x 24 MHz, or M x 12 MHz with OD = 1 up to
 * pll_od1_max_hz
 */
static int sys_pll_set(const struct clkc_amlogic_gx_config *cfg, uint32_t hz)
{
	mm_reg_t base = cfg->common.base;
	uint32_t od = hz <= cfg->pll_od1_max_hz ? 1U : 0U;

	clkc_amlogic_pll_stop(base + HHI_SYS_PLL_CNTL, PLL_EN);
	sys_write32((sys_read32(base + HHI_SYS_PLL_CNTL) & ~(PLL_OD | PLL_N | PLL_M)) |
		    FIELD_PREP(PLL_OD, od) | FIELD_PREP(PLL_N, 1) |
		    FIELD_PREP(PLL_M, (hz << od) / XTAL_HZ), base + HHI_SYS_PLL_CNTL);

	return clkc_amlogic_pll_start(base + HHI_SYS_PLL_CNTL, PLL_EN);
}

static int cpu_set_rate(const struct device *dev, uint32_t hz)
{
	const struct clkc_amlogic_gx_config *cfg = dev->config;
	mm_reg_t base = cfg->common.base;
	uint32_t rate = cpu_round_rate(cfg, hz);
	struct dyn_setting s;
	int ret;

	if (rate == 0U) {
		return -EINVAL;
	}

	if (rate <= DYN_MAX_HZ) {
		dyn_round(rate, &s);
		ret = dyn_set(base, &s);
		if (ret == 0) {
			ret = cntl0_update(base, CNTL0_FINAL_PLL, 0);
		}
		if (ret != 0) {
			return ret;
		}
		clkc_amlogic_pll_stop(base + HHI_SYS_PLL_CNTL, PLL_EN);
	} else {
		/* The supply is set for a rate above 1 GHz: park on fclk_div2 */
		dyn_round(DYN_MAX_HZ, &s);
		ret = dyn_set(base, &s);
		if (ret == 0) {
			ret = cntl0_update(base, CNTL0_FINAL_PLL, 0);
		}
		if (ret == 0) {
			ret = sys_pll_set(cfg, rate);
		}
		if (ret == 0) {
			ret = cntl0_update(base, CNTL0_FINAL_PLL, CNTL0_FINAL_PLL);
		}
		if (ret != 0) {
			return ret;
		}
	}
	if (cfg->rate_done != NULL) {
		cfg->rate_done(base, rate);
	}

	return 0;
}

int clkc_amlogic_gx_off(const struct device *dev, clock_control_subsys_t sys)
{
	const struct clkc_amlogic_gx_config *cfg = dev->config;
	struct clkc_amlogic_gx_data *data = dev->data;
	const struct dyn_setting xtal = { PREMUX_XTAL, false, 0 };
	mm_reg_t base = cfg->common.base;
	uint32_t hz;
	int ret;

	if ((uintptr_t)sys != cfg->cpu_id) {
		return clkc_amlogic_off(dev, sys);
	}
	if (data->parked_hz != 0U) {
		return 0;
	}
	hz = cpu_rate(base);
	if (hz == 0U) {
		return -EIO;
	}
	ret = dyn_set(base, &xtal);
	if (ret == 0) {
		ret = cntl0_update(base, CNTL0_FINAL_PLL, 0);
	}
	if (ret == 0) {
		data->parked_hz = hz;
	}

	return ret;
}

int clkc_amlogic_gx_on(const struct device *dev, clock_control_subsys_t sys)
{
	const struct clkc_amlogic_gx_config *cfg = dev->config;
	struct clkc_amlogic_gx_data *data = dev->data;
	int ret;

	if ((uintptr_t)sys != cfg->cpu_id) {
		return clkc_amlogic_on(dev, sys);
	}
	if (data->parked_hz == 0U) {
		return 0;
	}
	ret = cpu_set_rate(dev, data->parked_hz);
	if (ret == 0) {
		data->parked_hz = 0U;
	}

	return ret;
}

int clkc_amlogic_gx_get_rate(const struct device *dev, clock_control_subsys_t sys,
			     uint32_t *rate)
{
	const struct clkc_amlogic_gx_config *cfg = dev->config;

	if ((uintptr_t)sys != cfg->cpu_id) {
		return -ENOTSUP;
	}
	*rate = cpu_rate(cfg->common.base);

	return (*rate != 0U) ? 0 : -EIO;
}

int clkc_amlogic_gx_set_rate(const struct device *dev, clock_control_subsys_t sys,
			     clock_control_subsys_rate_t rate)
{
	const struct clkc_amlogic_gx_config *cfg = dev->config;

	if ((uintptr_t)sys != cfg->cpu_id) {
		return -ENOTSUP;
	}

	return cpu_set_rate(dev, (uint32_t)(uintptr_t)rate);
}
