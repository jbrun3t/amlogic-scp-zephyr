/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Legacy (pre-1.0) SCPI as Linux speaks it to the SCP of the GX SoCs (drivers/firmware/arm_scpi.c,
 * "arm,scpi-pre-1.0"), for CPU DVFS and the temperature sensor. Linux rings the low or high
 * priority "rx" mailbox channel of the amlogic,scp-dvfs node with the command in bits [6:0], the
 * request in the channel's shared memory; the SCP writes a status word and the reply payload
 * there, then rings the matching "tx" channel.
 * Linux matches each answer to its oldest request on that channel: answer in order, each request
 * once.
 *
 * DVFS serves the operating points of the amlogic,scp-dvfs node: on the way up the supply is raised
 * before the clock, on the way down it is lowered after.
 */
#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/mbox.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "scp.h"

#define MSG_CMD(w)		((w) & 0x7f)
#define MSG(cmd, size)		((cmd) | ((size) << 20))

#define CMD_CAPABILITIES	0x02
#define CMD_SET_DVFS		0x0e
#define CMD_GET_DVFS		0x0f
#define CMD_GET_DVFS_INFO	0x0d
#define CMD_SENSOR_CAPABILITIES	0x1a

/* SCPI status codes */
#define SCPI_SUCCESS		0
#define SCPI_ERR_PARAM		1
#define SCPI_ERR_RANGE		6
#define SCPI_ERR_SUPPORT	10
#define SCPI_ERR_DEVICE		11

#define DVFS_NODE		DT_COMPAT_GET_ANY_STATUS_OKAY(amlogic_scp_dvfs)
#define DVFS_MAX_OPPS		16	/* GET_DVFS_INFO payload */

struct opp {
	uint32_t hz;
	int32_t uv;
};

#define OPP(node) { DT_PROP(node, opp_hz), DT_PROP(node, opp_microvolt) },

static const struct opp opps[] = { DT_FOREACH_CHILD(DVFS_NODE, OPP) };

BUILD_ASSERT(ARRAY_SIZE(opps) >= 1 && ARRAY_SIZE(opps) <= DVFS_MAX_OPPS, "1 to 16 OPPs");

static const struct device *const cpu_clk = DEVICE_DT_GET(DT_CLOCKS_CTLR(DVFS_NODE));
static const struct device *const cpu_supply = DEVICE_DT_GET(DT_PHANDLE(DVFS_NODE, cpu_supply));
static const clock_control_subsys_t cpu_clk_id =
	(clock_control_subsys_t)DT_CLOCKS_CELL(DVFS_NODE, id);
static unsigned int opp_cur;

struct channel {
	struct mbox_dt_spec rx, tx;
	uint32_t request, reply;
	uint32_t word;
	struct k_work work;
};

static struct channel channels[] = {
	{
		.rx = MBOX_DT_SPEC_GET(DVFS_NODE, low_rx),
		.tx = MBOX_DT_SPEC_GET(DVFS_NODE, low_tx),
		.request = SCPI_NS_LP_REQUEST,
		.reply = SCPI_NS_LP_REPLY,
	},
	{
		.rx = MBOX_DT_SPEC_GET(DVFS_NODE, high_rx),
		.tx = MBOX_DT_SPEC_GET(DVFS_NODE, high_tx),
		.request = SCPI_NS_HP_REQUEST,
		.reply = SCPI_NS_HP_REPLY,
	},
};

/* Status word, then the payload, then ring the AP */
static void answer(struct channel *ch, uint32_t cmd, uint32_t status, const void *payload,
		   size_t len)
{
	uint32_t word = MSG(cmd, len + 4);
	struct mbox_msg msg = { .data = &word, .size = sizeof(word) };
	const uint8_t *p = payload;

	sys_write32(status, ch->reply);
	for (size_t i = 0; i < len; i++) {
		sys_write8(p[i], ch->reply + 4 + i);
	}
	mbox_send_dt(&ch->tx, &msg);
}

/*
 * Request bytes, from a word read: with byte reads, a SET_DVFS request of 0x00000100 (domain 0,
 * index 1) read back as domain 1.
 */
static uint8_t request_byte(const struct channel *ch, unsigned int n)
{
	return (uint8_t)(sys_read32(ch->request) >> (8U * n));
}

static int opp_supply(const struct opp *opp)
{
	return regulator_set_voltage(cpu_supply, opp->uv, opp->uv);
}

static int opp_clock(const struct opp *opp)
{
	return clock_control_set_rate(cpu_clk, cpu_clk_id,
				      (clock_control_subsys_rate_t)(uintptr_t)opp->hz);
}

/* Move to OPP index; on error, back to the current one as far as possible */
static int opp_set(unsigned int index)
{
	const struct opp *from = &opps[opp_cur], *to = &opps[index];
	int ret;

	if (to->hz > from->hz) {
		ret = opp_supply(to);
		if (ret == 0) {
			ret = opp_clock(to);
			if (ret != 0) {
				opp_clock(from);
				opp_supply(from);
			}
		}
	} else {
		ret = opp_clock(to);
		if (ret == 0) {
			/* Too high a supply is safe: keep the new OPP */
			if (opp_supply(to) != 0) {
				printk("scp: dvfs: supply stays at %d uV\n", from->uv);
			}
		} else {
			opp_clock(from);
		}
	}
	if (ret != 0) {
		printk("scp: dvfs: OPP %u: %d\n", index, ret);
		return ret;
	}
	opp_cur = index;

	return 0;
}

