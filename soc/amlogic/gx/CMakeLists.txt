# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(.)

# The image runs from the SCP SRAM: code and data share one RWX segment
zephyr_link_libraries($<TARGET_PROPERTY:linker,no_warn_rwx_segments>)

zephyr_sources_ifdef(CONFIG_SOC_GXBB soc_gxbb.c soc_info_gxbb.c)
zephyr_sources_ifdef(CONFIG_SOC_GXL soc_gxl.c soc_info_gxl.c)
zephyr_sources(../common/jtag_unsupported.c ../common/reboot_boot_cpu.c)

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_m/scripts/linker.ld CACHE INTERNAL "")

# The boot chain loads the raw zephyr.bin, at most 40 KiB: TF-A uploads 40 KiB of SCP firmware on
# GXL (bl30_image_info, 0xa000). On GXBB the SPL sends it, and Amlogic's BL30 keeps it below
# 0x1000a000, where it takes BL301.
set_property(GLOBAL APPEND PROPERTY extra_post_build_commands
  COMMAND ${CMAKE_COMMAND} -DIMAGE=${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin
          -DMAX_SIZE=40960 -P ${CMAKE_CURRENT_LIST_DIR}/../common/image_size.cmake
)
