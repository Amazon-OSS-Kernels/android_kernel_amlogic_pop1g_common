/*
 * amzn_mailbox_dsp.h  --  Hifi4 DSP mailbox Driver
 *
 * Copyright (C) 2021 Amazon.com, Inc.
 * Author: Boyang Li <boyali@amazon.com>
 *
 * This software is licensed under the terms of the GNU General Publi
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#ifndef __AMZN_MAILBOX_DSP_H__
#define __AMZN_MAILBOX_DSP_H__

#include <linux/interrupt.h>

typedef enum {
    ACE_AUD_IPC_DEV_HOST = 0,
    /** reserved */
    ACE_AUD_IPC_DEV_DSP0 = 256,
    ACE_AUD_IPC_DEV_DSP1,
} aceAudIPC_devType_t;

typedef struct {
    uint8_t msg[32];
} aceAudIPC_message_t;

typedef struct {
    void __iomem *addr;
	uint32_t size;
} aceAudIPC_buf_t;

typedef void (*aceAudIPC_intCallback_t)(
	aceAudIPC_devType_t src,
	aceAudIPC_message_t *msg,
	int data_size,
	void *data
);

struct amzn_mhu_chan {
	aceAudIPC_intCallback_t cb;
	void *cb_data;
};

/**
 * @brief Get Shared Memory Between DSP and Host
 * @return =0 OK or < 0 error code
 */
int32_t aceAudIPC_sharedMemGet(
	uint32_t align,         ///< [in] Base address align (cacheline align)
	uint32_t size,          ///< [in] Alloc Shared memory Size
	aceAudIPC_buf_t *buf       ///< [out] Shared memory
);

int32_t aceAudIPC_sentMessage(
	aceAudIPC_devType_t dst,
	aceAudIPC_message_t *msg
);

int32_t aceAudIPC_registerIntCallback(
	aceAudIPC_devType_t src,
	aceAudIPC_intCallback_t cb,
	void *data
);

irqreturn_t amzn_mbox_dsp_handler(aceAudIPC_devType_t src, void *p, u32 size);

#endif
