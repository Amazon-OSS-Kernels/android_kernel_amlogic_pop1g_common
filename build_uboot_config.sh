################################################################################
#
#  build_kernel_config.sh
#
#  Copyright (c) 2022 Amazon.com, Inc. or its affiliates. All Rights Reserved.
#
################################################################################

UBOOT_SUBPATH="bootable/bootloader/uboot-amlogic/pop1g"
UBOOT_DEFCONFIG_NAME="gazelle"
export TARGET_PRODUCT_NAME_GAZELLE=y

# Expected image files are seperated with ":"
UBOOT_IMAGES="build/u-boot.bin.signed"


################################################################################
# NOTE: You must fill in the following with the path to a copy of an
#       gcc-linaro-aarch64-none-elf-4.8-2013.11_linux (aarch64-none-elf compiler) and
#       CodeSourcery g++ lite (arm-none-eabi compiler)
################################################################################
CROSS_COMPILER_PATH=""
CODESOURCERY_COMPILER_PATH=""
