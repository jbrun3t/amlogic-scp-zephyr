# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

# Fail the build when IMAGE is larger than MAX_SIZE bytes.
file(SIZE ${IMAGE} size)
if(size GREATER MAX_SIZE)
  message(FATAL_ERROR "${IMAGE}: ${size} bytes, above the ${MAX_SIZE} the boot chain loads")
endif()
