#ifndef __TEE_AML_H
#define __TEE_AML_H

u32 tee_save_hash_info(u32 unlock_status, u8 *dm_verity_salt,
		u8 *system_hash, u8 *vendor_hash);

#endif /* __TEE_AML_H */
