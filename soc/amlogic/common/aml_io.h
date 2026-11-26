/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register access of the SoC code and the SCP services.
 */
#ifndef ZEPHYR_SOC_AMLOGIC_COMMON_AML_IO_H_
#define ZEPHYR_SOC_AMLOGIC_COMMON_AML_IO_H_

#include <stdint.h>
#include <zephyr/arch/cpu.h>
#include <zephyr/sys/sys_io.h>

/* Clear then set bits of a register, without locking: callers do not race on a register. */
static inline void aml_rmw(mm_reg_t addr, uint32_t clr, uint32_t set)
{
	sys_write32((sys_read32(addr) & ~clr) | set, addr);
}

#endif /* ZEPHYR_SOC_AMLOGIC_COMMON_AML_IO_H_ */
