// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <common.h>
#include <command.h>
#include <environment.h>
#include <malloc.h>
#include <asm/byteorder.h>
#include <config.h>
#include <asm/arch/io.h>
#include <partition_table.h>
#include <libavb.h>
#include <emmc_partitions.h>
#include <amlogic/storage.h>
#include <asm/arch/bl31_apis.h>
#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)
#include <amlogic/anti-rollback.h>
#endif
#include <version.h>

#define AVB_USE_TESTKEY
#define MAX_DTB_SIZE (AML_DTB_IMG_MAX_SZ + 512)
#define DTB_PARTITION_SIZE 258048
#define AVB_NUM_SLOT (4)
#define MAX_AVBKEY_LEN (8 + 1024)

#define CONFIG_AVB2_KPUB_EMBEDDED

#ifdef CONFIG_AVB2_KPUB_VENDOR
extern const char avb2_kpub_vendor[];
extern const int avb2_kpub_vendor_len;
#endif /* CONFIG_AVB_KPUB_VENDOR */

extern const char avb2_kpub_default[];
extern const int avb2_kpub_default_len;

#ifdef UFBL_FEATURE_SECURE_BOOT
extern uint8_t g_avb_key[];
extern uint8_t g_avb_rel_key[];
extern uint8_t g_avb_recovery_rel_key[];
extern uint8_t g_avb_recovery_key[];
#endif

#if defined(UFBL_FEATURE_UNLOCK)
#include <amzn_unlock.h>
extern int amzn_device_unlock_status;
#endif

#ifndef CONFIG_AVB2_KPUB_FROM_FIP
#define CONFIG_AVB2_KPUB_FROM_FIP (0)
#endif

#if CONFIG_AVB2_KPUB_FROM_FIP
int compare_avbkey_with_fipkey(const uint8_t* public_key_data, size_t public_key_length);
#endif

AvbOps avb_ops_;

static AvbIOResult read_from_partition(AvbOps *ops, const char *partition, int64_t offset,
		size_t num_bytes, void *buffer, size_t *out_num_read)
{
	int rc = 0;
	uint64_t part_bytes = 0;
	AvbIOResult result = AVB_IO_RESULT_OK;

	if (ops->get_size_of_partition(ops, partition, &part_bytes) != AVB_IO_RESULT_OK) {
		result = AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
		goto out;
	}

	if (part_bytes < offset) {
		result = AVB_IO_RESULT_ERROR_RANGE_OUTSIDE_PARTITION;
		goto out;
	}

	*out_num_read = 0;
	if (!strcmp(partition, "dt_a") || !strcmp(partition, "dt_b") ||
			!strcmp(partition, "dt")) {
		char *dtb_buf = malloc(MAX_DTB_SIZE);

		if (!dtb_buf) {
			result = AVB_IO_RESULT_ERROR_OOM;
			goto out;
		}

		/* rc = store_dtb_rw(dtb_buf, MAX_DTB_SIZE, 2); */
		memset(dtb_buf, 0x00, MAX_DTB_SIZE);
		rc = store_rsv_read("dtb", MAX_DTB_SIZE, (void *)dtb_buf);
		if (rc) {
			printf("Failed to read dtb\n");
			free(dtb_buf);
			result = AVB_IO_RESULT_ERROR_IO;
			goto out;
		} else {
			*out_num_read = num_bytes > MAX_DTB_SIZE ? MAX_DTB_SIZE : num_bytes;
			memcpy(buffer, dtb_buf, *out_num_read);
			free(dtb_buf);
			result = AVB_IO_RESULT_OK;
			goto out;
		}
	} else {
		rc = store_read(partition, offset, num_bytes, buffer);
		if (rc) {
			printf("Failed to read %zdB from part[%s] at %lld\n",
					num_bytes, partition, offset);
			result = AVB_IO_RESULT_ERROR_IO;
			goto out;
		}
		*out_num_read = num_bytes;
	}

out:
	return result;
}

