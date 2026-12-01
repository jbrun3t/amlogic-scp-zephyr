/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pins of the always-on pin mux of the Amlogic G12A, G12B and SM1, for the pinmux cells of
 * amlogic,g12a-ao-pinctrl: AML_PINMUX(pin, function), function 0 being GPIO. A pin is its 4-bit
 * function field: mux register (0: AO_RTI_PINMUX_REG0, 1: AO_RTI_PINMUX_REG1) and slot (bits
 * 4 * slot + 3 to 4 * slot), as in the A311D datasheet and Linux pinctrl-meson-g12a.c.
 */
#ifndef ZEPHYR_INCLUDE_DT_BINDINGS_PINCTRL_AMLOGIC_G12A_AO_PINCTRL_H_
#define ZEPHYR_INCLUDE_DT_BINDINGS_PINCTRL_AMLOGIC_G12A_AO_PINCTRL_H_

/* Cell layout: register [11:8], slot [6:4], function [3:0] */
#define AML_AO_PIN(reg, slot)	(((reg) << 8) | ((slot) << 4))
#define AML_PINMUX(pin, func)	((pin) | (func))

#define G12A_GPIOAO_0		AML_AO_PIN(0, 0)
#define G12A_GPIOAO_1		AML_AO_PIN(0, 1)
#define G12A_GPIOAO_2		AML_AO_PIN(0, 2)
#define G12A_GPIOAO_3		AML_AO_PIN(0, 3)
#define G12A_GPIOAO_4		AML_AO_PIN(0, 4)
#define G12A_GPIOAO_5		AML_AO_PIN(0, 5)
#define G12A_GPIOAO_6		AML_AO_PIN(0, 6)
#define G12A_GPIOAO_7		AML_AO_PIN(0, 7)
#define G12A_GPIOAO_8		AML_AO_PIN(1, 0)
#define G12A_GPIOAO_9		AML_AO_PIN(1, 1)
#define G12A_GPIOAO_10		AML_AO_PIN(1, 2)
#define G12A_GPIOAO_11		AML_AO_PIN(1, 3)
#define G12A_GPIOE_0		AML_AO_PIN(1, 4)
#define G12A_GPIOE_1		AML_AO_PIN(1, 5)
#define G12A_GPIOE_2		AML_AO_PIN(1, 6)
#define G12A_TEST_N		AML_AO_PIN(1, 7)

#endif /* ZEPHYR_INCLUDE_DT_BINDINGS_PINCTRL_AMLOGIC_G12A_AO_PINCTRL_H_ */
