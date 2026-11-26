/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * What differs between the G12 SoCs in the SCP services outside their CPU power sequences, defined
 * by the SoC's file.
 */
#ifndef ZEPHYR_LIB_AMLOGIC_SCP_G12_G12_SOC_H_
#define ZEPHYR_LIB_AMLOGIC_SCP_G12_G12_SOC_H_

#include <stdbool.h>
#include <stdint.h>

#include "aml_power.h"

struct g12_soc_data {
	unsigned int num_clusters;
	unsigned int cluster_cpus[AML_MAX_CLUSTERS];
	/* DMC_CHAN_STS once every DMC port is idle */
	uint32_t dmc_chan_idle;
	/* AO_CHIP_REV of a revision B chip */
	uint32_t chip_rev_b;
	/* The BootROM's package byte has its nibbles swapped */
	bool package_swapped;
	/* The thermal calibration is valid only with a sensor type in eFuse */
	bool thermal_type_required;
};

extern const struct g12_soc_data g12_soc;

#endif /* ZEPHYR_LIB_AMLOGIC_SCP_G12_G12_SOC_H_ */
