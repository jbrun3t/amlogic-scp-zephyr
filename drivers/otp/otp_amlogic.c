/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/sys/util.h>

#include "otp_amlogic.h"

int otp_amlogic_read(const struct device *dev, off_t offset, void *buf, size_t len)
{
	const struct otp_amlogic_config *cfg = dev->config;
	uint8_t block[OTP_AMLOGIC_BLOCK];
	uint8_t *out = buf;
	size_t done = 0;
	int ret;

	if (offset < 0 || offset >= OTP_AMLOGIC_SIZE || len > OTP_AMLOGIC_SIZE - offset) {
		return -EINVAL;
	}

	while (done < len) {
		size_t pos = offset + done;
		size_t n = MIN(OTP_AMLOGIC_BLOCK - pos % OTP_AMLOGIC_BLOCK, len - done);

		ret = cfg->read_block(cfg->base, pos / OTP_AMLOGIC_BLOCK, block);
		if (ret) {
			return ret;
		}
		memcpy(out + done, block + pos % OTP_AMLOGIC_BLOCK, n);
		done += n;
	}

	return 0;
}