static AvbIOResult write_to_partition(AvbOps *ops, const char *partition,
		int64_t offset, size_t num_bytes, const void *buffer)
{
	int rc = 0;
	uint64_t part_bytes = 0;
	AvbIOResult result = AVB_IO_RESULT_OK;

	if (ops->get_size_of_partition(ops, partition, &part_bytes) != AVB_IO_RESULT_OK) {
		result = AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
		goto out;
	}
	if (part_bytes < offset) {
		result = AVB_IO_RESULT_ERROR_RANGE_OUTSIDE_PARTITION;
		goto out;
	}

	if (!strcmp(partition, "dt_a") || !strcmp(partition, "dt_b") ||
			!strcmp(partition, "dt")) {
		if (offset)
			return AVB_IO_RESULT_ERROR_IO;
		/* rc = store_dtb_rw((void *)buffer, num_bytes, 1); */
		rc = store_rsv_write("dtb", num_bytes, (void *)buffer);
		if (rc) {
			printf("Failed to write dtb\n");
			result = AVB_IO_RESULT_ERROR_IO;
			goto out;
		} else {
			result = AVB_IO_RESULT_OK;
			goto out;
		}
	} else {
		rc = store_write(partition, offset, num_bytes, (unsigned char *)buffer);
		if (rc) {
			printf("Failed to write %zdB from part[%s] at %lld\n",
					num_bytes, partition, offset);
			result = AVB_IO_RESULT_ERROR_IO;
			goto out;
		}
	}

out:
	return result;
}

static AvbIOResult get_unique_guid_for_partition(AvbOps *ops, const char *partition,
		char *guid_buf, size_t guid_buf_size)
{
	char *s1;
	int ret;
	char part_name[128];

	memset(guid_buf, 0, guid_buf_size);
	s1 = env_get("active_slot");
	if (!s1) {
		run_command("get_valid_slot;", 0);
		s1 = env_get("active_slot");
	}
	//printf("active_slot is %s\n", s1);
	if (!memcmp(partition, "system", strlen("system"))) {
		if (s1 && (strcmp(s1, "_a") == 0)) {
			ret = get_partition_num_by_name("system_a");
			sprintf(part_name, "/dev/mmcblk0p%d", (ret + 1));
			strncpy(guid_buf, part_name, guid_buf_size);
		} else if (s1 && (strcmp(s1, "_b") == 0)) {
			ret = get_partition_num_by_name("system_b");
			sprintf(part_name, "/dev/mmcblk0p%d", (ret + 1));
			strncpy(guid_buf, part_name, guid_buf_size);
		} else {
			ret = get_partition_num_by_name("system");
			sprintf(part_name, "/dev/mmcblk0p%d", (ret + 1));
			strncpy(guid_buf, part_name, guid_buf_size);
		}
	} else if (!memcmp(partition, "vbmeta", strlen("vbmeta"))) {
		strncpy(guid_buf, "/dev/block/vbmeta", guid_buf_size);
	}
	return AVB_IO_RESULT_OK;
}

static AvbIOResult get_size_of_partition(AvbOps *ops, const char *partition,
		uint64_t *out_size_num_bytes)
{
	int rc = 0;

	if (!strcmp(partition, "dt_a") || !strcmp(partition, "dt_b") ||
			!strcmp(partition, "dt")) {
		*out_size_num_bytes = DTB_PARTITION_SIZE;
	} else {
		rc = store_part_size(partition);
		if (rc == 1) {
			printf("Failed to get partition[%s] size\n", partition);
			return AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
		}
		*out_size_num_bytes = rc;
	}

	return AVB_IO_RESULT_OK;
}

/**
 * normally, we should read vendor avb public key from a virtual partition with the name avb_custom_key.
 * Flashing and erasing this partition only works in the UNLOCKED state. Setting the custom key is done like this:
 * $ avbtool extract_public_key --key key.pem --output pkmd.bin
 * $ fastboot flash avb_custom_key pkmd.bin
 *
 * Erasing the key is done by erasing the virtual partition:
 * $ fastboot erase avb_custom_key
 */
