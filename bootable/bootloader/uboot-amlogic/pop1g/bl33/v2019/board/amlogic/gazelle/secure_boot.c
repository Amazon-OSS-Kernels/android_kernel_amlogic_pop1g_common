/*
 * secure_boot.c
 *
 * Copyright 2011-2022 Amazon.com, Inc. or its affiliates. All Rights Reserved.
 */

#include <asm/io.h>
#include <common.h>
#include "amzn_secure_boot.h"
#if defined(UFBL_FEATURE_UNLOCK)
#include <amzn_unlock.h>
#include <u-boot/sha256.h>
#endif
#include <amlogic/aml_efuse.h>

#if defined(UFBL_FEATURE_ONETIME_UNLOCK)
#include "onetime_unlock_key.h"
#include <amzn_onetime_unlock.h>
#endif

#ifdef UFBL_FEATURE_SECURE_BOOT
#include <avbkey.h>
#include <avbkey_recovery.h>

uint8_t g_avb_key[AVB_PUBK_SZ] = {AVB_PUBK};
uint8_t g_avb_rel_key[AVB_PUBK_SZ] = {AVB_REL_PUBK};
uint8_t g_avb_recovery_key[AVB_RECOVERY_PUBK_SZ] = {AVB_RECOVERY_PUBK};
uint8_t g_avb_recovery_rel_key[AVB_RECOVERY_PUBK_SZ] = {AVB_RECOVERY_REL_PUBK};
#endif

#warning Override the UFBL amzn_target_sha256
void amzn_target_sha256(const void *data, size_t n, void *digest)
{
	/* Using a default hw implementation for sha256 */
	sha256_csum_wd(data, n,digest,0 );
}

const char *amzn_target_device_name(void)
{
	return "gazelle";
}

bool secure_boot_enabled(void)
{
	return IS_FEAT_BOOT_VERIFY();
}

int amzn_target_device_type(void)
{
	/* prod as usb boot disabled */
	if (IS_FEAT_DIS_BOOT_DFU_USB())
		return AMZN_PRODUCTION_DEVICE;
	else
		return AMZN_ENGINEERING_DEVICE;
}

#if defined(UFBL_FEATURE_UNLOCK)

#define CHIPID_UPPER (6)
#define CHIPID_LOWER (7)
#define CHIPID_BUF_SIZE (16)
#define HASH_BUF_SIZE (32)

int amzn_get_unlock_code(unsigned char *code, unsigned int *len)
{
	sha256_context ctx;
	uint8_t buff[CHIPID_BUF_SIZE] = {0};
	uint8_t hash[HASH_BUF_SIZE] = {0};

	if (!code || !len || *len < (16 + 1))
		return -1;

	if (get_chip_id(&buff[0], sizeof(buff)))
		return -1;
	/**
	* To sync with Amazon serial number from kernel's /proc/cpuinfo,
	* the unlock_code is low 64 bit of sha256(SoC Chipid 128bits).
	*/
	sha256_starts(&ctx);
	sha256_update(&ctx, &buff[0], sizeof(buff));
	sha256_finish(&ctx, &hash[0]);
	u32 *hashcode = (u32 *) &hash[0];
	snprintf(code, CHIPID_BUF_SIZE+1, "%08x%08x",be32_to_cpu(hashcode[CHIPID_UPPER]),
			be32_to_cpu(hashcode[CHIPID_LOWER]));

	*len = 16;
	return 0;
}

