ifneq ($(filter raven abc123 abc123 gxl txlx galilei, $(TARGET_BOARD_PLATFORM)),)
LOCAL_PATH := $(call my-dir)
include $(call first-makefiles-under,$(LOCAL_PATH))
endif
