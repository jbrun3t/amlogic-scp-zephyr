# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_syscall_header(${ZEPHYR_AMLOGIC_SCP_MODULE_DIR}/include/zephyr/drivers/aml_dmc.h)

zephyr_library()
zephyr_library_sources_ifdef(CONFIG_AML_DMC_AMLOGIC_G12A aml_dmc_amlogic_g12a.c)
zephyr_library_sources_ifdef(CONFIG_AML_DMC_AMLOGIC_GXL aml_dmc_amlogic_gxl.c)
