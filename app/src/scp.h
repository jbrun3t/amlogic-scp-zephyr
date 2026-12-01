/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Services of the SCP firmware, independent of the protocol that requests them.
 */
#ifndef SCP_H_
#define SCP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/aml_ap_power.h>
#include <zephyr/drivers/aml_dmc.h>
#include <zephyr/toolchain.h>

#include <aml_jtag.h>
#include <aml_soc_info.h>
#include <soc.h>

/* The AP power controller, and its number of clusters */
#define SCP_AML_AP_POWER DEVICE_DT_GET(DT_NODELABEL(ap_power))
#define SCP_MAX_CLUSTERS DT_PROP_LEN(DT_NODELABEL(ap_power), amlogic_cluster_cpus)
/* The DRAM controller, absent on GXBB, which has no DRAM self-refresh */
#define SCP_HAS_AML_DMC DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(dmc))
#define SCP_AML_DMC DEVICE_DT_GET_OR_NULL(DT_NODELABEL(dmc))

/* The board's amlogic,scp-standby node */
#define STANDBY_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(amlogic_scp_standby)
/* The amlogic,scp-secure-scpi node, and the eFuse it names */
#define SECURE_SCPI_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(amlogic_scp_secure_scpi)
#define SCP_EFUSE DEVICE_DT_GET(DT_PHANDLE(SECURE_SCPI_NODE, amlogic_efuse))

/*
 * Wait for a board wake input or the virtual RTC alarm, and with console_key a key on the console:
 * only once Linux is gone, as its console driver owns the UART through system suspend.
 */
const char *scp_wait_wake(bool console_key);
/* Virtual RTC alarm, in seconds from now, as Linux's rtc-meson-vrtc writes it; 0 for none. */
uint32_t scp_wake_alarm(void);
/* Forget the alarm: it survives the watchdog reset. */
void scp_wake_alarm_clear(void);
/*
 * Power the last AP core and every cluster down, the DRAM in self-refresh, until a wake source
 * fires, then back up to resume.
 */
void scp_sys_suspend(unsigned int cluster, unsigned int cpu);

/* Stand by with the AP cores and board supplies off until a wake source fires, then reboot. */
FUNC_NORETURN void scp_sys_off(void);

/* Switch a cluster's supply (cpu-supplies, by cluster), if the board has one. */
void scp_board_cpu_supply(unsigned int cluster, bool on);
/* Switch the board supplies of the amlogic,scp-standby node off, then VDDEE to standby level. */
void scp_board_standby_enter(void);
/* Undo scp_board_standby_enter(): VDDEE to its initial voltage, then the supplies on in order. */
void scp_board_standby_leave(void);

/* Start serving protocol requests. */
int scpi_legacy_init(void);

#endif /* SCP_H_ */