static AvbIOResult validate_vbmeta_public_key(AvbOps *ops, const uint8_t *public_key_data,
		size_t public_key_length, const uint8_t *public_key_metadata,
		size_t public_key_metadata_length, bool *out_is_trusted)
{
	*out_is_trusted = false;
	AvbIOResult ret = AVB_IO_RESULT_ERROR_IO;
	char *keybuf = NULL;
	char *partition = "misc";
	AvbKey_t key;
	int size = 0;
#if CONFIG_AVB2_KPUB_FROM_FIP
	int result = 0;
#endif

#if CONFIG_AVB2_KPUB_FROM_FIP
	printf("AVB2 verifying with fip key\n");
	result = compare_avbkey_with_fipkey(public_key_data, public_key_length);
	if (result == -2) {
		printf("AVB2 verified with fip key failed\n");
		*out_is_trusted = false;
		ret = AVB_IO_RESULT_OK;
		return ret;
	} else if (result == -1) {
		printf("AVB2 cannot find fip key\n");
	} else if (result == 0) {
		printf("AVB2 verified with fip key success\n");
		*out_is_trusted = true;
		ret = AVB_IO_RESULT_OK;
		return ret;
	}
#endif

	/*
	 * disable AVB custom key and test key
	 * if device secure boot enabled
	 */
	if (!IS_FEAT_BOOT_VERIFY()) {
		key.size = 0;
		keybuf = (char *)malloc(AVB_CUSTOM_KEY_LEN_MAX);
		if (keybuf) {
			memset(keybuf, 0, AVB_CUSTOM_KEY_LEN_MAX);
			size = store_part_size(partition);
			if (size != 1) {
				if (store_read((const char *)partition,
							size - AVB_CUSTOM_KEY_LEN_MAX,
							AVB_CUSTOM_KEY_LEN_MAX,
							(unsigned char *)keybuf) >= 0)  {
					memcpy(&key, keybuf, sizeof(AvbKey_t));
				}
			}
		}

		if (keybuf && (strncmp(keybuf, "AVBK", 4) == 0)) {
			printf("AVB2 verify with avb_custom_key\n");
			if (key.size == public_key_length &&
				!avb_safe_memcmp(public_key_data,
				keybuf + sizeof(AvbKey_t), public_key_length)) {
				*out_is_trusted = true;
				ret = AVB_IO_RESULT_OK;
			}
		} else {
#ifdef UFBL_FEATURE_SECURE_BOOT
			AvbRSAPublicKeyHeader *key_hdr = (AvbRSAPublicKeyHeader *)public_key_data;
			uint8_t *pubk = (uint8_t *)(public_key_data + sizeof(AvbRSAPublicKeyHeader));
			uint32_t pubk_sz = avb_htobe32(key_hdr->key_num_bits) / 8;

			printf("AVB2 verify with avbkey :%d\n", pubk_sz);
			if (avb_safe_memcmp((void *)g_avb_rel_key, (void *)pubk, pubk_sz) == 0) {
				*out_is_trusted = true;
				ret = AVB_IO_RESULT_OK;
			} else if (memcmp((void *)g_avb_key, (void *)pubk, pubk_sz) == 0) {
				if (is_locked_production_device()) {
					printf("dev key not allowed on locked production device!\n");
				} else {
					*out_is_trusted = true;
					ret = AVB_IO_RESULT_OK;
				}
			}
#else
			/**
			 * When the custom key is set and the device is in the LOCKED state
			 * it will boot images signed with both the built-in key as well as the custom key
			 */
			printf("AVB2 verify with default kpub:%d, vbmeta kpub:%ld\n",
					avb2_kpub_default_len, public_key_length);
			if (avb2_kpub_default_len == public_key_length &&
				!avb_safe_memcmp(public_key_data,
				avb2_kpub_default, public_key_length)) {
				*out_is_trusted = true;
				ret = AVB_IO_RESULT_OK;
			}
#endif
		}
	} else {
#ifdef UFBL_FEATURE_SECURE_BOOT
		AvbRSAPublicKeyHeader *key_hdr = (AvbRSAPublicKeyHeader *)public_key_data;
		uint8_t *pubk = (uint8_t *)(public_key_data + sizeof(AvbRSAPublicKeyHeader));
		uint32_t pubk_sz = avb_htobe32(key_hdr->key_num_bits) / 8;

		printf("AVB2 verify with avbkey :%d\n", pubk_sz);
		if (avb_safe_memcmp((void *)g_avb_rel_key, (void *)pubk, pubk_sz) == 0) {
			*out_is_trusted = true;
			ret = AVB_IO_RESULT_OK;
		} else if (memcmp((void *)g_avb_key, (void *)pubk, pubk_sz) == 0) {
			if (is_locked_production_device()) {
				printf("dev key not allowed on locked production device!\n");
			} else {
				*out_is_trusted = true;
				ret = AVB_IO_RESULT_OK;
			}
		}
#else
		/**
		 * When the custom key is set and the device is in the LOCKED state
		 * it will boot images signed with both the built-in key as well as the custom key
		 */
		printf("AVB2 verify with default kpub:%d, vbmeta kpub:%ld\n",
				avb2_kpub_default_len, public_key_length);
		if (avb2_kpub_default_len == public_key_length &&
			!avb_safe_memcmp(public_key_data,
			avb2_kpub_default, public_key_length)) {
			*out_is_trusted = true;
			ret = AVB_IO_RESULT_OK;
		}
#endif
	}

	if (keybuf)
		free(keybuf);
	if (ret != AVB_IO_RESULT_OK)
		printf("AVB2 key in bootloader does not match with the key in vbmeta\n");
	return ret;
}

