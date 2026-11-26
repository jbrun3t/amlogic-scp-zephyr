/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic PWM block (GX): two channels, each counting a high and a low time on a clock picked in
 * the shared MISC register. Only the crystal is used, undivided. The HIGH and LOW fields get the
 * cycle counts asked for, as U-Boot programs them: whether a field of n lasts n or n + 1 clocks is
 * documented neither in the S905X datasheet nor in U-Boot.
 */
#define DT_DRV_COMPAT amlogic_meson_gxbb_pwm

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#define PWM_DUTY(ch)		(4U * (ch))	/* PWM_A, PWM_B */
#define DUTY_LOW		GENMASK(15, 0)
#define DUTY_HIGH		GENMASK(31, 16)
#define PWM_MISC		0x8
#define MISC_EN(ch)		BIT(ch)
#define MISC_CLK_SEL(ch)	(GENMASK(5, 4) << (2U * (ch)))	/* 0: crystal */
#define MISC_CLK_DIV(ch)	(GENMASK(14, 8) << (8U * (ch)))	/* divide by n + 1 */
#define MISC_CLK_EN(ch)		BIT(15U + 8U * (ch))

#define PWM_CHANNELS		2U
#define XTAL_HZ			24000000U

struct pwm_amlogic_config {
	mm_reg_t base;
};

struct pwm_amlogic_data {
	struct k_spinlock lock;
};

static int pwm_amlogic_set_cycles(const struct device *dev, uint32_t channel,
				  uint32_t period_cycles, uint32_t pulse_cycles, pwm_flags_t flags)
{
	const struct pwm_amlogic_config *cfg = dev->config;
	struct pwm_amlogic_data *data = dev->data;
	k_spinlock_key_t key;
	uint32_t misc;

	if (channel >= PWM_CHANNELS || period_cycles > FIELD_GET(DUTY_LOW, DUTY_LOW) ||
	    pulse_cycles > period_cycles) {
		return -EINVAL;
	}
	/* The GX block has no output inversion */
	if (flags & PWM_POLARITY_INVERTED) {
		return -ENOTSUP;
	}

	key = k_spin_lock(&data->lock);
	misc = sys_read32(cfg->base + PWM_MISC);
	misc &= ~(MISC_CLK_SEL(channel) | MISC_CLK_DIV(channel) | MISC_EN(channel));
	misc |= MISC_CLK_EN(channel);
	/* 0 %: the channel disabled, its output held low */
	if (pulse_cycles != 0U) {
		sys_write32(FIELD_PREP(DUTY_HIGH, pulse_cycles) |
			    FIELD_PREP(DUTY_LOW, period_cycles - pulse_cycles),
			    cfg->base + PWM_DUTY(channel));
		misc |= MISC_EN(channel);
	}
	sys_write32(misc, cfg->base + PWM_MISC);
	k_spin_unlock(&data->lock, key);

	return 0;
}

static int pwm_amlogic_get_cycles_per_sec(const struct device *dev, uint32_t channel,
					  uint64_t *cycles)
{
	if (channel >= PWM_CHANNELS) {
		return -EINVAL;
	}
	*cycles = XTAL_HZ;

	return 0;
}

static DEVICE_API(pwm, pwm_amlogic_api) = {
	.set_cycles = pwm_amlogic_set_cycles,
	.get_cycles_per_sec = pwm_amlogic_get_cycles_per_sec,
};

#define PWM_AMLOGIC_DEFINE(n)                                                                      \
	static struct pwm_amlogic_data pwm_amlogic_data_##n;                                       \
	static const struct pwm_amlogic_config pwm_amlogic_config_##n = {                          \
		.base = DT_INST_REG_ADDR(n),                                                       \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(n, NULL, NULL, &pwm_amlogic_data_##n, &pwm_amlogic_config_##n,      \
			      PRE_KERNEL_1, CONFIG_PWM_INIT_PRIORITY, &pwm_amlogic_api);

DT_INST_FOREACH_STATUS_OKAY(PWM_AMLOGIC_DEFINE)
