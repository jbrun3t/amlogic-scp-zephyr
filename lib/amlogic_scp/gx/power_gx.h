/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC part of the GX AP power (power_gx.c).
 */
#ifndef ZEPHYR_LIB_AMLOGIC_SCP_GX_POWER_GX_H_
#define ZEPHYR_LIB_AMLOGIC_SCP_GX_POWER_GX_H_

/* Wait for a core to idle before its power-down; 0 or -errno to leave it on. */
int gx_cpu_wait_idle(unsigned int cpu);

#endif /* ZEPHYR_LIB_AMLOGIC_SCP_GX_POWER_GX_H_ */