static AvbIOResult validate_public_key_for_partition(
		AvbOps *ops,
		const char *partition,
		const uint8_t *public_key_data,
		size_t public_key_length,
		const uint8_t *public_key_metadata,
		size_t public_key_metadata_length,
		bool *out_is_trusted,
		uint32_t *out_rollback_index_location) {

	AvbRSAPublicKeyHeader *key_hdr;
	uint8_t *pubk;
	uint32_t i = 0, pubk_sz = 0;
	AvbIOResult ret = AVB_IO_RESULT_OK;

	if (ops == NULL || partition == NULL || out_is_trusted == NULL || public_key_data == NULL
			|| out_rollback_index_location == NULL) {
		return AVB_IO_RESULT_ERROR_IO;
	}

	/* We only support recovery partition for now. */
	if (0 != memcmp((void *)partition, (void *)"recovery", strlen("recovery"))) {
		return AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
	}

	/* We only support recovery partition for now and this value
	 * must be the same. recovery index_location is 1.
	 */
	*out_rollback_index_location = 1;

	key_hdr = (AvbRSAPublicKeyHeader *)public_key_data;
	pubk = (uint8_t *)(public_key_data + sizeof(AvbRSAPublicKeyHeader));
	pubk_sz = avb_htobe32(key_hdr->key_num_bits) / 8;

	*out_is_trusted = false;

#ifdef UFBL_FEATURE_SECURE_BOOT
	if (memcmp((void *)g_avb_recovery_rel_key, (void *)pubk, pubk_sz) == 0) {
		printf("prod recovery key is found.\n");
		*out_is_trusted = true;
	} else if (memcmp((void *)g_avb_recovery_key, (void *)pubk, pubk_sz) == 0) {
		printf("dev recovery key is found.\n");
		if (is_locked_production_device())
			printf("dev key not allowed on locked production device!\n");
		else
			*out_is_trusted = true;
	} else {
		printf("Recovery avb key is not found!!!\n");
	}
#endif
	return ret;
}


static AvbIOResult read_rollback_index(AvbOps *ops, size_t rollback_index_location,
		uint64_t *out_rollback_index)
{
#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)
	uint32_t version;

	if (is_locked_production_device() == 0) {
		*out_rollback_index = 0;
	} else if (get_avb_antirollback(rollback_index_location, &version)) {
		*out_rollback_index = version;
	} else {
		printf("failed to read rollback index: %zd\n", rollback_index_location);
		return AVB_IO_RESULT_ERROR_NO_SUCH_VALUE;
	}
#else
	*out_rollback_index = 0;
#endif
	return AVB_IO_RESULT_OK;
}

