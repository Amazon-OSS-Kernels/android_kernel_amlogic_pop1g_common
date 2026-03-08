// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2018 BayLibre, SAS
 * Author: Neil Armstrong <narmstrong@baylibre.com>
 */

#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/bitfield.h>
#include <linux/seq_file.h>
#include <linux/debugfs.h>
#include <linux/regmap.h>
#include <linux/amlogic/clk_measure.h>
#include <linux/module.h>
#include <linux/amlogic/scpi_protocol.h>
#include <linux/arm-smccc.h>

int get_ring_value(unsigned char *outbuf, int size)
{
	struct arm_smccc_res res, res1;
	void __iomem *tempptr;

	arm_smccc_smc(0x8200004d, 0, 0, 0, 0, 0, 0, 0, &res);
	arm_smccc_smc(0x82000021, 0, 0, 0, 0, 0, 0, 0, &res1);
	tempptr = ioremap_cache(res1.a0, 0x100);
	memcpy(outbuf, tempptr, res.a0);
	return 0;
}

int ring_measure(struct seq_file *s)
{
	unsigned char ringinfo[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
	unsigned long i;

	get_ring_value(ringinfo, 12);

	seq_puts(s, "osc ring efuse info:\n");

	for (i = 0; i < 10; i++)
		seq_printf(s, "0x%x ", ringinfo[i]);
	seq_printf(s, "0x%x ", ringinfo[11]);

	seq_puts(s, "\n");

	/*efuse to test value*/
	seq_puts(s, "idd_ee, idd_cpu_a53, a53_osc_ring, idd_cpu_a73, a73_osc_ring, idd_nn, nna_osc_ring, idd_gpu, gpu_osc_ring, vpu_osc_ring\n");
	seq_printf(s, "%d uA ", (ringinfo[1] * 400));
	seq_printf(s, "%d uA ", (ringinfo[2] * 400));
	seq_printf(s, "%d KHz ", (ringinfo[3] * 20));
	seq_printf(s, "%d uA ", (ringinfo[4] * 400));
	seq_printf(s, "%d KHz ", (ringinfo[5] * 20));
	seq_printf(s, "%d uA ", (ringinfo[6] * 400));
	seq_printf(s, "%d KHz ", (ringinfo[7] * 20));
	seq_printf(s, "%d uA ", (ringinfo[8] * 400));
	seq_printf(s, "%d KHz ", (ringinfo[9] * 20));
	seq_printf(s, "%d KHz ", (ringinfo[11] * 20));

	seq_puts(s, "\n");

	return 0;
}

static int ring_msr_show(struct seq_file *s, void *data)
{
	ring_measure(s);

	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ring_msr);

static int meson_ring_msr_probe(struct platform_device *pdev)
{
	struct dentry *root;

	root = debugfs_create_dir("meson-ring-msr", NULL);

	debugfs_create_file("measure_ring", 0444, root,
				NULL, &ring_msr_fops);

	return 0;
}

static const struct of_device_id meson_ring_msr_match_table[] = {
	{
		.compatible = "amlogic,meson-t7-ring-msr",
		.data = NULL,
	},

	{ /* sentinel */ }
};

static struct platform_driver meson_ring_msr_driver = {
	.probe	= meson_ring_msr_probe,
	.driver = {
		.name		= "meson_ring_msr",
		.of_match_table	= meson_ring_msr_match_table,
	},
};
builtin_platform_driver(meson_ring_msr_driver);

MODULE_LICENSE("GPL v2");
