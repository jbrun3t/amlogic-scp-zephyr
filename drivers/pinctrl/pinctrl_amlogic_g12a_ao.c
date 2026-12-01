/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Always-on pin mux of the Amlogic G12A, G12B and SM1: a 4-bit function select per pin in
 * AO_RTI_PINMUX_REG0 and REG1, which the GPIO driver also writes (function 0) for the pins it
 * configures. Both update a field with the same read-modify-write under irq_lock().
 */

#define DT_DRV_COMPAT amlogic_g12a_ao_pinctrl

#include <zephyr/drivers/pinctrl.h>
#include <zephyr/irq.h>
#include <zephyr/sys/sys_io.h>

static const mm_reg_t mux = DT_INST_REG_ADDR(0);

int pinctrl_configure_pins(const pinctrl_soc_pin_t *pins, uint8_t pin_cnt, uintptr_t reg)
{
	ARG_UNUSED(reg);

	for (uint8_t i = 0U; i < pin_cnt; i++) {
		mm_reg_t addr = mux + 4U * pins[i].reg;
		unsigned int shift = 4U * pins[i].slot;
		uint32_t func = (uint32_t)pins[i].func << shift;
		unsigned int key = irq_lock();

		sys_write32((sys_read32(addr) & ~(0xfU << shift)) | func, addr);
		irq_unlock(key);
	}

	return 0;
}
