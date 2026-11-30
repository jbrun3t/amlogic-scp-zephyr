/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Regulator whose output voltage follows the duty cycle of a PWM linearly, between the duty at
 * regulator-min-microvolt and the duty at regulator-max-microvolt (the continuous mode of the
 * Linux binding). Its voltages are those of whole PWM cycles of high time. With a voltage-table,
 * only the voltages of the table are set, each with its duty cycle. The rail is always on and its
 * voltage cannot be read back: it starts at regulator-init-microvolt.
 */
#define DT_DRV_COMPAT pwm_regulator

#include <errno.h>
#include <stdlib.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(regulator_pwm, CONFIG_REGULATOR_LOG_LEVEL);

struct regulator_pwm_config {
	struct regulator_common_config common;
	struct pwm_dt_spec pwm;
	uint32_t duty_at_min;	/* % */
	uint32_t duty_at_max;	/* % */
	uint32_t ramp_uv_per_us;
	/* {uV, duty in duty_unit} pairs by increasing voltage, or none */
	const uint32_t *table;
	size_t table_len;
	uint32_t duty_unit;
};

struct regulator_pwm_data {
	struct regulator_common_data common;
	uint32_t period;		/* PWM cycles */
	int32_t pulse_at_min;		/* PWM cycles high at min_uv */
	int32_t pulse_at_max;		/* PWM cycles high at max_uv */
	int32_t uv;
};

static int32_t pulse_uv(const struct device *dev, int32_t pulse)
{
	const struct regulator_pwm_config *cfg = dev->config;
	const struct regulator_pwm_data *data = dev->data;
	int64_t span_uv = (int64_t)cfg->common.max_uv - cfg->common.min_uv;

	return cfg->common.min_uv + (int32_t)((pulse - data->pulse_at_min) * span_uv /
					      (data->pulse_at_max - data->pulse_at_min));
}

/* The first voltage of the table at or above min_uv */
static int table_set_voltage(const struct device *dev, int32_t min_uv, int32_t max_uv)
{
	const struct regulator_pwm_config *cfg = dev->config;
	struct regulator_pwm_data *data = dev->data;
	uint32_t span_uv = cfg->common.max_uv - cfg->common.min_uv;
	int ret;

	for (size_t i = 0; i < cfg->table_len; i += 2) {
		int32_t uv = (int32_t)cfg->table[i];
		uint32_t pulse;

		if (uv < min_uv) {
			continue;
		}
		if (uv > max_uv) {
			return -EINVAL;
		}
		if (uv == data->uv) {
			return 0;
		}
		pulse = (uint32_t)((uint64_t)data->period * cfg->table[i + 1] / cfg->duty_unit);
		ret = pwm_set_cycles(cfg->pwm.dev, cfg->pwm.channel, data->period, pulse,
				     cfg->pwm.flags);
		if (ret != 0) {
			return ret;
		}
		if (cfg->ramp_uv_per_us != 0U) {
			/* Unknown start voltage (at init): anywhere in the range */
			uint32_t step = (data->uv == INT32_MIN) ? span_uv : abs(uv - data->uv);

			k_busy_wait(DIV_ROUND_UP(step, cfg->ramp_uv_per_us));
		}
		data->uv = uv;

		return 0;
	}

	return -EINVAL;
}