const unsigned char *amzn_get_unlock_key(unsigned int *key_len)
{
	static const unsigned char unlock_key[] = {
		0x30, 0x82, 0x01, 0x22, 0x30, 0x0d, 0x06, 0x09, 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01,
		0x01, 0x05, 0x00, 0x03, 0x82, 0x01, 0x0f, 0x00, 0x30, 0x82, 0x01, 0x0a, 0x02, 0x82, 0x01, 0x01,
		0x00, 0x9a, 0x5c, 0xa6, 0xb0, 0x0a, 0x82, 0x41, 0xe0, 0x35, 0xbc, 0xc9, 0xf9, 0xf5, 0x12, 0xc2,
		0x16, 0x87, 0x40, 0x24, 0x8e, 0x74, 0xbc, 0x63, 0x2d, 0x88, 0x1a, 0x39, 0x07, 0x8c, 0xcd, 0xb5,
		0xd2, 0x7a, 0x2c, 0xb1, 0x90, 0x44, 0x99, 0xa8, 0x58, 0xca, 0xd4, 0x4b, 0x41, 0xce, 0x65, 0x6b,
		0xb3, 0x6e, 0x10, 0x22, 0x49, 0x53, 0x58, 0x5a, 0xdb, 0xa0, 0xa2, 0x73, 0xf2, 0x69, 0x6b, 0x97,
		0x74, 0xbf, 0xf3, 0xdc, 0x95, 0x87, 0xc3, 0xa9, 0x79, 0x90, 0x85, 0x93, 0x14, 0x42, 0x27, 0xdf,
		0x12, 0x3c, 0xd2, 0xcf, 0xe7, 0x63, 0x2b, 0xee, 0x15, 0xf4, 0xc4, 0x8b, 0xb7, 0x7f, 0x84, 0x61,
		0x01, 0x53, 0xda, 0x4f, 0x2f, 0x09, 0x4e, 0xdb, 0x7f, 0x63, 0xac, 0xcb, 0x01, 0x9b, 0x3b, 0xf2,
		0x72, 0x31, 0xe3, 0x62, 0x8f, 0x2f, 0xe1, 0x2b, 0xc5, 0x44, 0xeb, 0xb2, 0x54, 0x7f, 0x4c, 0x93,
		0xff, 0x04, 0xe9, 0xdc, 0xa1, 0x3a, 0x57, 0xa0, 0xa1, 0xcc, 0xd8, 0x41, 0x71, 0x13, 0xe2, 0x77,
		0xff, 0x81, 0xc9, 0x8e, 0x73, 0x2b, 0x9d, 0xbe, 0x95, 0xa1, 0x32, 0xa8, 0xce, 0x5b, 0xac, 0x6a,
		0x2a, 0x61, 0x84, 0x92, 0x3b, 0x97, 0x7c, 0x0e, 0xaf, 0x27, 0x87, 0x5e, 0x01, 0x79, 0xbc, 0xe0,
		0x3d, 0x81, 0x8f, 0x2c, 0x17, 0x35, 0x61, 0x46, 0x61, 0xcc, 0xf5, 0x7a, 0x22, 0x88, 0x46, 0xaf,
		0x7d, 0x13, 0x9b, 0x63, 0xf3, 0xaf, 0x82, 0x65, 0xdf, 0x65, 0xef, 0xbe, 0x99, 0xeb, 0x39, 0x33,
		0x54, 0x7b, 0x6f, 0x40, 0xc8, 0x27, 0xf2, 0x18, 0xa8, 0xc8, 0x2c, 0x38, 0x25, 0x2f, 0x30, 0x6a,
		0xf3, 0x33, 0x8b, 0xf8, 0x33, 0xe2, 0xbe, 0xbe, 0x66, 0x29, 0xd3, 0x91, 0x43, 0x42, 0xba, 0x93,
		0x33, 0xc2, 0x43, 0x3c, 0xd7, 0x68, 0xbb, 0xc8, 0x35, 0xc5, 0xc3, 0x8c, 0x8f, 0x0a, 0x13, 0xab,
		0x53, 0x02, 0x03, 0x01, 0x00, 0x01
	};

	const int unlock_key_size = sizeof(unlock_key);
	if (!key_len)
		return NULL;

	*key_len = unlock_key_size;

	return unlock_key;
}

#if defined(UFBL_FEATURE_ONETIME_UNLOCK)
int amzn_get_one_tu_code(unsigned char *code, unsigned int *len)
{
	static unsigned char code_generated = 0;
	static unsigned char one_tu_code[ONETIME_UNLOCK_CODE_LEN + 1] = {0};

	if (!code || !len || *len < ONETIME_UNLOCK_CODE_LEN)
		return -1;

	if (!code_generated) {
/**
 * Different SoC/Product may have different scheme to add entropy into PRNG.
 * For raven, take unlock code plus get_timer (8 bytes) as entropy
 */
#define ENTROPY_LEN (UNLOCK_CODE_LEN + 8)
		static unsigned char entropy[ENTROPY_LEN] = {0};
		unsigned int unlock_code_len = UNLOCK_CODE_LEN;
		if (amzn_get_unlock_code(entropy, &unlock_code_len)) {
			return -1;
		}
		sprintf(&entropy[unlock_code_len], "%08x", get_timer(0));
/**
 * amzn_get_onetime_random_number will return a binary string which is not readable.
 * The binary string cannot be returned via fastboot so using base64 encode it.
 */
// compute how many random bytes do we need so that the converted size is the target length
#define RANDOM_BYTES_SIZE (ONETIME_UNLOCK_CODE_LEN + 3) / 4 * 3
		uint8_t random_bytes[RANDOM_BYTES_SIZE] = {0};
		unsigned int out_len = sizeof(one_tu_code);

		if (amzn_get_onetime_random_number(entropy, strlen(entropy),
						random_bytes, sizeof(random_bytes)))
			return -1;

		if (amzn_onetime_unlock_b64_encode(random_bytes, sizeof(random_bytes),
						one_tu_code, &out_len)) {
			return -1;
		}
		code_generated = 1;
	}
	memcpy(code, one_tu_code, ONETIME_UNLOCK_CODE_LEN);
	*len = ONETIME_UNLOCK_CODE_LEN;
	return 0;
}

int amzn_get_onetime_unlock_root_pubkey(const unsigned char **key, unsigned int *key_len)
{
	static const unsigned char onetime_unlock_key[] = ONETIME_UNLOCK_KEY;
	const int onetime_unlock_key_size = sizeof(onetime_unlock_key);

	if (!key || !key_len)
		return -1;

	*key_len = onetime_unlock_key_size;
	*key = onetime_unlock_key;
	return 0;
}
#endif //UFBL_FEATURE_ONETIME_UNLOCK
#endif //UFBL_FEATURE_UNLOCK
