/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic watchdog (GX and G12): a tick generator dividing the crystal and a 16-bit count of ticks
 * whose expiry resets the SoC. The ticks last 1 ms: a timeout of 1 to 65535 ms, one channel.
 */

#define DT_DRV_COMPAT amlogic_meson_gxbb_wdt

#include <errno.h>
#include <zephyr/arch/cpu.h>
#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#define WDT_CNTL		0x0
#define WDT_TCNT		0x8	/* ticks before the reset */
#define WDT_RESET		0xc	/* any write restarts the count */

#define WDT_CNTL_TICK_EN	BIT(25)		/* tick generator on */
#define WDT_CNTL_CLK_EN		BIT(24)
#define WDT_CNTL_SYS_RESET_EN	BIT(21)		/* expiry resets the system */
#define WDT_CNTL_EN		BIT(18)		/* count the ticks */
#define WDT_CNTL_TICK_DIV	GENMASK(17, 0)	/* tick every TICK_DIV + 1 clocks */
#define WDT_TCNT_MAX		GENMASK(15, 0)

struct wdt_amlogic_config {
	mm_reg_t base;
	uint32_t tick_div;
};

struct wdt_amlogic_data {
	uint16_t ticks;		/* installed timeout, 0 if none */
	bool running;
};

static int wdt_amlogic_install_timeout(const struct device *dev, const struct wdt_timeout_cfg *cfg)
{
	struct wdt_amlogic_data *data = dev->data;

	if (data->running) {
		return -EBUSY;
	}
	if (data->ticks != 0U) {
		return -ENOMEM;
	}
	if (cfg->flags != WDT_FLAG_RESET_SOC || cfg->callback != NULL) {
		return -ENOTSUP;
	}
	if (cfg->window.min != 0U || cfg->window.max == 0U || cfg->window.max > WDT_TCNT_MAX) {
		return -EINVAL;
	}
	data->ticks = cfg->window.max;

	return 0;
}

static int wdt_amlogic_setup(const struct device *dev, uint8_t options)
{
	const struct wdt_amlogic_config *cfg = dev->config;
	struct wdt_amlogic_data *data = dev->data;

	if (options != 0U) {
		return -ENOTSUP;
	}
	if (data->running) {
		return -EBUSY;
	}
	if (data->ticks == 0U) {
		return -EINVAL;
	}

	/* 1 ms ticks from the crystal (clock select, bit 19, clear): as Amlogic's BL30 writes it */
	sys_write32(WDT_CNTL_TICK_EN | WDT_CNTL_CLK_EN | WDT_CNTL_SYS_RESET_EN |
		    FIELD_PREP(WDT_CNTL_TICK_DIV, cfg->tick_div), cfg->base + WDT_CNTL);
	sys_write32(data->ticks, cfg->base + WDT_TCNT);
	sys_write32(0, cfg->base + WDT_RESET);
	sys_write32(sys_read32(cfg->base + WDT_CNTL) | WDT_CNTL_EN, cfg->base + WDT_CNTL);
	data->running = true;

	return 0;
}

static int wdt_amlogic_disable(const struct device *dev)
{
	const struct wdt_amlogic_config *cfg = dev->config;
	struct wdt_amlogic_data *data = dev->data;

	sys_write32(sys_read32(cfg->base + WDT_CNTL) & ~(WDT_CNTL_TICK_EN | WDT_CNTL_EN),
		    cfg->base + WDT_CNTL);
	data->ticks = 0U;
	data->running = false;

	return 0;
}

static int wdt_amlogic_feed(const struct device *dev, int channel_id)
{
	const struct wdt_amlogic_config *cfg = dev->config;
	struct wdt_amlogic_data *data = dev->data;

	if (channel_id != 0 || !data->running) {
		return -EINVAL;
	}
	sys_write32(0, cfg->base + WDT_RESET);

	return 0;
}

static DEVICE_API(wdt, wdt_amlogic_api) = {
	.setup = wdt_amlogic_setup,
	.disable = wdt_amlogic_disable,
	.install_timeout = wdt_amlogic_install_timeout,
	.feed = wdt_amlogic_feed,
};

/* A boot stage may leave the watchdog running */
static int wdt_amlogic_init(const struct device *dev)
{
	if (IS_ENABLED(CONFIG_WDT_DISABLE_AT_BOOT)) {
		(void)wdt_amlogic_disable(dev);
	}

	return 0;
}

#define WDT_AMLOGIC_TICK_DIV(n)	(DT_INST_PROP(n, clock_frequency) / 1000U - 1U)

#define WDT_AMLOGIC_INIT(n)								\
	BUILD_ASSERT(WDT_AMLOGIC_TICK_DIV(n) <= WDT_CNTL_TICK_DIV);			\
	static const struct wdt_amlogic_config wdt_amlogic_config_##n = {		\
		.base = DT_INST_REG_ADDR(n),						\
		.tick_div = WDT_AMLOGIC_TICK_DIV(n),					\
	};										\
	static struct wdt_amlogic_data wdt_amlogic_data_##n;				\
	DEVICE_DT_INST_DEFINE(n, wdt_amlogic_init, NULL, &wdt_amlogic_data_##n,		\
			      &wdt_amlogic_config_##n, PRE_KERNEL_1,			\
			      CONFIG_KERNEL_INIT_PRIORITY_DEVICE, &wdt_amlogic_api);

DT_INST_FOREACH_STATUS_OKAY(WDT_AMLOGIC_INIT)
