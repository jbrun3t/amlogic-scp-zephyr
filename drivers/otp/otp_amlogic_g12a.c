/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * eFuse of the Amlogic G12A, G12B, SM1 and AXG, read from the system control processor. The
 * controller reads one 16-byte block at a time: write the block number to START, wait for its busy
 * bit, then read RDATA0-3.
 */
#define DT_DRV_COMPAT amlogic_g12a_efuse

#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/otp.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "otp_amlogic.h"

#define EFUSE_START		0x04
#define EFUSE_BUSY		BIT(31)
#define EFUSE_RDATA(n)		(0x20 + 4 * (n))
#define EFUSE_TIMEOUT_US	1000

static int efuse_read_block(mm_reg_t base, unsigned int block, uint8_t *buf)
{
	uint32_t w[4];

	sys_write32(block, base + EFUSE_START);
	if (!WAIT_FOR(!(sys_read32(base + EFUSE_START) & EFUSE_BUSY), EFUSE_TIMEOUT_US,
		      k_busy_wait(1))) {
		return -ETIMEDOUT;
	}

	for (int i = 0; i < 4; i++) {
		w[i] = sys_read32(base + EFUSE_RDATA(i));
	}
	memcpy(buf, w, sizeof(w));

	return 0;
}

static DEVICE_API(otp, efuse_api) = {
	.read = otp_amlogic_read,
};

#define EFUSE_DEFINE(inst)                                                                         \
	static const struct otp_amlogic_config efuse_config_##inst = {                             \
		.base = DT_INST_REG_ADDR(inst),                                                    \
		.read_block = efuse_read_block,                                                    \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, NULL, NULL, NULL, &efuse_config_##inst, PRE_KERNEL_1,          \
			      CONFIG_OTP_INIT_PRIORITY, &efuse_api);

DT_INST_FOREACH_STATUS_OKAY(EFUSE_DEFINE)
