ifneq ($(filter raven gxl txlx galilei, $(TARGET_BOARD_PLATFORM)),)
include $(call all-subdir-makefiles)
endif
