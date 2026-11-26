/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * eFuse reads shared by the Amlogic eFuse drivers: 512 bytes, read 16 at a time by the SoC's block
 * reader.
 */
#ifndef ZEPHYR_DRIVERS_OTP_OTP_AMLOGIC_H_
#define ZEPHYR_DRIVERS_OTP_OTP_AMLOGIC_H_

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <zephyr/device.h>

#define OTP_AMLOGIC_SIZE	512
#define OTP_AMLOGIC_BLOCK	16

struct otp_amlogic_config {
	mm_reg_t base;
	/* Read block number block (OTP_AMLOGIC_BLOCK bytes) into buf; 0 or -errno */
	int (*read_block)(mm_reg_t base, unsigned int block, uint8_t *buf);
};

/* otp_read() of any byte range of the eFuse */
int otp_amlogic_read(const struct device *dev, off_t offset, void *buf, size_t len);

#endif /* ZEPHYR_DRIVERS_OTP_OTP_AMLOGIC_H_ */
