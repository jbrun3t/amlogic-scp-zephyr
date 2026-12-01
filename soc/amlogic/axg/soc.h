/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_SOC_AMLOGIC_AXG_SOC_H_
#define ZEPHYR_SOC_AMLOGIC_AXG_SOC_H_

#ifndef _ASMLANGUAGE
#include <cmsis_core_m_defaults.h>
#endif

/* Registers the SCP services share across Amlogic SoCs, at their AXG addresses */
#define AO_RTI_STATUS_REG3	0xff80001c	/* reboot reason, kept over the watchdog reset */
#define AO_DEBUG_REG2		0xff8000a8	/* virtual RTC alarm */
#define AO_SEC_SD_CFG8		0xff800220	/* chip id and revision */
#define AO_SEC_SD_CFG15		0xff80023c
#define ISA_TIMERE		0xffd0f188	/* 1 MHz counter, low word */
#define ISA_TIMERE_HI		0xffd0f18c

/* Secure SCPI payloads in the AP SRAM, and the chip id the BootROM leaves there (12 bytes) */
#define SCPI_SEC_AP_TO_SCP	0xfffd3a00
#define SCPI_SEC_SCP_TO_AP	0xfffd3800
#define BOOTROM_CHIP_ID		0xfffd3c04

/*
 * Non-secure SCPI shared memory of Linux (meson-axg.dtsi cpu_scp_lpri, cpu_scp_hpri): the reply at
 * +0, the request at +0x200.
 */
#define SCPI_NS_LP_REPLY	0xfffd3000
#define SCPI_NS_LP_REQUEST	0xfffd3200
#define SCPI_NS_HP_REPLY	0xfffd3400
#define SCPI_NS_HP_REQUEST	0xfffd3600

#endif /* ZEPHYR_SOC_AMLOGIC_AXG_SOC_H_ */
