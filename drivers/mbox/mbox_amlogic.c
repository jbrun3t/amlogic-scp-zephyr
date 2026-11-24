/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Amlogic Meson mailbox: channels of SET/STAT/CLR registers holding one 32-bit word. Writing SET
 * raises the word and the channel's interrupt on the other side, which reads STAT and clears the
 * bits it handled through CLR. Message payloads, if any, live in shared SRAM and are the protocol's
 * business. A receive channel's interrupt is enabled only while the channel is: a word that arrives
 * meanwhile stays in STAT until then.
 */

#define DT_DRV_COMPAT amlogic_meson_mbox

#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/irq.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/drivers/mbox.h>

#define AMLOGIC_MBOX_CH_SIZE	0xc
#define AMLOGIC_MBOX_SET(ch)	(AMLOGIC_MBOX_CH_SIZE * (ch))
#define AMLOGIC_MBOX_STAT(ch)	(AMLOGIC_MBOX_CH_SIZE * (ch) + 0x4)
#define AMLOGIC_MBOX_CLR(ch)	(AMLOGIC_MBOX_CH_SIZE * (ch) + 0x8)
/* Channels of an instance: as many as its reg holds */
#define AMLOGIC_MBOX_NUM_CHANNELS(n)	(DT_INST_REG_SIZE(n) / AMLOGIC_MBOX_CH_SIZE)
#define AMLOGIC_MBOX_MAX_CHANNELS	8
#define AMLOGIC_MBOX_MTU		sizeof(uint32_t)

struct amlogic_mbox_config {
	mm_reg_t base;
	uint8_t num_channels;
	void (*irq_config)(void);
	const uint8_t *rx_channels;
	const unsigned int *rx_irqs;
	size_t num_rx_channels;
	const uint8_t *tx_channels;
	size_t num_tx_channels;
};

struct amlogic_mbox_data {
	mbox_callback_t cb[AMLOGIC_MBOX_MAX_CHANNELS];
	void *user_data[AMLOGIC_MBOX_MAX_CHANNELS];
	uint8_t enabled;
};

static void amlogic_mbox_rx(const struct device *dev, mbox_channel_id_t ch)
{
	const struct amlogic_mbox_config *cfg = dev->config;
	struct amlogic_mbox_data *data = dev->data;
	uint32_t word = sys_read32(cfg->base + AMLOGIC_MBOX_STAT(ch));
	struct mbox_msg msg = { .data = &word, .size = sizeof(word) };

	if (word == 0) {
		return;
	}

	sys_write32(word, cfg->base + AMLOGIC_MBOX_CLR(ch));

	if (data->cb[ch] != NULL) {
		data->cb[ch](dev, ch, data->user_data[ch], &msg);
	}
}

/* Index of a receive channel in amlogic,rx-channels, or -EINVAL */
static int amlogic_mbox_rx_index(const struct amlogic_mbox_config *cfg, mbox_channel_id_t ch)
{
	for (size_t i = 0; i < cfg->num_rx_channels; i++) {
		if (cfg->rx_channels[i] == ch) {
			return i;
		}
	}

	return -EINVAL;
}

static int amlogic_mbox_send(const struct device *dev, mbox_channel_id_t ch,
			   const struct mbox_msg *msg)
{
	const struct amlogic_mbox_config *cfg = dev->config;
	uint32_t word;

	if (ch >= cfg->num_channels) {
		return -EINVAL;
	}

	if (msg == NULL || msg->size != sizeof(word)) {
		return -EMSGSIZE;
	}

	memcpy(&word, msg->data, sizeof(word));
	/* SET raises an interrupt only when at least one bit is set. */
	if (word == 0U) {
		return -EINVAL;
	}

	sys_write32(word, cfg->base + AMLOGIC_MBOX_SET(ch));

	return 0;
}

static int amlogic_mbox_register_callback(const struct device *dev, mbox_channel_id_t ch,
					mbox_callback_t cb, void *user_data)
{
	const struct amlogic_mbox_config *cfg = dev->config;
	struct amlogic_mbox_data *data = dev->data;
	unsigned int key;

	if (amlogic_mbox_rx_index(cfg, ch) < 0) {
		return -EINVAL;
	}

	key = irq_lock();
	data->cb[ch] = cb;
	data->user_data[ch] = user_data;
	irq_unlock(key);

	return 0;
}

static int amlogic_mbox_mtu_get(const struct device *dev)
{
	ARG_UNUSED(dev);

	return AMLOGIC_MBOX_MTU;
}

static uint32_t amlogic_mbox_max_channels_get(const struct device *dev)
{
	const struct amlogic_mbox_config *cfg = dev->config;

	return cfg->num_channels;
}

static int amlogic_mbox_set_enabled(const struct device *dev, mbox_channel_id_t ch, bool enable)
{
	const struct amlogic_mbox_config *cfg = dev->config;
	struct amlogic_mbox_data *data = dev->data;
	int i = amlogic_mbox_rx_index(cfg, ch);
	unsigned int key;
	int ret = 0;

	if (i < 0) {
		return i;
	}

	key = irq_lock();
	if (((data->enabled & BIT(ch)) != 0U) == enable) {
		ret = -EALREADY;
	} else if (enable) {
		data->enabled |= BIT(ch);
		irq_enable(cfg->rx_irqs[i]);
	} else {
		data->enabled &= ~BIT(ch);
		irq_disable(cfg->rx_irqs[i]);
	}
	irq_unlock(key);

	return ret;
}

