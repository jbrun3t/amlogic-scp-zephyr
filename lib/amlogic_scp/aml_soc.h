/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC services the system control processor offers the application processors.
 */
#ifndef ZEPHYR_LIB_AMLOGIC_SCP_AML_SOC_H_
#define ZEPHYR_LIB_AMLOGIC_SCP_AML_SOC_H_

#include <stdbool.h>
#include <zephyr/device.h>

/* Grant (on) or withdraw JTAG access, TF-A's select; 0 or -errno. */
int aml_jtag_set(bool on, unsigned int select);

/* Publish the SoC identification and the thermal calibration, read from efuse, for the AP. */
void aml_soc_info_init(const struct device *efuse);
/* Copy the thermal sensors' eFuse calibration to the AO registers the AP reads; 0 or -errno. */
int aml_thermal_trim_init(const struct device *efuse);

#endif /* ZEPHYR_LIB_AMLOGIC_SCP_AML_SOC_H_ */
