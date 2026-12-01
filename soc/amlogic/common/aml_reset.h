/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef ZEPHYR_SOC_AMLOGIC_COMMON_AML_RESET_H_
#define ZEPHYR_SOC_AMLOGIC_COMMON_AML_RESET_H_

/* Reset the SoC through the AO watchdog at its first tick; returns only if the driver refuses. */
void aml_soc_reset(void);

#endif /* ZEPHYR_SOC_AMLOGIC_COMMON_AML_RESET_H_ */