static int amlogic_mbox_init(const struct device *dev)
{
	const struct amlogic_mbox_config *cfg = dev->config;

	/* a word left by an earlier user would read as our first message */
	for (size_t i = 0; i < cfg->num_tx_channels; i++) {
		sys_write32(UINT32_MAX, cfg->base + AMLOGIC_MBOX_CLR(cfg->tx_channels[i]));
	}

	cfg->irq_config();

	return 0;
}

static DEVICE_API(mbox, amlogic_mbox_api) = {
	.send = amlogic_mbox_send,
	.register_callback = amlogic_mbox_register_callback,
	.mtu_get = amlogic_mbox_mtu_get,
	.max_channels_get = amlogic_mbox_max_channels_get,
	.set_enabled = amlogic_mbox_set_enabled,
};

/* One interrupt per receive channel: interrupt i is channel amlogic,rx-channels[i]. */
#define AMLOGIC_MBOX_RX_CH(n, i) DT_INST_PROP_BY_IDX(n, amlogic_rx_channels, i)

#define AMLOGIC_MBOX_ISR(i, n)								\
	BUILD_ASSERT(AMLOGIC_MBOX_RX_CH(n, i) < AMLOGIC_MBOX_NUM_CHANNELS(n),		\
		     "invalid receive channel");					\
	static void amlogic_mbox_isr_##n##_##i(const void *arg)				\
	{										\
		amlogic_mbox_rx(DEVICE_DT_INST_GET(n), AMLOGIC_MBOX_RX_CH(n, i));	\
	}

#define AMLOGIC_MBOX_IRQ_CONNECT(i, n)							\
	IRQ_CONNECT(DT_INST_IRQN_BY_IDX(n, i), DT_INST_IRQ_BY_IDX(n, i, priority),	\
		    amlogic_mbox_isr_##n##_##i, NULL, 0);

#define AMLOGIC_MBOX_IRQN(i, n) DT_INST_IRQN_BY_IDX(n, i)

#define AMLOGIC_MBOX_TX_CHECK(node, prop, idx)						\
	BUILD_ASSERT(DT_PROP_BY_IDX(node, prop, idx) <					\
		     DT_REG_SIZE(node) / AMLOGIC_MBOX_CH_SIZE, "invalid transmit channel");

#define AMLOGIC_MBOX_INIT(n)								\
	BUILD_ASSERT(AMLOGIC_MBOX_NUM_CHANNELS(n) <= AMLOGIC_MBOX_MAX_CHANNELS,		\
		     "too many channels");						\
	BUILD_ASSERT(DT_INST_PROP_LEN(n, amlogic_rx_channels) == DT_NUM_IRQS(DT_DRV_INST(n)), \
		     "one interrupt per receive channel");				\
	LISTIFY(DT_NUM_IRQS(DT_DRV_INST(n)), AMLOGIC_MBOX_ISR, (), n)			\
	IF_ENABLED(DT_INST_NODE_HAS_PROP(n, amlogic_tx_channels),			\
		   (DT_INST_FOREACH_PROP_ELEM(n, amlogic_tx_channels,			\
					      AMLOGIC_MBOX_TX_CHECK)))			\
	static void amlogic_mbox_irq_config_##n(void)					\
	{										\
		LISTIFY(DT_NUM_IRQS(DT_DRV_INST(n)), AMLOGIC_MBOX_IRQ_CONNECT, (), n)	\
	}										\
	static const uint8_t amlogic_mbox_rx_##n[] = DT_INST_PROP(n, amlogic_rx_channels);	\
	static const unsigned int amlogic_mbox_irq_##n[] = {				\
		LISTIFY(DT_NUM_IRQS(DT_DRV_INST(n)), AMLOGIC_MBOX_IRQN, (,), n)		\
	};										\
	static const uint8_t amlogic_mbox_tx_##n[] = DT_INST_PROP_OR(n, amlogic_tx_channels, {}); \
	static const struct amlogic_mbox_config amlogic_mbox_config_##n = {		\
		.base = DT_INST_REG_ADDR(n),						\
		.num_channels = AMLOGIC_MBOX_NUM_CHANNELS(n),				\
		.irq_config = amlogic_mbox_irq_config_##n,				\
		.rx_channels = amlogic_mbox_rx_##n,					\
		.rx_irqs = amlogic_mbox_irq_##n,					\
		.num_rx_channels = ARRAY_SIZE(amlogic_mbox_rx_##n),			\
		.tx_channels = amlogic_mbox_tx_##n,					\
		.num_tx_channels = ARRAY_SIZE(amlogic_mbox_tx_##n),			\
	};										\
	static struct amlogic_mbox_data amlogic_mbox_data_##n;				\
	DEVICE_DT_INST_DEFINE(n, amlogic_mbox_init, NULL, &amlogic_mbox_data_##n,	\
			      &amlogic_mbox_config_##n, PRE_KERNEL_1,			\
			      CONFIG_MBOX_INIT_PRIORITY, &amlogic_mbox_api);

DT_INST_FOREACH_STATUS_OKAY(AMLOGIC_MBOX_INIT)
