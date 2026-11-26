# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_amend()
zephyr_library_sources_ifdef(CONFIG_OTP_AMLOGIC otp_amlogic.c)
zephyr_library_sources_ifdef(CONFIG_OTP_AMLOGIC_G12A otp_amlogic_g12a.c)
zephyr_library_sources_ifdef(CONFIG_OTP_AMLOGIC_GXL otp_amlogic_gxl.c)
