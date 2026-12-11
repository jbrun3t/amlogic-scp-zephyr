/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic's secure SCPI dialect, as mainline TF-A speaks it (plat/amlogic/common/aml_scpi.c):
 * TF-A writes the request payload to shared SRAM and rings the "rx" mailbox channel of the
 * amlogic,scp-secure-scpi node with cmd [7:0] | size [28:20]; the SCP answers with the reply
 * payload in shared SRAM and a word with the reply size in [28:20] on "tx". TF-A waits for its
 * request to be cleared, then for the answer, without time-out: every request gets an answer.
 */
#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/device.h>
#include <zephyr/drivers/mbox.h>
#include <zephyr/drivers/otp.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>

#include "scp.h"

#define PAYLOAD_MAX		0x200

#define MSG_CMD(w)		((w) & 0xff)
#define MSG_SIZE(w)		(((w) >> 20) & 0x1ff)
#define MSG(cmd, size)		((cmd) | ((size) << 20))

#define CMD_SET_CSS_POWER_STATE	0x04
#define CMD_SET_SYS_POWER_STATE	0x08
#define CMD_JTAG_SET_STATE	0xc0
#define CMD_EFUSE_READ		0xc2
#define CMD_THERMAL_SYNC	0xc3
#define CMD_CHIP_ID		0xc6

#define POWER_ON		0
#define POWER_OFF		3
#define SYS_SHUTDOWN		0
#define SYS_REBOOT		1
#define STATE_WAKE		BIT(20)

static const struct mbox_dt_spec rx = MBOX_DT_SPEC_GET(SECURE_SCPI_NODE, rx);
static const struct mbox_dt_spec tx = MBOX_DT_SPEC_GET(SECURE_SCPI_NODE, tx);
static uint32_t request;
static struct k_work request_work;

static uint32_t req_word(unsigned int i)
{
	return sys_read32(SCPI_SEC_AP_TO_SCP + 4 * i);
}

static void reply(uint32_t cmd, size_t size)
{
	uint32_t word = MSG(cmd, size);
	struct mbox_msg msg = { .data = &word, .size = sizeof(word) };

	mbox_send_dt(&tx, &msg);
}

/*
 * Power a CPU down until its next interrupt. One that does not go down is restarted, to resume as
 * from a wake-up.
 */
static int cpu_off_wake(unsigned int cluster, unsigned int cpu)
{
	static bool no_wake_lines_told;
	int ret = aml_ap_power_cpu_off(SCP_AML_AP_POWER, cluster, cpu);

	if (ret) {
		printk("scp: cpu%u.%u power down failed: %d, restart\n", cluster, cpu, ret);
		return aml_ap_power_cpu_restart(SCP_AML_AP_POWER, cluster, cpu);
	}

	ret = aml_ap_power_cpu_wake_arm(SCP_AML_AP_POWER, cluster, cpu);
	if (ret == -ENOSYS) {
		if (!no_wake_lines_told) {
			printk("scp: no cpu wake lines: cpus stay off until a power-on request\n");
			no_wake_lines_told = true;
		}
		ret = 0;
	}

	return ret;
}

static void css_power_state(uint32_t cmd)
{
	/*
	 * cpu [3:0], cluster [7:4], cpu state [11:8], cluster state [15:12], CSS state [19:16],
	 * wake [20]: a CPU going off with the CSS on comes back at its next interrupt
	 */
	uint32_t state = req_word(0);
	unsigned int cpu = state & 0xf;
	unsigned int cluster = (state >> 4) & 0xf;
	unsigned int cpu_state = (state >> 8) & 0xf;
	unsigned int css_state = (state >> 16) & 0xf;
	int ret = -EINVAL;

	if (cluster >= aml_ap_power_num_clusters(SCP_AML_AP_POWER)) {
		printk("scp: CSS power state 0x%x: no cluster %u\n", state, cluster);
		reply(cmd, 0);
		return;
	}

	switch (cpu_state) {
	case POWER_ON:
		aml_ap_power_cpu_wake_disarm(SCP_AML_AP_POWER, cluster, cpu);
		ret = aml_ap_power_cpu_on(SCP_AML_AP_POWER, cluster, cpu);
		reply(cmd, 0);
		break;
	case POWER_OFF:
		/* The CPU going off waits for this answer before its WFI */
		reply(cmd, 0);
		if (css_state == POWER_OFF) {
			scp_sys_suspend(cluster, cpu);
			ret = 0;
		} else if (state & STATE_WAKE) {
			ret = cpu_off_wake(cluster, cpu);
		} else {
			ret = aml_ap_power_cpu_off(SCP_AML_AP_POWER, cluster, cpu);
		}
		break;
	default:
		reply(cmd, 0);
		break;
	}

	if (ret) {
		printk("scp: CSS power state 0x%x: %d\n", state, ret);
	}
}

