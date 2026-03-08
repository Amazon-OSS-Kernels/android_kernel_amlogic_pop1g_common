ifneq ($(filter gazelle, $(TARGET_BOARD_PLATFORM)),)
LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

AML_UBOOT_SRC_PATH := $(LOCAL_PATH)
AML_UBOOT_OUT_PATH := $(abspath $(PRODUCT_OUT)/aml_uboot)

AML_BL2_SRC_DIR := $(LOCAL_PATH)/../../../../../vendor/amlogic/pop1g/spl

AML_BL33_COMPRESS_TOOL := $(LOCAL_PATH)/../fip/t7/aml_encrypt_t7

ifeq ($(TARGET_PRODUCT),gazelle)
AML_UBOOT_BOARD := gazelle
else
AML_UBOOT_BOARD := gazelle
endif

ifeq ($(BUILD_WITH_AVB),true)
AML_UBOOT_AVB_MODE := --avb2
endif

GEN_BL33 := $(AML_UBOOT_OUT_PATH)
LOCAL_MODULE := aml_uboot.pop1g
LOCAL_MODULE_TAGS := optional
LOCAL_ADDITIONAL_DEPENDENCIES := $(GEN_BL33)

.PHONY: $(GEN_BL33)
$(GEN_BL33): | $(ACP)
	@mkdir -p $(PRODUCT_OUT)/unsigned/ $(AML_UBOOT_OUT_PATH)

	/bin/bash bootable/bootloader/uboot-amlogic/pop1g/mk_amz gazelle --systemroot $(AML_UBOOT_AVB_MODE)

	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/build/u-boot.bin.signed $(PRODUCT_OUT)/u-boot.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/bl30-payload.bin $(PRODUCT_OUT)/unsigned/
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/build/u-boot.bin.usb.signed $(PRODUCT_OUT)/unsigned/u-boot.bin.usb
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/bl33-payload.bin $(PRODUCT_OUT)/unsigned/
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/dvinit-params.bin $(PRODUCT_OUT)/unsigned/
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/ddr-fip.bin $(PRODUCT_OUT)/unsigned/
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/bb1st.sto.bin.signed $(PRODUCT_OUT)/unsigned/bb1st.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/bb1st.usb.bin.signed $(PRODUCT_OUT)/unsigned/bb1st_usb.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/blob-bl2e.usb.bin.signed $(PRODUCT_OUT)/unsigned/blob-bl2e-usb.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/blob-bl2e.sto.bin.signed $(PRODUCT_OUT)/unsigned/blob-bl2e.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/blob-bl31.bin.signed $(PRODUCT_OUT)/unsigned/blob-bl31.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/blob-bl32.bin.signed $(PRODUCT_OUT)/unsigned/blob-bl32.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/blob-bl2x.bin.signed $(PRODUCT_OUT)/unsigned/blob-bl2x.bin
	$(ACP) bootable/bootloader/uboot-amlogic/pop1g/fip/_tmp/blob-bl40.bin.signed $(PRODUCT_OUT)/unsigned/blob-bl40.bin
	$(ACP) vendor/amazon/signed-images/gazelle/user/arb_version.txt $(PRODUCT_OUT)/unsigned/
	$(ACP) vendor/amazon/signed-images/gazelle/user/ta_version.txt $(PRODUCT_OUT)/unsigned/

	@echo "Built U-Boot successfully"

include $(BUILD_PHONY_PACKAGE)
endif
