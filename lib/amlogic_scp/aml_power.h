/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * DRAM power, as the system control processor drives it.
 */
#ifndef ZEPHYR_LIB_AMLOGIC_SCP_AML_POWER_H_
#define ZEPHYR_LIB_AMLOGIC_SCP_AML_POWER_H_

/* Put the DRAM in self-refresh, no master left to use it; 0 or -errno. */
int aml_dram_suspend(void);
/* Bring the DRAM out of self-refresh; 0 or -errno. */
int aml_dram_resume(void);

#endif /* ZEPHYR_LIB_AMLOGIC_SCP_AML_POWER_H_ */