static AvbIOResult write_rollback_index(AvbOps* ops, size_t rollback_index_location,
		uint64_t rollback_index)
{
	AvbIOResult result = AVB_IO_RESULT_OK;
#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)
	uint32_t version = rollback_index;

	if (is_locked_production_device() == 0) {
		result = AVB_IO_RESULT_OK;
	} else if (set_avb_antirollback(rollback_index_location, version)) {
		result = AVB_IO_RESULT_OK;
	} else {
		printf("failed to set rollback index: %zd, version: %u\n",
			rollback_index_location, version);
		result = AVB_IO_RESULT_ERROR_NO_SUCH_VALUE;
	}
#endif
	return result;
}

bool is_recovery_mode(void) {
	char *upgrade_step = NULL;
	char *reboot_mode = NULL;

	reboot_mode = env_get("reboot_mode");
	upgrade_step = env_get("upgrade_step");
	if (reboot_mode && upgrade_step &&
	    ((!strncmp(reboot_mode, "recovery", strlen("recovery"))) || (!strcmp(reboot_mode, "update")) ||
	     (!strcmp(reboot_mode, "factory_reset")) || (!strcmp(upgrade_step, "3")))) {
		return true;
	}
	return false;
}

AvbIOResult update_antirollback_index(AvbSlotVerifyData* data)
{
#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)

#ifdef UFBL_FEATURE_SECURE_BOOT
	if (is_locked_production_device() == 0) {
		printf("it is not locked production device\n");
		return AVB_IO_RESULT_OK;
	}
#endif
	uint32_t i = 0;
	uint32_t version;
	if (is_recovery_mode()) {
		if (get_avb_antirollback(RECOVERY_ROLLBACK_LOCATION, &version) &&
				version < (uint32_t )data->rollback_indexes[0]) {
			if (!set_avb_antirollback(RECOVERY_ROLLBACK_LOCATION, (uint32_t)data->rollback_indexes[0])) {
				printf("recovery rollback(%d) = %u failed\n", RECOVERY_ROLLBACK_LOCATION, (uint32_t )data->rollback_indexes[0]);
				return AVB_IO_RESULT_ERROR_IO;
			}
		}
	} else {
		for (i = 0; i < AVB_MAX_NUMBER_OF_ROLLBACK_INDEX_LOCATIONS; i++) {
			if (i == RECOVERY_ROLLBACK_LOCATION)
				continue;
			if (get_avb_antirollback(i, &version) &&
					version < (uint32_t )data->rollback_indexes[i]) {
				if (!set_avb_antirollback(i, (uint32_t )data->rollback_indexes[i])) {
					printf("rollback(%d) = %u failed\n", i, (uint32_t )data->rollback_indexes[i]);
					return AVB_IO_RESULT_ERROR_IO;
				}
			}
		}
	}
#endif
	return AVB_IO_RESULT_OK;
}

static AvbIOResult read_is_device_unlocked(AvbOps* ops, bool* out_is_unlocked)
{
	AvbIOResult result = AVB_IO_RESULT_OK;
#if defined(UFBL_FEATURE_SECURE_BOOT) && defined(UFBL_FEATURE_UNLOCK)
	*out_is_unlocked = amzn_dm_verity_is_off(amzn_device_unlock_status);
	return result;
#else
#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)
	uint32_t lock_state;
	char *lock_s;

	if (get_avb_lock_state(&lock_state)) {
		*out_is_unlocked = !lock_state;
		lock_s = env_get("lock");
		if (*out_is_unlocked)
			lock_s[4] = '0';
		else
			lock_s[4] = '1';
		lock_s = env_get("lock");
		result = AVB_IO_RESULT_OK;
		goto out;
	} else {
		printf("failed to read device lock status from rpmb\n");
		result = AVB_IO_RESULT_ERROR_IO;
		goto out;
	}
#else
	char *lock_s;
	LockData_t info;

	lock_s = env_get("lock");
	if (!lock_s) {
		result = AVB_IO_RESULT_ERROR_IO;
		goto out;
	}

	memset(&info, 0, sizeof(struct LockData));

	info.version_major = (int)(lock_s[0] - '0');
	info.version_minor = (int)(lock_s[1] - '0');
	info.lock_state = (int)(lock_s[4] - '0');
	info.lock_critical_state = (int)(lock_s[5] - '0');
	info.lock_bootloader = (int)(lock_s[6] - '0');

	if (info.lock_state == 1)
		*out_is_unlocked = false;
	else
		*out_is_unlocked = true;
	result = AVB_IO_RESULT_OK;
#endif
out:
	return result;
#endif
}

