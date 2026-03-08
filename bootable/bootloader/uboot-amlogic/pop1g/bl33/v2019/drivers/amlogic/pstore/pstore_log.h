/* SPDX-License-Identifier: (GPL-2.0+ OR MIT) */
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#ifndef __PSTORE_LOG_H__
#define __PSTORE_LOG_H__

#define ULOG_COOKIE    0x474f4c55 /* "ULOG" in ASCII */
struct uboot_log {
	struct uboot_log_header {
		unsigned int cookie;
		unsigned int max_size;
		unsigned int size_written;
		unsigned int idx;
	} header;
	char data[0];
};

#define  UBOOT_LOG_BUF_ADDR  CONFIG_UBOOT_LOG_ADDR
#define  UBOOT_LOG_BUF_SIZE  CONFIG_UBOOT_LOG_SIZE

#define  UBOOT_LOG_COOKIE_OFFSET        0
#define  UBOOT_LOG_MAX_SIZE_OFFSET      4
#define  UBOOT_LOG_SIZE_WRITTEN_OFFSET  8
#define  UBOOT_LOG_DATA_OFFSET  16

#define  UBOOT_LOG_COOKIE_ADDR  (UBOOT_LOG_BUF_ADDR + UBOOT_LOG_COOKIE_OFFSET)
#define  UBOOT_LOG_MAX_SIZE_ADDR  (UBOOT_LOG_BUF_ADDR + UBOOT_LOG_MAX_SIZE_OFFSET)
#define  UBOOT_LOG_SIZE_WRITTEN_ADDR   (UBOOT_LOG_BUF_ADDR + UBOOT_LOG_SIZE_WRITTEN_OFFSET)
#define  UBOOT_LOG_DATA_ADDR    (UBOOT_LOG_BUF_ADDR + UBOOT_LOG_DATA_OFFSET)

extern struct uboot_log *ulog;

#endif
