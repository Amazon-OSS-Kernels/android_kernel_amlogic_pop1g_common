// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <common.h>
#include "pstore_log.h"

struct uboot_log *ulog;

static struct uboot_log *init_uboot_log_buffer(unsigned char *buffer, unsigned int size)
{
	struct uboot_log *r = (struct uboot_log *)buffer;

	if (!r || size < sizeof(struct uboot_log))
		return NULL;
//	if (r->header.cookie == ULOG_COOKIE)
//		return r;
	memset(buffer, 0, size);
	r->header.cookie = ULOG_COOKIE;
	r->header.max_size = size - sizeof(struct uboot_log);
	r->header.size_written = 0;
	r->header.idx = 0;
	return r;
}

void init_uboot_log(void)
{
	ulog = init_uboot_log_buffer((unsigned char *)UBOOT_LOG_BUF_ADDR, UBOOT_LOG_BUF_SIZE);
}

static int write_uboot_log_buffer(struct uboot_log *r, unsigned char *buffer, unsigned int size)
{
	unsigned int count, wlen;

	if (!r || r->header.cookie != ULOG_COOKIE)
		return 0;
	count = 0;
	wlen = size;
	while (wlen--) {
		r->data[r->header.size_written++] = buffer[count++];
		r->header.size_written %= r->header.max_size;
	}
	return count;
}

int write_uboot_log(unsigned char *buffer, unsigned int size)
{
	return write_uboot_log_buffer(ulog, buffer, size);
}

static int read_uboot_log_buffer(struct uboot_log *r, unsigned char *buffer, unsigned int size)
{
	if (!r || r->header.cookie != ULOG_COOKIE)
		return 0;

	return 0;
}

int read_uboot_log(unsigned char *buffer, unsigned int size)
{
	return read_uboot_log_buffer(ulog, buffer, size);
}

static void reset_uboot_log_buffer(struct uboot_log *r)
{
	if (!r || r->header.cookie != ULOG_COOKIE)
		return;
	r->header.size_written = 0;
	r->header.idx = 0;
}

void reset_uboot_log(void)
{
	reset_uboot_log_buffer(ulog);
}