static int avb_init(void)
{

	memset(&avb_ops_, 0, sizeof(AvbOps));
	avb_ops_.read_from_partition = read_from_partition;
	avb_ops_.get_preloaded_partition = NULL;
	avb_ops_.write_to_partition = write_to_partition;
	avb_ops_.validate_vbmeta_public_key = validate_vbmeta_public_key;
	avb_ops_.read_rollback_index = read_rollback_index;
	avb_ops_.write_rollback_index = write_rollback_index;
	avb_ops_.read_is_device_unlocked = read_is_device_unlocked;
	avb_ops_.get_unique_guid_for_partition = get_unique_guid_for_partition;
	avb_ops_.get_size_of_partition = get_size_of_partition;
	avb_ops_.read_persistent_value = NULL;
	avb_ops_.write_persistent_value = NULL;
	avb_ops_.validate_public_key_for_partition = validate_public_key_for_partition;

	//avb_ops_.user_data = NULL;

	return 0;
}

int is_device_unlocked(void)
{
	AvbIOResult ret;
	bool out_is_unlocked;

	ret = read_is_device_unlocked(&avb_ops_, &out_is_unlocked);
	if (ret == AVB_IO_RESULT_OK)
		return out_is_unlocked;
	else
		return 0;
}

int avb_verify(AvbSlotVerifyData** out_data)
{
#ifdef CONFIG_OF_LIBFDT_OVERLAY
	const char *requested_partitions_ab[AVB_NUM_SLOT + 1] = {"boot", "dtbo", NULL, NULL, NULL};
#else
	const char *requested_partitions_ab[AVB_NUM_SLOT + 1] = {"boot", NULL, NULL, NULL, NULL};
#endif
	const char *requested_partitions[AVB_NUM_SLOT + 1] = {"boot", NULL, NULL, NULL, NULL};
	const char *recovery_partitions[] = {"recovery", NULL};
	AvbSlotVerifyResult result = AVB_SLOT_VERIFY_RESULT_OK;
	char *s1 = NULL;
	char *ab_suffix = NULL;
	const char *vendor_boot = "vendor_boot";
	char *vendor_boot_status = NULL;
	const char **partition_select = requested_partitions;
	int i = 0;

	s1 = env_get("active_slot");
	if (!s1) {
		run_command("get_valid_slot;", 0);
		s1 = env_get("active_slot");
	}
	if (s1) {
		printf("active_slot is %s\n", s1);
		if (!strcmp(s1, "normal"))
			ab_suffix = "";
		else
			ab_suffix = env_get("active_slot");
	}

	if (!ab_suffix)
		ab_suffix = "";
	printf("ab_suffix is %s\n", ab_suffix);

	if (strcmp(ab_suffix, ""))
		partition_select = requested_partitions_ab;

	AvbSlotVerifyFlags flags = AVB_SLOT_VERIFY_FLAGS_NONE;
	char *upgradestep = NULL;

	avb_init();

	upgradestep = env_get("upgrade_step");
	vendor_boot_status = env_get("vendor_boot_mode");
	if (!strcmp(vendor_boot_status, "true")) {
		for (i = 0; i < AVB_NUM_SLOT; i++) {
			if (!partition_select[i]) {
				partition_select[i] = vendor_boot;
				break;
			}
		}
	}

	if (is_device_unlocked() || (upgradestep && (!strcmp(upgradestep, "3"))))
		flags |= AVB_SLOT_VERIFY_FLAGS_ALLOW_VERIFICATION_ERROR;

	if (is_recovery_mode()) {
		/* recovery mode, verify recovery image */
		flags |= AVB_SLOT_VERIFY_FLAGS_NO_VBMETA_PARTITION;
		result = avb_slot_verify(&avb_ops_, recovery_partitions, "",
			flags,
			AVB_HASHTREE_ERROR_MODE_EIO, out_data);
	} else {
		result = avb_slot_verify(&avb_ops_, partition_select, ab_suffix,
			flags,
			AVB_HASHTREE_ERROR_MODE_EIO, out_data);
	}

	if (flags & AVB_SLOT_VERIFY_FLAGS_ALLOW_VERIFICATION_ERROR)
		result = AVB_SLOT_VERIFY_RESULT_OK;

	return result;
}

