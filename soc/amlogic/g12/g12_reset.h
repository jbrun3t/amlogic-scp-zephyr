/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * What differs between the G12 SoCs in their reset, defined by the SoC's file.
 */
#ifndef ZEPHYR_SOC_AMLOGIC_G12_G12_RESET_H_
#define ZEPHYR_SOC_AMLOGIC_G12_G12_RESET_H_

/* GPIOE pins, from GPIOE_0, driving the CPU and VDDEE PWMs: released before a reset */
extern const unsigned int g12_pwm_gpioe_pins;

#endif /* ZEPHYR_SOC_AMLOGIC_G12_G12_RESET_H_ */
