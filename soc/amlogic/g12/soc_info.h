/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * What the SoC information code (soc_info.c) does differently per G12 SoC, defined by the SoC's
 * file (soc_info_g12a.c for G12A and SM1, soc_info_g12b.c).
 */
#ifndef ZEPHYR_SOC_AMLOGIC_G12_SOC_INFO_H_
#define ZEPHYR_SOC_AMLOGIC_G12_SOC_INFO_H_

#include <stdbool.h>
#include <stdint.h>

struct g12_soc_info {
	/* AO_CHIP_REV of a revision B chip */
	uint32_t chip_rev_b;
	/* The BootROM's package byte has its nibbles swapped */
	bool package_swapped;
	/* The thermal calibration is valid only with a sensor type in eFuse */
	bool thermal_type_required;
};

extern const struct g12_soc_info g12_soc_info;

#endif /* ZEPHYR_SOC_AMLOGIC_G12_SOC_INFO_H_ */