/* Domain 0, the A53 cluster */
static void dvfs_info(struct channel *ch, uint32_t cmd)
{
	uint8_t domain = request_byte(ch, 0);
	struct {
		uint8_t domain;
		uint8_t count;
		uint16_t latency_us;
		struct {
			uint32_t hz;
			uint32_t mv;
		} opp[DVFS_MAX_OPPS];
	} __packed info = {
		.domain = domain,
		.count = ARRAY_SIZE(opps),
		.latency_us = DIV_ROUND_UP(DT_PROP(DVFS_NODE, clock_latency_ns), 1000),
	};

	if (domain != 0U) {
		answer(ch, cmd, SCPI_ERR_PARAM, NULL, 0);
		return;
	}
	for (size_t i = 0; i < ARRAY_SIZE(opps); i++) {
		info.opp[i].hz = opps[i].hz;
		info.opp[i].mv = opps[i].uv / 1000;
	}
	answer(ch, cmd, SCPI_SUCCESS, &info, sizeof(info));
}

/* Request: domain, OPP index */
static void dvfs_set(struct channel *ch, uint32_t cmd)
{
	uint8_t domain = request_byte(ch, 0);
	uint8_t index = request_byte(ch, 1);
	uint32_t status = SCPI_SUCCESS;

	if (domain != 0U) {
		status = SCPI_ERR_PARAM;
	} else if (index >= ARRAY_SIZE(opps)) {
		status = SCPI_ERR_RANGE;
	} else if (index != opp_cur && opp_set(index) != 0) {
		status = SCPI_ERR_DEVICE;
	}
	answer(ch, cmd, status, NULL, 0);
}

static void dvfs_get(struct channel *ch, uint32_t cmd)
{
	uint8_t index = opp_cur;

	if (request_byte(ch, 0) != 0U) {
		answer(ch, cmd, SCPI_ERR_PARAM, NULL, 0);
		return;
	}
	answer(ch, cmd, SCPI_SUCCESS, &index, sizeof(index));
}

/*
 * Start from the OPP of the boot rate, its supply set; without one, from the fastest OPP below
 * it. The supply is at the regulator's initial voltage, high enough for the boot rate.
 */
static int dvfs_init(void)
{
	uint32_t rate;
	int ret;

	if (!device_is_ready(cpu_clk) || !device_is_ready(cpu_supply)) {
		return -ENODEV;
	}
	ret = clock_control_get_rate(cpu_clk, cpu_clk_id, &rate);
	if (ret != 0) {
		return ret;
	}

	opp_cur = 0;
	for (unsigned int i = 0; i < ARRAY_SIZE(opps); i++) {
		if (opps[i].hz <= rate) {
			opp_cur = i;
		}
	}
	if (opps[opp_cur].hz != rate) {
		ret = opp_clock(&opps[opp_cur]);
		if (ret != 0) {
			return ret;
		}
	}
	ret = opp_supply(&opps[opp_cur]);
	if (ret != 0) {
		return ret;
	}
	printk("scp: dvfs: %u Hz, %d uV\n", opps[opp_cur].hz, opps[opp_cur].uv);

	return 0;
}

static void request_handler(struct k_work *work)
{
	struct channel *ch = CONTAINER_OF(work, struct channel, work);
	uint32_t cmd = MSG_CMD(ch->word);
	uint16_t sensors = 0;

	switch (cmd) {
	case CMD_GET_DVFS_INFO:
		dvfs_info(ch, cmd);
		break;
	case CMD_SET_DVFS:
		dvfs_set(ch, cmd);
		break;
	case CMD_GET_DVFS:
		dvfs_get(ch, cmd);
		break;
	case CMD_SENSOR_CAPABILITIES:
		/* no temperature sensor yet: Linux registers no hwmon nor thermal zone */
		answer(ch, cmd, SCPI_SUCCESS, &sensors, sizeof(sensors));
		break;
	case CMD_CAPABILITIES:
		/* as Amlogic's BL30: Linux then takes the firmware for legacy pre-1.0 */
	default:
		answer(ch, cmd, SCPI_ERR_SUPPORT, NULL, 0);
		break;
	}
}

static void rx(const struct device *dev, mbox_channel_id_t id, void *user_data,
	       struct mbox_msg *msg)
{
	struct channel *ch = user_data;

	/* Linux waits for each answer before its next request on a channel */
	memcpy(&ch->word, msg->data, sizeof(ch->word));
	k_work_submit(&ch->work);
}

static int scpi_ns_init(void)
{
	int ret;

	for (size_t i = 0; i < ARRAY_SIZE(channels); i++) {
		if (!mbox_is_ready_dt(&channels[i].rx) || !mbox_is_ready_dt(&channels[i].tx)) {
			return -ENODEV;
		}
	}

	ret = dvfs_init();
	if (ret != 0) {
		printk("scp: dvfs: %d\n", ret);
		return ret;
	}

	for (size_t i = 0; i < ARRAY_SIZE(channels); i++) {
		k_work_init(&channels[i].work, request_handler);
		ret = mbox_register_callback_dt(&channels[i].rx, rx, &channels[i]);
		if (ret == 0) {
			ret = mbox_set_enabled_dt(&channels[i].rx, true);
		}
		if (ret) {
			printk("scp: scpi channel %u: %d\n", channels[i].rx.channel_id, ret);
			return ret;
		}
	}

	return 0;
}

SYS_INIT(scpi_ns_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
