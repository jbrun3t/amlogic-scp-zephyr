# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

add_subdirectory(${CONFIG_SOC_SERIES})

zephyr_include_directories(common)
zephyr_sources(common/reset.c)
zephyr_sources(common/wdt.c)

# scp.img: zephyr.bin in Amlogic's image header, the form the G12 boot chain loads
set_property(GLOBAL APPEND PROPERTY extra_post_build_commands
  COMMAND ${PYTHON_EXECUTABLE} -I ${ZEPHYR_AMLOGIC_SCP_MODULE_DIR}/scripts/scp_image.py
          ${PROJECT_BINARY_DIR}/${CONFIG_KERNEL_BIN_NAME}.bin ${PROJECT_BINARY_DIR}/scp.img
          ${CONFIG_SOC_AMLOGIC_SCP_IMAGE_MAX_SIZE}
)
set_property(GLOBAL APPEND PROPERTY extra_post_build_byproducts ${PROJECT_BINARY_DIR}/scp.img)
