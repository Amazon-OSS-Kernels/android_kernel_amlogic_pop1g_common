// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <config.h>
#include <common.h>
#include <asm/arch/io.h>
#include <command.h>
#include <malloc.h>
#include <amlogic/arbvers.h>

#ifdef CONFIG_CMD_ARBVERS

typedef struct __otp_shadow_ree{
    struct {
        uint64_t magic;
        uint16_t version;
        uint16_t flag;
        uint32_t sz;
    } header;

    uint64_t amlogic_chipid;
    uint64_t reserved1;
    uint64_t dvgk_cid;
    uint64_t dvuk_cid;
    uint64_t dgpk1_dgpk2_cid;

    uint32_t device_scs_segid;
    uint32_t device_vendor_segid;

    uint32_t device_scs_vers;
    uint32_t device_tee_vers;
    uint32_t device_ree_vers;
    uint32_t reserved2;

    uint8_t padding[432];
} otp_shadow_ree_t;

#define REE_SRAM_OTP_SHADOW_START  (RAMA_BASE + CORE_PARAM_RANGE_START + 0)
#define REE_SRAM_OTP_SHADOW_SIZE   (512)

/**
 * Global variables
 */
otp_shadow_ree_t *__ree_otp_shadow = (otp_shadow_ree_t *) REE_SRAM_OTP_SHADOW_START;

static int _scs_count_u32_bits(uint32_t v)
{
	int i, n;

	n = 0;
	for (i = 0; i < 32; i++) {
		n += (v & 1) ? 1 : 0;
		v = v >> 1;
	}

	return n;
}

int get_device_scs_vers(void)
{
	return _scs_count_u32_bits(__ree_otp_shadow->device_scs_vers);
}

int get_device_tee_vers(void)
{
	return _scs_count_u32_bits(__ree_otp_shadow->device_tee_vers);
}

int get_device_ree_vers(void)
{
	return _scs_count_u32_bits(__ree_otp_shadow->device_ree_vers);
}

static int get_arbvers(cmd_tbl_t *cmdtp, int flag, int argc, char *const argv[])
{
	char* string = argv[1];

	if (argc == 2) {
		if (strcmp(string, "device_scs_vers") == 0) {
			printf("[arbvers] device_scs_vers = 0x%x\n", get_device_scs_vers());
		} else if (strcmp(string, "device_tee_vers") == 0) {
			printf("[arbvers] device_tee_vers = 0x%x\n", get_device_tee_vers());
		} else if (strcmp(string, "device_ree_vers") == 0) {
			printf("[arbvers] device_ree_vers = 0x%x\n", get_device_ree_vers());
		} else {
			return CMD_RET_USAGE;
		}
	} else {
		return CMD_RET_USAGE;
	}
	return 0;
}

U_BOOT_CMD(arbvers, CONFIG_SYS_MAXARGS, 0, get_arbvers,
		"antirollback version show",
		"device_scs_vers - show mininal device_scs antirollback version\n"
		"arbvers device_tee_vers - show mininal device_tee antirollback version\n"
		"arbvers device_ree_vers - show mininal device_ree antirollback version\n"
);

#endif /* CONFIG_CMD_ARBVERS */