static void sys_power_state(uint32_t cmd)
{
	uint8_t state = sys_read8(SCPI_SEC_AP_TO_SCP);

	/*
	 * TF-A waits for the answer, then for the reset in WFI, which an interrupt ends: reset
	 * without answering, TF-A is still waiting. Power-off needs the answer first, for the
	 * CPU to reach WFI and be powered down.
	 */
	if (state == SYS_REBOOT) {
		sys_reboot(SYS_REBOOT_COLD);
	} else if (state == SYS_SHUTDOWN) {
		sys_write32(0, SCPI_SEC_SCP_TO_AP);
		reply(cmd, 4);
		scp_sys_off();
	}
	printk("scp: unknown system power state %u\n", state);
	sys_write32(-EINVAL, SCPI_SEC_SCP_TO_AP);
	reply(cmd, 4);
}

/* Answer: byte count, then the eFuse bytes; a count of 0 on error */
static void efuse_read(uint32_t cmd)
{
	uint32_t offset = req_word(0);
	uint32_t size = req_word(1);
	/* off the work queue stack, too small for it; requests are handled one at a time */
	static uint8_t buf[PAYLOAD_MAX - 4];
	int ret = -EINVAL;

	if (size <= sizeof(buf)) {
		ret = otp_read(SCP_EFUSE, offset, buf, size);
	}
	if (ret) {
		printk("scp: efuse read 0x%x+0x%x: %d\n", offset, size, ret);
		size = 0;
	}

	for (uint32_t i = 0; i < size; i++) {
		sys_write8(buf[i], SCPI_SEC_SCP_TO_AP + 4 + i);
	}
	sys_write32(size, SCPI_SEC_SCP_TO_AP);
	reply(cmd, size + 4);
}

/*
 * 16 bytes: a version word from AO_SEC_SD_CFG8 (bytes 3, 1, 2, low to high), then the 12 BootROM
 * ID bytes reversed. 12 bytes: the ID bytes as is, with a reply size of 0 to distinguish it.
 */
static void chip_id(uint32_t cmd, size_t size)
{
	uint32_t cfg8 = sys_read32(AO_SEC_SD_CFG8);

	if (size == 16) {
		sys_write32(((cfg8 >> 24) & 0xff) | (((cfg8 >> 8) & 0xff) << 8) |
			    (((cfg8 >> 16) & 0xff) << 16), SCPI_SEC_SCP_TO_AP);
		for (int i = 0; i < 12; i++) {
			sys_write8(sys_read8(BOOTROM_CHIP_ID + 11 - i), SCPI_SEC_SCP_TO_AP + 4 + i);
		}
		reply(cmd, 16);
	} else {
		for (int i = 0; i < 12; i++) {
			sys_write8(sys_read8(BOOTROM_CHIP_ID + i), SCPI_SEC_SCP_TO_AP + i);
		}
		reply(cmd, 0);
	}
}

/* byte 0: select, byte 1: 0 on, 1 off */
static void jtag_set_state(uint32_t cmd)
{
	uint32_t req = req_word(0);
	int ret = aml_jtag_set(((req >> 8) & 0xff) == 0, req & 0xff);

	if (ret) {
		printk("scp: JTAG 0x%x: %d\n", req, ret);
	}
	reply(cmd, 0);
}

static void request_handler(struct k_work *work)
{
	uint32_t word = request;
	uint32_t cmd = MSG_CMD(word);

	switch (cmd) {
	case CMD_SET_CSS_POWER_STATE:
		css_power_state(cmd);
		break;
	case CMD_SET_SYS_POWER_STATE:
		sys_power_state(cmd);
		break;
	case CMD_EFUSE_READ:
		efuse_read(cmd);
		break;
	case CMD_CHIP_ID:
		chip_id(cmd, MSG_SIZE(word));
		break;
	case CMD_THERMAL_SYNC:
		aml_thermal_trim_init();
		reply(cmd, 0);
		break;
	case CMD_JTAG_SET_STATE:
		jtag_set_state(cmd);
		break;
	default:
		printk("scp: unknown secure request 0x%08x\n", word);
		reply(cmd, 0);
		break;
	}
}

static void secure_rx(const struct device *dev, mbox_channel_id_t ch, void *user_data,
		      struct mbox_msg *msg)
{
	/* TF-A holds its mailbox lock until it has the answer: one request at a time */
	memcpy(&request, msg->data, sizeof(request));
	k_work_submit(&request_work);
}

int scpi_legacy_init(void)
{
	int ret;

	if (!mbox_is_ready_dt(&rx) || !mbox_is_ready_dt(&tx)) {
		return -ENODEV;
	}

	k_work_init(&request_work, request_handler);
	ret = mbox_register_callback_dt(&rx, secure_rx, NULL);
	if (ret) {
		return ret;
	}

	return mbox_set_enabled_dt(&rx, true);
}
