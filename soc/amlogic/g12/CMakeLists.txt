# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(.)

# The image runs from the SCP SRAM: code and data share one RWX segment
zephyr_link_libraries($<TARGET_PROPERTY:linker,no_warn_rwx_segments>)

zephyr_sources(jtag.c reset.c soc_info.c)
zephyr_sources_ifdef(CONFIG_SOC_G12A soc_info_g12a.c)
zephyr_sources_ifdef(CONFIG_SOC_G12B soc_info_g12b.c)
zephyr_sources_ifdef(CONFIG_SOC_SM1 soc_info_g12a.c)

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_m/scripts/linker.ld CACHE INTERNAL "")

# scp.img: zephyr.bin in Amlogic's image header, the form the G12 boot chain loads
set_property(GLOBAL APPEND PROPERTY extra_post_build_commands
  COMMAND ${PYTHON_EXECUTABLE} -I ${ZEPHYR_AMLOGIC_SCP_MODULE_DIR}/scripts/scp_image.py
          ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin ${PROJECT_BINARY_DIR}/scp.img
)
set_property(GLOBAL APPEND PROPERTY extra_post_build_byproducts ${PROJECT_BINARY_DIR}/scp.img)
