/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC data the SCP publishes for the AP: the identification and the thermal calibration.
 */
#ifndef ZEPHYR_SOC_AMLOGIC_COMMON_AML_SOC_INFO_H_
#define ZEPHYR_SOC_AMLOGIC_COMMON_AML_SOC_INFO_H_

/* Publish the SoC identification and the thermal calibration, read from eFuse, for the AP. */
void aml_soc_info_init(void);
/* Copy the thermal sensors' eFuse calibration to the AO registers the AP reads; 0 or -errno. */
int aml_thermal_trim_init(void);

#endif /* ZEPHYR_SOC_AMLOGIC_COMMON_AML_SOC_INFO_H_ */