static int regulator_pwm_set_voltage(const struct device *dev, int32_t min_uv, int32_t max_uv)
{
	const struct regulator_pwm_config *cfg = dev->config;
	struct regulator_pwm_data *data = dev->data;
	int64_t span_uv = (int64_t)cfg->common.max_uv - cfg->common.min_uv;
	int64_t span_pulse = data->pulse_at_max - data->pulse_at_min;
	int64_t num;
	int32_t pulse, uv;
	int ret;

	if (cfg->table_len != 0U) {
		return table_set_voltage(dev, MAX(min_uv, cfg->common.min_uv),
					 MIN(max_uv, cfg->common.max_uv));
	}

	/* Fewest cycles off min_uv that give at least the requested minimum */
	min_uv = MAX(min_uv, cfg->common.min_uv);
	num = ((int64_t)min_uv - cfg->common.min_uv) * span_pulse;
	if (span_pulse > 0) {
		pulse = data->pulse_at_min + (int32_t)DIV_ROUND_UP(num, span_uv);
	} else {
		pulse = data->pulse_at_min - (int32_t)DIV_ROUND_UP(-num, span_uv);
	}
	uv = pulse_uv(dev, pulse);
	if (uv > MIN(max_uv, cfg->common.max_uv)) {
		return -EINVAL;
	}
	if (uv == data->uv) {
		return 0;
	}

	ret = pwm_set_cycles(cfg->pwm.dev, cfg->pwm.channel, data->period, pulse, cfg->pwm.flags);
	if (ret != 0) {
		return ret;
	}

	if (cfg->ramp_uv_per_us != 0U) {
		/* Unknown start voltage (at init): anywhere in the range */
		uint32_t step = (data->uv == INT32_MIN) ? (uint32_t)span_uv : abs(uv - data->uv);

		k_busy_wait(DIV_ROUND_UP(step, cfg->ramp_uv_per_us));
	}
	data->uv = uv;

	return 0;
}

static DEVICE_API(regulator, regulator_pwm_api) = {
	.set_voltage = regulator_pwm_set_voltage,
};

static int regulator_pwm_init(const struct device *dev)
{
	const struct regulator_pwm_config *cfg = dev->config;
	struct regulator_pwm_data *data = dev->data;
	uint64_t cycles_per_sec;
	int ret;

	if (!pwm_is_ready_dt(&cfg->pwm)) {
		LOG_ERR("%s: PWM not ready", dev->name);
		return -ENODEV;
	}

	ret = pwm_get_cycles_per_sec(cfg->pwm.dev, cfg->pwm.channel, &cycles_per_sec);
	if (ret != 0) {
		return ret;
	}
	data->period = (uint32_t)(cfg->pwm.period * cycles_per_sec / NSEC_PER_SEC);
	data->pulse_at_min = (int32_t)((uint64_t)data->period * cfg->duty_at_min / 100U);
	data->pulse_at_max = (int32_t)((uint64_t)data->period * cfg->duty_at_max / 100U);
	if (data->pulse_at_min == data->pulse_at_max) {
		LOG_ERR("%s: no voltage step at this PWM period", dev->name);
		return -EINVAL;
	}

	regulator_common_data_init(dev);

	return regulator_common_init(dev, true);
}

#define REGULATOR_PWM_TABLE_INIT(inst)                                                             \
	.table = COND_CODE_1(DT_INST_NODE_HAS_PROP(inst, voltage_table),                           \
			     ((const uint32_t[])DT_INST_PROP(inst, voltage_table)), (NULL)),       \
	.table_len = DT_INST_PROP_LEN_OR(inst, voltage_table, 0),                                  \
	.duty_unit = DT_INST_PROP(inst, pwm_dutycycle_unit),

#define REGULATOR_PWM_DEFINE(inst)                                                                 \
	BUILD_ASSERT(DT_INST_PROP(inst, regulator_min_microvolt) <                                 \
		     DT_INST_PROP(inst, regulator_max_microvolt), "empty voltage range");          \
	static struct regulator_pwm_data data##inst = {                                            \
		.uv = INT32_MIN,                                                                   \
	};                                                                                         \
	static const struct regulator_pwm_config config##inst = {                                  \
		.common = REGULATOR_DT_INST_COMMON_CONFIG_INIT(inst),                              \
		.pwm = PWM_DT_SPEC_INST_GET(inst),                                                 \
		.duty_at_min = DT_INST_PROP_BY_IDX(inst, pwm_dutycycle_range, 0),                  \
		.duty_at_max = DT_INST_PROP_BY_IDX(inst, pwm_dutycycle_range, 1),                  \
		.ramp_uv_per_us = DT_INST_PROP_OR(inst, regulator_ramp_delay, 0),                  \
		REGULATOR_PWM_TABLE_INIT(inst)                                                     \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, regulator_pwm_init, NULL, &data##inst, &config##inst,          \
			      POST_KERNEL, CONFIG_REGULATOR_PWM_INIT_PRIORITY,                     \
			      &regulator_pwm_api);

DT_INST_FOREACH_STATUS_OKAY(REGULATOR_PWM_DEFINE)
