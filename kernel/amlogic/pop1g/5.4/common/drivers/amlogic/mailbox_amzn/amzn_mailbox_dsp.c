/*
 * amzn_mailbox_dsp.c  --  Hifi4 DSP mailbox Driver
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

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/export.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/types.h>
#include <linux/mailbox_client.h>
#include "linux/amzn_mailbox_dsp.h"
#include "linux/amlogic/scpi_protocol.h"
#include "hifi4dsp_dsp.h"

#define DRIVER_NAME		"amzn_hifi4_mailbox_dsp"

struct amzn_mhu_chan *mhu_chan = NULL;

/**
 * @brief Get Shared Memory Between DSP and Host
 * @return =0 OK or < 0 error code
 */
int32_t aceAudIPC_sharedMemGet(
	uint32_t align,           ///< [in] Base address align (cacheline align)
	uint32_t size,            ///< [in] Alloc Shared memory Size
	aceAudIPC_buf_t *buf      ///< [out] Shared memory
)
{
	struct hifi4dsp_addr *paddr = hifi4dsp_get_share_memory();

	if (paddr->smem == NULL) {
		pr_err("hifi4dsp_get_share_memory failed\n");
		return -1;
	}
	pr_info("sharemem virt:0x%lx->size:0x%lx\n",
			(unsigned long)paddr->smem,
			(unsigned long)paddr->smem_size);
	if (paddr->smem_size < size) {
		pr_err("share memory size is not enough.\n");
		return -1;
	}
	if (0 != ((uintptr_t)paddr->smem & (align-1))) {
		pr_err("share memory not aligned with: %d.\n", align);
		return -1;
	}
	buf->addr = paddr->smem;
	buf->size = paddr->smem_size;

	return 0;
}
EXPORT_SYMBOL(aceAudIPC_sharedMemGet);

/**
 * @brief Send one message from Host to DSP0/1
 * @return =0 OK or < 0 error code
 */
int32_t aceAudIPC_sentMessage(
    aceAudIPC_devType_t dst,    ///< [in] Message Target DSP0/1
    aceAudIPC_message_t *msg    ///< [in] Message to src
)
{
	int channel = (dst == ACE_AUD_IPC_DEV_DSP0) ? SCPI_DSPA : SCPI_DSPB;

	if (!msg)
		return -EINVAL;


	scpi_send_dsp_cmd(msg->msg, sizeof(msg->msg), channel,
		      SCPI_CMD_AMZ, 0, NULL, 0);

	return 0;
}
EXPORT_SYMBOL(aceAudIPC_sentMessage);

irqreturn_t amzn_mbox_dsp_handler(aceAudIPC_devType_t src, void *p, u32 size)
{
	if (mhu_chan->cb != NULL)
		mhu_chan->cb(src, p, size, mhu_chan->cb_data);

	return IRQ_HANDLED;
}
EXPORT_SYMBOL(amzn_mbox_dsp_handler);

/**
 * @brief Register Interrupt callback from DSP0/1
 * @return =0 OK or < 0 error code
 */

int32_t aceAudIPC_registerIntCallback(
    aceAudIPC_devType_t src,    ///< [in] Interrupt source DSP0/1
    aceAudIPC_intCallback_t cb, ///< [in] Callback function
    void* data                  ///< [in] User's data
)
{
	mhu_chan->cb = cb;
	mhu_chan->cb_data = data;

	return 0;
}
EXPORT_SYMBOL(aceAudIPC_registerIntCallback);

static int amzn_mb_dsp_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	pr_info("amzn dsp mailbox probe start\n");

	mhu_chan = devm_kzalloc(dev,
				sizeof(struct amzn_mhu_chan),
				GFP_KERNEL);
	mhu_chan->cb = NULL;

	pr_info("amzn dsp mailbox probe done\n");

	return 0;
}

static int amzn_mb_remove(struct platform_device *pdev)
{
	platform_set_drvdata(pdev, NULL);
	return 0;
}

static const struct of_device_id mhu_of_match[] = {
	{ .compatible = "amazon,amzn_hifi4_mailbox_dsp" },
	{},
};

static struct platform_driver amzn_mb_driver = {
	.probe = amzn_mb_dsp_probe,
	.remove = amzn_mb_remove,
	.driver = {
		.owner = THIS_MODULE,
		.name = DRIVER_NAME,
		.of_match_table = mhu_of_match,
	},
};

static int __init amzn_mb_init(void)
{
	return platform_driver_register(&amzn_mb_driver);
}
core_initcall(amzn_mb_init);

static void __exit amzn_mb_exit(void)
{
	platform_driver_unregister(&amzn_mb_driver);
}
module_exit(amzn_mb_exit);

MODULE_DESCRIPTION("Amazon hifi4 DSP mailbox driver");
MODULE_LICENSE("GPL v2");
