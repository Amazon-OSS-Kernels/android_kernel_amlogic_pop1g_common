LOCAL_PATH:= $(call my-dir)
include $(CLEAR_VARS)

include $(CLEAR_VARS)

LOCAL_SRC_FILES := \
    InstabootSupport.cpp

LOCAL_C_INCLUDES += system/core/fs_mgr/include \
        external/fw_env \
        system/extras/ext4_utils \
        system/vold \
        vendor/amlogic/common/frameworks/services/systemcontrol \
        vendor/amlogic/common/frameworks/tv/include
	
ifneq ($(filter raven, $(TARGET_BOARD_PLATFORM)),)
LOCAL_C_INCLUDES += vendor/amlogic/s922x/common/frameworks/services/systemcontrol \
        vendor/amlogic/s922x/common/frameworks/tv/include

else
ifneq ($(filter abc123, $(TARGET_BOARD_PLATFORM)),)
LOCAL_C_INCLUDES += vendor/amlogic/a311d/common/frameworks/services/systemcontrol \
        vendor/amlogic/a311d/common/frameworks/tv/include

else
ifneq ($(filter abc123, $(TARGET_BOARD_PLATFORM)),)
LOCAL_C_INCLUDES += vendor/amlogic/a311d/common/frameworks/services/systemcontrol \
        vendor/amlogic/pop1/common/frameworks/tv/include
else
ifneq ($(filter abc123 abc123, $(TARGET_BOARD_PLATFORM)),)
LOCAL_C_INCLUDES += vendor/amlogic/t962e2/common/frameworks/services/systemcontrol \
        vendor/amlogic/t962e2/common/frameworks/tv/include
endif
endif
endif
endif

LOCAL_MODULE := libinstaboot_support

LOCAL_SHARED_LIBRARIES := \
        libcutils \
        libdl \
        libutils \
        liblog \
        libbinder \
        libsystemcontrolservice \
        libc \
        libtvplay

ifeq ($(shell test $(PLATFORM_SDK_VERSION) -ge 26 && echo OK),OK)
LOCAL_PROPRIETARY_MODULE := true
endif

include $(BUILD_SHARED_LIBRARY)
