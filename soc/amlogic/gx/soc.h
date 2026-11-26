/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_SOC_AMLOGIC_GX_SOC_H_
#define ZEPHYR_SOC_AMLOGIC_GX_SOC_H_

#ifndef _ASMLANGUAGE
#include <cmsis_core_m_defaults.h>
#endif

/* Registers the SCP services share across Amlogic SoCs, at their GX addresses */
#define AO_RTI_STATUS_REG3	0xc810001c	/* reboot reason, kept over the watchdog reset */
#define AO_DEBUG_REG2		0xc81000a8	/* virtual RTC alarm */
#define AO_WATCHDOG_CNTL	0xc8100120
#define AO_SEC_SD_CFG8		0xc8100220	/* chip id and revision */
#define AO_SEC_SD_CFG15		0xc810023c
#define ISA_TIMERE		0xc1109988	/* 1 MHz counter, low word */
#define ISA_TIMERE_HI		0xc110998c

/* Secure SCPI payloads in the AP SRAM, and the chip id the BootROM leaves there (12 bytes) */
#define SCPI_SEC_AP_TO_SCP	0xd9013a00
#define SCPI_SEC_SCP_TO_AP	0xd9013800
#define BOOTROM_CHIP_ID		0xd9013c24

/*
 * Non-secure SCPI shared memory of Linux (meson-gx.dtsi cpu_scp_lpri, cpu_scp_hpri at 0xc8013000
 * and 0xc8013400), through the secure alias of the AP SRAM: the reply at +0, the request at +0x200.
 */
#define SCPI_NS_LP_REPLY	0xd9013000
#define SCPI_NS_LP_REQUEST	0xd9013200
#define SCPI_NS_HP_REPLY	0xd9013400
#define SCPI_NS_HP_REQUEST	0xd9013600

#endif /* ZEPHYR_SOC_AMLOGIC_GX_SOC_H_ */
