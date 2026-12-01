# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(.)

# The image runs from the SCP SRAM: code and data share one RWX segment
zephyr_link_libraries($<TARGET_PROPERTY:linker,no_warn_rwx_segments>)

zephyr_sources(soc.c soc_info.c ../common/jtag_unsupported.c ../common/reboot_boot_cpu.c)

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_m/scripts/linker.ld CACHE INTERNAL "")

# The boot chain loads the raw zephyr.bin, at most 40 KiB: TF-A uploads 40 KiB of SCP firmware
# (bl30_image_info, 0xa000), and Amlogic's AXG BL30 keeps its image below 0x1000a000, where BL301
# goes.
set_property(GLOBAL APPEND PROPERTY extra_post_build_commands
  COMMAND ${CMAKE_COMMAND} -DIMAGE=${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin
          -DMAX_SIZE=40960 -P ${CMAKE_CURRENT_LIST_DIR}/../common/image_size.cmake
)
