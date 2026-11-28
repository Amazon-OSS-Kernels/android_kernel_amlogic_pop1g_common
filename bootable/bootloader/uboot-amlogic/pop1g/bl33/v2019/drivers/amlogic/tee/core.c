// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <common.h>
#include <tee.h>
#include <linux/arm-smccc.h>
#include <amlogic/tee_aml.h>

#include "../../tee/optee/optee_smc.h"


#define PTA_HASH_INFO_UUID { 0x620585ed, 0xfe0d, 0x450c, \
	{ 0x87, 0x0f, 0x18, 0xcc, 0xc1, 0x0a, 0xe1, 0x7f } }
#define HASH_INFO_CMD_SAVE              0

#define TEE_PARAM_NUM                  (4)
u32 tee_save_hash_info(u32 unlock_status, u8 *dm_verity_salt,
		u8 *system_hash, u8 *vendor_hash)
{
	u32 ret;
	struct udevice *dev = NULL;
	struct tee_open_session_arg open_arg = { 0 };
	struct tee_invoke_arg invoke_arg = { 0 };
	struct tee_param param[TEE_PARAM_NUM] = { 0 };
	const struct tee_optee_ta_uuid uuid = PTA_HASH_INFO_UUID;
	u32 hash_size = 32;

	dev = tee_find_device(NULL, NULL, NULL, NULL);
	if (!dev) {
		printf("tee_find_device() failed");
		return -ENODEV;
	}

	memset(&open_arg, 0, sizeof(open_arg));
	tee_optee_ta_uuid_to_octets(open_arg.uuid, &uuid);
	ret = tee_open_session(dev, &open_arg, 0, NULL);
	if (ret) {
		printf("tee_open_session() failed, ret = 0x%x\n", ret);
		return ret;
	}
	if (open_arg.ret) {
		printf("tee_open_session() failed, ret = 0x%x, ret_origin=0x%x\n",
				open_arg.ret, open_arg.ret_origin);
		return open_arg.ret;
	}

	memset(param, 0, sizeof(param));
	param[0].attr = TEE_PARAM_ATTR_TYPE_VALUE_INPUT;
	param[0].u.value.a = unlock_status;

	param[1].attr = TEE_PARAM_ATTR_TYPE_MEMREF_INPUT;
	param[1].u.memref.size = hash_size;
	ret = tee_shm_alloc(dev, hash_size, 0, &param[1].u.memref.shm);
	if (ret) {
		printf("tee shm alloc for system hash failed, ret: 0x%x\n", ret);
		goto exit;
	}
	memcpy(param[1].u.memref.shm->addr, dm_verity_salt, hash_size);

	param[2].attr = TEE_PARAM_ATTR_TYPE_MEMREF_INPUT;
	param[2].u.memref.size = hash_size;
	ret = tee_shm_alloc(dev, hash_size, 0, &param[2].u.memref.shm);
	if (ret) {
		printf("tee shm alloc for system hash failed, ret: 0x%x\n", ret);
		goto exit;
	}
	memcpy(param[2].u.memref.shm->addr, system_hash, hash_size);

	param[3].attr = TEE_PARAM_ATTR_TYPE_MEMREF_INPUT;
	param[3].u.memref.size = hash_size;
	ret = tee_shm_alloc(dev, hash_size, 0, &param[3].u.memref.shm);
	if (ret) {
		printf("tee shm alloc for vendor hash failed, ret: 0x%x\n", ret);
		goto exit;
	}
	memcpy(param[3].u.memref.shm->addr, vendor_hash, hash_size);

	memset(&invoke_arg, 0, sizeof(invoke_arg));
	invoke_arg.session = open_arg.session;
	invoke_arg.func = HASH_INFO_CMD_SAVE;

	ret = tee_invoke_func(dev, &invoke_arg, ARRAY_SIZE(param), param);
	if (ret) {
		printf("tee_invoke_func() failed, ret 0x%x\n", ret);
		goto exit;
	}

	if (invoke_arg.ret) {
		printf("tee_invoke_func() failed, ret 0x%x, origin 0x%x\n",
				invoke_arg.ret, invoke_arg.ret_origin);
		ret = invoke_arg.ret;
		goto exit;
	}

exit:
	if (param[1].u.memref.shm)
		tee_shm_free(param[1].u.memref.shm);

	if (param[2].u.memref.shm)
		tee_shm_free(param[2].u.memref.shm);

	if (param[3].u.memref.shm)
		tee_shm_free(param[3].u.memref.shm);

	tee_close_session(dev, open_arg.session);

	return ret;

}

