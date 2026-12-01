/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC reset, as Amlogic's GXL BL30 does it (0x10003770): the CPU and VDDEE rails stay as they are.
 * CPU0, powered down in standby, gets its power back first: the BootROM runs on it.
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_io.h"
#include "aml_reset.h"

#define AO_RTI_PWR_SYS_CPU_CNTL0	0xc81000e0
#define AO_RTI_PWR_SYS_CPU_CNTL1	0xc81000e4
#define AO_RTI_PWR_SYS_CPU_MEM_PD1	0xc81000f8
#define AO_SEC_GP_CFG7			0xc810025c
#define HHI_SYS_CPU_RESET_CNTL		0xc883c160

#define CNTL1_SWITCH(n)			(3U << (2U * ((n) + 1U)))
#define GP_CFG7_WARM(n)			BIT(8U + (n))

/* sys_reboot() stops the system clock before the SoC reset: time with ISA timer E (1 MHz) */
static void timer_e_delay_us(uint32_t us)
{
	uint32_t start = sys_read32(ISA_TIMERE);

	while (sys_read32(ISA_TIMERE) - start < us) {
	}
}

/*
 * Give CPU0 power back, held in reset, for the BootROM after a watchdog reset: the core power
 * controls are AO registers, which that reset leaves as they are.
 */
static void gx_cpu0_boot_power(void)
{
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(0));
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_SWITCH(0), 0);
	timer_e_delay_us(50);
	/* its memories: without them the S805X BootROM stops after its first console output */
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, GENMASK(3, 0), 0);
	timer_e_delay_us(100);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, BIT(0), 0);
	aml_rmw(AO_SEC_GP_CFG7, GP_CFG7_WARM(0), 0);
}

/* Any reboot type resets the whole SoC: the AP depends on the SCP. */
void sys_arch_reboot(int type)
{
	ARG_UNUSED(type);

	gx_cpu0_boot_power();
	aml_soc_reset();
}
