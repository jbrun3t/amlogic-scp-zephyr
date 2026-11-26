/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * eFuse of the Amlogic GXL, read from the system control processor as Amlogic's GXL BL30 reads it
 * (0x10001588): one 16-byte block at a time, through EFUSE_CNTL1 with the read enabled, a block
 * select, then a start bit whose busy flag clears once RDATA0-3 hold the block.
 */
#define DT_DRV_COMPAT amlogic_gxl_efuse

#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/otp.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "otp_amlogic.h"

#define EFUSE_CNTL0		0x00
#define EFUSE_CNTL0_READ	0x05286060	/* Amlogic's read timings */
#define EFUSE_CNTL1		0x04
#define CNTL1_BLOCK		GENMASK(6, 0)
#define CNTL1_IDLE_BUSY		BIT(16)
#define CNTL1_BLOCK_SEL		BIT(24)
#define CNTL1_START		BIT(25)
#define CNTL1_BUSY		BIT(26)
#define CNTL1_READ_EN		BIT(28)
/* Bits Amlogic's BL30 keeps when selecting a block */
#define CNTL1_KEEP		0xf6ffef80
#define EFUSE_RDATA(n)		(0x24 + 4 * (n))
#define EFUSE_TIMEOUT_US	1000

static int efuse_read_block(mm_reg_t base, unsigned int block, uint8_t *buf)
{
	mm_reg_t cntl1 = base + EFUSE_CNTL1;
	uint32_t w[4];
	int ret = 0;

	sys_write32(EFUSE_CNTL0_READ, base + EFUSE_CNTL0);
	sys_write32(sys_read32(cntl1) | CNTL1_READ_EN, cntl1);
	if (!WAIT_FOR(!(sys_read32(cntl1) & CNTL1_IDLE_BUSY), EFUSE_TIMEOUT_US, k_busy_wait(1))) {
		ret = -ETIMEDOUT;
		goto out;
	}
	sys_write32((sys_read32(cntl1) & CNTL1_KEEP) | CNTL1_BLOCK_SEL |
		    FIELD_PREP(CNTL1_BLOCK, block), cntl1);
	sys_write32(sys_read32(cntl1) | CNTL1_START, cntl1);
	if (!WAIT_FOR(!(sys_read32(cntl1) & CNTL1_BUSY), EFUSE_TIMEOUT_US, k_busy_wait(1))) {
		ret = -ETIMEDOUT;
		goto out;
	}

	for (int i = 0; i < 4; i++) {
		w[i] = sys_read32(base + EFUSE_RDATA(i));
	}
	memcpy(buf, w, sizeof(w));
out:
	sys_write32(sys_read32(cntl1) & ~CNTL1_READ_EN, cntl1);

	return ret;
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
