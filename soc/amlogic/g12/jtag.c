/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * JTAG access, as Amlogic's BL30 grants it (SM1 0x100018e4, 0x10001858): the debug port of the
 * SCP (M3) or of the AP cluster 0 (A55 on SM1, A53 on G12A and G12B), on the AO pins (GPIOAO_6
 * to 9, saved and restored) or on the EE pins. The G12B A73 port is not offered: TF-A's selects
 * do not name it.
 * Secure JTAG (AO_SEC_SD_CFG10 bit 11, password scheme) is not supported.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_jtag.h"

#define AO_RTI_PINMUX_REG0	0xff800014
#define AO_RTI_PINMUX_REG1	0xff800018
#define AO_CPU_CNTL4		0xff8000fc
#define AO_SEC_SD_CFG10		0xff800228
#define AO_SEC_JTAG_SCP_CTRL	0xff8002d8
#define SYS_CPU_CFG0		0xff634648
#define SYS_CPU_CFG8		0xff634668

#define CFG10_SECURE_JTAG	BIT(11)
#define JTAG_CTRL_M3		0x3000
#define JTAG_CTRL_AP		0x5300

/* TF-A's selects (plat/amlogic/g12a/g12a_def.h) */
#define JTAG_M3_AO		0
#define JTAG_M3_EE		1
#define JTAG_AP_AO		2
#define JTAG_AP_EE		3

static struct {
	bool saved;
	uint32_t mux, mux1;
} ao_pins;

static void ao_pins_jtag(bool on)
{
	if (on && !ao_pins.saved) {
		ao_pins.mux = sys_read32(AO_RTI_PINMUX_REG0);
		ao_pins.mux1 = sys_read32(AO_RTI_PINMUX_REG1);
		ao_pins.saved = true;
		aml_rmw(AO_RTI_PINMUX_REG0, 0, 0x11000000);	/* GPIOAO_6, 7 */
		aml_rmw(AO_RTI_PINMUX_REG1, 0, 0x11);		/* GPIOAO_8, 9 */
	} else if (!on && ao_pins.saved) {
		sys_write32(ao_pins.mux, AO_RTI_PINMUX_REG0);
		sys_write32(ao_pins.mux1, AO_RTI_PINMUX_REG1);
		ao_pins.saved = false;
	}
}

int aml_jtag_set(bool on, unsigned int select)
{
	bool m3 = select == JTAG_M3_AO || select == JTAG_M3_EE;

	if (select > JTAG_AP_EE) {
		return -EINVAL;
	}
	if (on && (sys_read32(AO_SEC_SD_CFG10) & CFG10_SECURE_JTAG)) {
		return -EPERM;
	}

	if (on) {
		if (select == JTAG_M3_AO || select == JTAG_AP_AO) {
			ao_pins_jtag(true);
		}
		/*
		 * Debug enables of the M3 (AO_CPU_CNTL4 [4:0]) or of the AP (SYS_CPU_CFG0 [15:0],
		 * SYS_CPU_CFG8 bit 10), written as Amlogic's BL30 writes them, fields undocumented;
		 * then JTAG_SCP_CTRL routes the port to the M3 or to the AP.
		 */
		if (m3) {
			aml_rmw(AO_CPU_CNTL4, BIT(4), 0);
			aml_rmw(AO_CPU_CNTL4, 0, 0x1f);
			aml_rmw(AO_SEC_JTAG_SCP_CTRL, 0, JTAG_CTRL_M3);
		} else {
			aml_rmw(SYS_CPU_CFG0, 0, 0xffff);
			aml_rmw(SYS_CPU_CFG8, 0, BIT(10));
			aml_rmw(AO_SEC_JTAG_SCP_CTRL, 0, JTAG_CTRL_AP);
		}
	} else {
		aml_rmw(AO_SEC_JTAG_SCP_CTRL, m3 ? JTAG_CTRL_M3 : JTAG_CTRL_AP, 0);
		ao_pins_jtag(false);
	}

	return 0;
}
