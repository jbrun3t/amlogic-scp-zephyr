/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * JTAG access, as Amlogic's BL30 grants it (SM1 0x100018e4, 0x10001858): the debug port of the
 * SCP (M3) or of the AP cluster 0 (A55 on SM1, A53 on G12A and G12B), on the AO pins (GPIOAO_6
 * to 9, the "jtag" pin state of the jtag node, back to GPIO on withdrawal) or on the EE pins. The
 * G12B A73 port is not offered: TF-A's selects do not name it.
 * Secure JTAG (AO_SEC_SD_CFG10 bit 11, password scheme) is not supported.
 */
#include <errno.h>
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_jtag.h"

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

#define PINCTRL_STATE_JTAG	PINCTRL_STATE_PRIV_START

PINCTRL_DT_DEFINE(DT_NODELABEL(jtag));

/* Whether the AO pins carry the port: from the first AO grant to the withdrawal */
static bool ao_pins_on;

static int ao_pins_jtag(bool on)
{
	int ret;

	if (on == ao_pins_on) {
		return 0;
	}
	ret = pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(DT_NODELABEL(jtag)),
				  on ? PINCTRL_STATE_JTAG : PINCTRL_STATE_DEFAULT);
	if (ret == 0) {
		ao_pins_on = on;
	}

	return ret;
}

int aml_jtag_set(bool on, unsigned int select)
{
	bool m3 = select == JTAG_M3_AO || select == JTAG_M3_EE;
	int ret;

	if (select > JTAG_AP_EE) {
		return -EINVAL;
	}
	if (on && (sys_read32(AO_SEC_SD_CFG10) & CFG10_SECURE_JTAG)) {
		return -EPERM;
	}

	if (on) {
		if (select == JTAG_M3_AO || select == JTAG_AP_AO) {
			ret = ao_pins_jtag(true);
			if (ret) {
				return ret;
			}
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
		return ao_pins_jtag(false);
	}

	return 0;
}
