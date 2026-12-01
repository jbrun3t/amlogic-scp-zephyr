/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pin of the G12 always-on pin mux (amlogic,g12a-ao-pinctrl), decoded from its pinmux cell
 * (dt-bindings/pinctrl/amlogic-g12a-ao-pinctrl.h).
 */
#ifndef ZEPHYR_SOC_AMLOGIC_G12_PINCTRL_SOC_H_
#define ZEPHYR_SOC_AMLOGIC_G12_PINCTRL_SOC_H_

#include <stdint.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>

typedef struct pinctrl_soc_pin {
	uint8_t reg;	/* mux register, from AO_RTI_PINMUX_REG0 */
	uint8_t slot;	/* 4-bit field in the register */
	uint8_t func;
} pinctrl_soc_pin_t;

#define Z_PINCTRL_AML_PIN_INIT(cell)                                                               \
	{ .reg = FIELD_GET(GENMASK(11, 8), cell), .slot = FIELD_GET(GENMASK(6, 4), cell),          \
	  .func = FIELD_GET(GENMASK(3, 0), cell) },

#define Z_PINCTRL_STATE_PIN_INIT(node_id, prop, idx)                                               \
	Z_PINCTRL_AML_PIN_INIT(DT_PROP_BY_IDX(node_id, prop, idx))

#define Z_PINCTRL_STATE_PINS_INIT(node_id, prop)                                                   \
	{ DT_FOREACH_CHILD_VARGS(DT_PHANDLE(node_id, prop), DT_FOREACH_PROP_ELEM, pinmux,          \
				 Z_PINCTRL_STATE_PIN_INIT) }

#endif /* ZEPHYR_SOC_AMLOGIC_G12_PINCTRL_SOC_H_ */
