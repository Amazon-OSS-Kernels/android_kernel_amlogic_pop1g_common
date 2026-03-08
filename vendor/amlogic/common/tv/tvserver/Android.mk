# Copyright (c) 2014 Amlogic, Inc. All rights reserved.
#
# This source code is subject to the terms and conditions defined in the
# file 'LICENSE' which is part of this source code package.
#
# Description: makefile
ifneq ($(filter raven abc123 abc123 abc123 gxl txlx galilei, $(TARGET_BOARD_PLATFORM)),)
include $(call all-subdir-makefiles)
endif