#if 0 //remove since not used anywhere
int avb_verify_recovery(AvbSlotVerifyData** out_recovery_data)
{
	const char *requested_partitions[AVB_NUM_SLOT + 1] = {"recovery", NULL, NULL, NULL, NULL};
	AvbSlotVerifyResult result = AVB_SLOT_VERIFY_RESULT_OK;

	const char **partition_select = requested_partitions;

	AvbSlotVerifyFlags flags = AVB_SLOT_VERIFY_FLAGS_NO_VBMETA_PARTITION;

	avb_init();

	if (is_device_unlocked())
		flags |= AVB_SLOT_VERIFY_FLAGS_ALLOW_VERIFICATION_ERROR;

	result = avb_slot_verify(&avb_ops_, partition_select, "",
			flags, 0, out_recovery_data);

	return result;
}
#endif

static int do_avb_verify(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	AvbSlotVerifyResult result = AVB_SLOT_VERIFY_RESULT_OK;
	AvbSlotVerifyData *out_data = NULL;
	uint32_t i = 0;

	result = (AvbSlotVerifyResult)avb_verify(&out_data);

	printf("result: %d\n", result);
	if (result == AVB_SLOT_VERIFY_RESULT_OK && out_data) {
#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)
		uint32_t version;
		uint32_t lock_state;
#endif

		printf("ab_suffix: %s\n", out_data->ab_suffix);
		printf("vbmeta: name: %s, size: %zd, result: %d\n",
				out_data->vbmeta_images->partition_name,
				out_data->vbmeta_images->vbmeta_size,
				out_data->vbmeta_images->verify_result);
		printf("num of vbmeta: %zd\n", out_data->num_vbmeta_images);
		printf("loaded name: %s, size: %zd, preload: %d\n",
				out_data->loaded_partitions->partition_name,
				out_data->loaded_partitions->data_size,
				out_data->loaded_partitions->preloaded);
		printf("num of loaded: %zd\n", out_data->num_loaded_partitions);
		printf("cmdline: %s\n", out_data->cmdline);
		for (i = 0; i < AVB_MAX_NUMBER_OF_ROLLBACK_INDEX_LOCATIONS; i++)
			printf("rollback(%d) = %llu\n", i, out_data->rollback_indexes[i]);

#if defined(CONFIG_AML_ANTIROLLBACK) || defined(CONFIG_AML_AVB2_ANTIROLLBACK)
		for (i = 0; i < AVB_MAX_NUMBER_OF_ROLLBACK_INDEX_LOCATIONS; i++)
			if (get_avb_antirollback(i, &version))
				printf("rpmb rollback(%d) = %u\n", i, version);
		if (get_avb_lock_state(&lock_state))
			printf("rpmb lock state: %u\n", lock_state);
#endif

		avb_slot_verify_data_free(out_data);
	}

	return result;
}

static cmd_tbl_t cmd_avb_sub[] = {
	U_BOOT_CMD_MKENT(verify, 4, 0, do_avb_verify, "", ""),
};

static int do_avb_ops(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	cmd_tbl_t *c;
	int ret = 0;

	/* Strip off leading 'bmp' command argument */
	argc--;
	argv++;

	c = find_cmd_tbl(argv[0], &cmd_avb_sub[0], ARRAY_SIZE(cmd_avb_sub));

	if (c) {
		ret = c->cmd(cmdtp, flag, argc, argv);
	} else {
		cmd_usage(cmdtp);
		ret = 1;
	}

	return ret;
}


U_BOOT_CMD(
		avb, 2, 0, do_avb_ops,
		"avb",
		"\nThis command will trigger related avb operations\n"
		);
