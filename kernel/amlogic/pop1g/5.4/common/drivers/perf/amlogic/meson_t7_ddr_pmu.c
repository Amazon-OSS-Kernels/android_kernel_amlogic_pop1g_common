// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2021 Amlogic, Inc. All rights reserved.
 */

#include <linux/err.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/perf_event.h>
#include <linux/platform_device.h>
#include <linux/printk.h>
#include <linux/types.h>
#include <linux/version.h>

#include <soc/amlogic/meson_ddr_pmu.h>

#define DEFAULT_XTAL_FREQ	24000000UL
#define DMC_QOS_IRQ			BIT(30)

#define DMC_MON_CTRL0			((0x0010 << 2))
#define DMC_MON_TIMER			((0x0011 << 2))
#define DMC_MON_ALL_IDLE_CNT		((0x0012 << 2))
#define DMC_MON_ALL_BW			((0x0013 << 2))
#define DMC_MON_ALL16_BW		((0x0014 << 2))

#define DMC_MON0_STA			((0x0020 << 2))
#define DMC_MON0_EDA			((0x0021 << 2))
#define DMC_MON0_CTRL			((0x0022 << 2))
#define DMC_MON0_BW			((0x0023 << 2))

#define DMC_MON1_STA			((0x0024 << 2))
#define DMC_MON1_EDA			((0x0025 << 2))
#define DMC_MON1_CTRL			((0x0026 << 2))
#define DMC_MON1_BW			((0x0027 << 2))

#define DMC_MON2_STA			((0x0028 << 2))
#define DMC_MON2_EDA			((0x0029 << 2))
#define DMC_MON2_CTRL			((0x002a << 2))
#define DMC_MON2_BW			((0x002b << 2))

#define DMC_MON3_STA			((0x002c << 2))
#define DMC_MON3_EDA			((0x002d << 2))
#define DMC_MON3_CTRL			((0x002e << 2))
#define DMC_MON3_BW			((0x002f << 2))

#define DMC_MON4_STA			((0x0030 << 2))
#define DMC_MON4_EDA			((0x0031 << 2))
#define DMC_MON4_CTRL			((0x0032 << 2))
#define DMC_MON4_BW			((0x0033 << 2))

#define DMC_MON5_STA			((0x0034 << 2))
#define DMC_MON5_EDA			((0x0035 << 2))
#define DMC_MON5_CTRL			((0x0036 << 2))
#define DMC_MON5_BW			((0x0037 << 2))

#define DMC_MON6_STA			((0x0038 << 2))
#define DMC_MON6_EDA			((0x0039 << 2))
#define DMC_MON6_CTRL			((0x003a << 2))
#define DMC_MON6_BW			((0x003b << 2))

#define DMC_MON7_STA			((0x003c << 2))
#define DMC_MON7_EDA			((0x003d << 2))
#define DMC_MON7_CTRL			((0x003e << 2))
#define DMC_MON7_BW			((0x003f << 2))

#define DMC_VERSION			(0x4f  << 2)

PMU_FORMAT_ATTR(event, "config:0-7");
PMU_FORMAT_ATTR(arm_a53, "config1:1");
PMU_FORMAT_ATTR(arm_a73, "config1:2");
PMU_FORMAT_ATTR(mali0, "config1:3");
PMU_FORMAT_ATTR(mali1, "config1:4");
PMU_FORMAT_ATTR(cci, "config1:5");
PMU_FORMAT_ATTR(nna0, "config1:8");
PMU_FORMAT_ATTR(nna1, "config1:9");
PMU_FORMAT_ATTR(nna2, "config1:10");
PMU_FORMAT_ATTR(nna3, "config1:11");
PMU_FORMAT_ATTR(hdmi_rx, "config1:16");
PMU_FORMAT_ATTR(usb2_a, "config1:17");
PMU_FORMAT_ATTR(usb3_a, "config1:18");
PMU_FORMAT_ATTR(pcie, "config1:19");
PMU_FORMAT_ATTR(spicc0, "config1:24");
PMU_FORMAT_ATTR(spicc1, "config1:25");
PMU_FORMAT_ATTR(sd_emmc_a, "config1:26");
PMU_FORMAT_ATTR(sd_emmc_b, "config1:27");
PMU_FORMAT_ATTR(sd_emmc_c, "config1:28");
PMU_FORMAT_ATTR(spicc2, "config1:29");
PMU_FORMAT_ATTR(ethernet, "config1:34");
PMU_FORMAT_ATTR(afifo, "config1:35");
PMU_FORMAT_ATTR(audma, "config1:36");
PMU_FORMAT_ATTR(spicc3, "config1:37");
PMU_FORMAT_ATTR(spicc4, "config1:38");
PMU_FORMAT_ATTR(spicc5, "config1:39");

PMU_FORMAT_ATTR(ge2d, "config1:48");
PMU_FORMAT_ATTR(gdc, "config1:49");
PMU_FORMAT_ATTR(dewarp, "config1:50");
PMU_FORMAT_ATTR(vdec, "config1:51");
PMU_FORMAT_ATTR(hevc_front, "config1:52");
PMU_FORMAT_ATTR(hevc_back, "config1:53");
PMU_FORMAT_ATTR(hcodec, "config1:54");
PMU_FORMAT_ATTR(wave521, "config1:55");

PMU_FORMAT_ATTR(demux, "config1:63");
PMU_FORMAT_ATTR(isp0, "config2:0");
PMU_FORMAT_ATTR(isp1, "config2:1");
PMU_FORMAT_ATTR(isp2, "config2:2");
PMU_FORMAT_ATTR(isp3, "config2:3");
PMU_FORMAT_ATTR(dspa, "config2:4");
PMU_FORMAT_ATTR(dspb, "config2:5");
PMU_FORMAT_ATTR(ao_cpu, "config2:6");
PMU_FORMAT_ATTR(jtag, "config2:7");
PMU_FORMAT_ATTR(audio, "config2:8");
PMU_FORMAT_ATTR(dma, "config2:9");

PMU_FORMAT_ATTR(vpu0, "config2:16");
PMU_FORMAT_ATTR(vpu1, "config2:17");
PMU_FORMAT_ATTR(vpu2, "config2:18");

static struct attribute *t7_pmu_format_attrs[] = {
	&format_attr_event.attr,
	&format_attr_arm_a53.attr,
	&format_attr_arm_a73.attr,
	&format_attr_mali0.attr,
	&format_attr_mali1.attr,
	&format_attr_cci.attr,
	&format_attr_nna0.attr,
	&format_attr_nna1.attr,
	&format_attr_nna2.attr,
	&format_attr_nna3.attr,
	&format_attr_hdmi_rx.attr,
	&format_attr_usb2_a.attr,
	&format_attr_usb3_a.attr,
	&format_attr_pcie.attr,
	&format_attr_spicc0.attr,
	&format_attr_spicc1.attr,
	&format_attr_sd_emmc_a.attr,
	&format_attr_sd_emmc_b.attr,
	&format_attr_sd_emmc_c.attr,
	&format_attr_spicc2.attr,
	&format_attr_ethernet.attr,
	&format_attr_afifo.attr,
	&format_attr_audma.attr,
	&format_attr_spicc3.attr,
	&format_attr_spicc4.attr,
	&format_attr_spicc5.attr,

	&format_attr_ge2d.attr,
	&format_attr_gdc.attr,
	&format_attr_dewarp.attr,
	&format_attr_vdec.attr,
	&format_attr_hevc_front.attr,
	&format_attr_hevc_back.attr,
	&format_attr_hcodec.attr,
	&format_attr_wave521.attr,

	&format_attr_demux.attr,
	&format_attr_isp0.attr,
	&format_attr_isp1.attr,
	&format_attr_isp2.attr,
	&format_attr_isp3.attr,
	&format_attr_dspa.attr,
	&format_attr_dspb.attr,
	&format_attr_ao_cpu.attr,
	&format_attr_jtag.attr,
	&format_attr_audio.attr,
	&format_attr_dma.attr,

	&format_attr_vpu0.attr,
	&format_attr_vpu1.attr,
	&format_attr_vpu2.attr,
	NULL,
};

#ifdef DEBUG
static void t7_dump_reg(struct dmc_info *info)
{
	int s = 0, i, d = 0;
	unsigned int r, off;
	void *io;
	static char buf[1024];

	io = info->ddr_reg[0];

	s += sprintf(buf + s, "\nDMC%d:\n", d);

	r  = readl(io + DMC_MON_CTRL0);
	s += sprintf(buf + s, "DMC_MON_CTRL0:        %08x\n", r);
	r  = readl(io + DMC_MON_TIMER);
	s += sprintf(buf + s, "DMC_MON_TIMER:        %08x\n", r);
	r  = readl(io + DMC_MON_ALL_IDLE_CNT);
	s += sprintf(buf + s, "DMC_MON_ALL_IDLE_CNT: %08x\n", r);
	r  = readl(io + DMC_MON_ALL_BW);
	s += sprintf(buf + s, "DMC_MON_ALL_BW:       %08x\n", r);
	r  = readl(io + DMC_MON_ALL16_BW);
	s += sprintf(buf + s, "DMC_MON_ALL16_BW:     %08x\n", r);

	for (i = 0; i < 8; i++) {
		off = i * 16 + DMC_MON0_STA;
		r  = readl(io + off);
		s += sprintf(buf + s, "DMC_MON%d_STA:         %08x\n", i, r);
		r  = readl(io + off + 4);
		s += sprintf(buf + s, "DMC_MON%d_EDA:         %08x\n", i, r);
		r  = readl(io + off + 8);
		s += sprintf(buf + s, "DMC_MON%d_CTRL:        %08x\n", i, r);
		r  = readl(io + off + 12);
		s += sprintf(buf + s, "DMC_MON%d_BW:          %08x\n", i, r);
	}

	pr_info("%s\n", buf);
}
#endif

static unsigned long dmc_t7_get_freq_quick(struct dmc_info *info)
{
	unsigned int val;
	unsigned int n, m, od1;
	unsigned int od_div = 0xfff;
	unsigned long freq = DEFAULT_XTAL_FREQ;

	val = readl(info->pll_reg);
	val = val & 0xfffff;
	switch ((val >> 16) & 7) {
	case 0:
		od_div = 2;
		break;

	case 1:
		od_div = 3;
		break;

	case 2:
		od_div = 4;
		break;

	case 3:
		od_div = 6;
		break;

	case 4:
		od_div = 8;
		break;

	default:
		break;
	}

	m = val & 0x1ff;
	n = ((val >> 10) & 0x1f);
	od1 = (((val >> 19) & 0x1)) == 1 ? 2 : 1;
	if (n) {
		freq = DEFAULT_XTAL_FREQ / 1000;	/* avoid overflow */
		freq = ((((freq * m) / n) >> od1) / od_div) * 1000;
	}

	return freq;
}

static void dmc_t7_range_config(struct dmc_info *info, int channel,
				unsigned long start, unsigned long end)
{
	unsigned int off = 0;
	void *io;
	int i;

	start >>= 12;
	end   >>= 12;

	for (i = 0; i < info->hw_info->dmc_nr; i++) {
		io  = info->ddr_reg[i];

		off = DMC_MON0_STA + channel * 16;

		writel(start, io + off);	/* DMC_MON*_STA */
		writel(end, io + off + 4);	/* DMC_MON*_EDA */
	}
}

static void dmc_t7_counter_enable(struct dmc_info *info)
{
	int i;
	unsigned long clock_count = dmc_t7_get_freq_quick(info) / 10;

	if (!info->range_config_flag) {
		unsigned int j, off;

		for (i = 0; i < info->hw_info->chann_nr; i++)
			dmc_t7_range_config(info, i, 0, 0x3ffffffffUL);

		info->range_config_flag = 1;

		for (i = 0; i < info->hw_info->dmc_nr; i++) {
			void *io = info->ddr_reg[i];

			info->counter_regs[0] = io + DMC_MON_ALL_BW;

			for (j = 0; j < info->hw_info->chann_nr; j++) {
				off = j * 16 + DMC_MON0_BW;
				info->counter_regs[1 + j] = io + off;
			}
		}
	}

	for (i = 0; i < info->hw_info->dmc_nr; i++) {
		writel(clock_count, info->ddr_reg[i] + DMC_MON_TIMER);
		writel((0x01 << 31), info->ddr_reg[i] + DMC_MON_CTRL0);
	}
#ifdef DEBUG
	t7_dump_reg(info);
#endif
}

static void dmc_t7_config_filter(struct dmc_info *info, int port, int channel)
{
	unsigned int val;
	unsigned long off;
	void *io;
	int i;

	for (i = 0; i < info->hw_info->dmc_nr; i++) {
		io  = info->ddr_reg[i];
		off = DMC_MON0_CTRL + channel * 16;

		if (port < 0) {
			/* clear all port mask */
			writel(0, io + off);
		} else {
			val = readl(io + off);
			if ((val & 0xff) == 0)
				val |= port;
			else if ((val & 0xff00) == 0)
				val |= (port << 8);
			else
				val |= (port << 16);

			val |=  (1 << 31) | (0x03 << 29) | (0x7 << 24);
			writel(val, io + off);	/* DMC_MON*_CTRL */
		}
	}
}

static void dmc_t7_counter_disable(struct dmc_info *info)
{
	unsigned int val;
	int i;

	for (i = 0; i < info->hw_info->dmc_nr; i++) {
		val = readl(info->ddr_reg[i] + DMC_MON_CTRL0);
		writel(val, info->ddr_reg[i] + DMC_MON_CTRL0);
	}

	for (i = 0; i < info->hw_info->chann_nr; i++)
		dmc_t7_config_filter(info, -1, i);
}

static void dmc_t7_get_counters(struct dmc_info *info, struct dmc_counter *dg)
{
	unsigned int i, j;

	for (i = 0; i < info->hw_info->dmc_nr; i++) {
		dg->v[0] = readl(info->counter_regs[0]);

		for (j = 0; j < info->hw_info->chann_nr; j++)
			dg->v[1 + j] = readl(info->counter_regs[1 + j]);
	}
}

static u32 dmc_t7_get_counter(struct dmc_info *info, int idx)
{
	return readl(info->counter_regs[idx]);
}

static int dmc_t7_irq_handler(struct dmc_info *info, struct dmc_counter *dg)
{
	unsigned int val;
	void *io;
	int ret = -1;

	io  = info->ddr_reg[0];
	val = readl(io + DMC_MON_CTRL0);
	if (val & DMC_QOS_IRQ) {
		dmc_t7_get_counters(info, dg);
		/* clear irq flags */
		writel(val, io + DMC_MON_CTRL0);
		ret = 0;
	}

	return ret;
}

static const struct dmc_hw_info t7_dmc_info = {
	.enable		= dmc_t7_counter_enable,
	.disable	= dmc_t7_counter_disable,
	.irq_handler	= dmc_t7_irq_handler,
	.get_counter	= dmc_t7_get_counter,
	.set_axi_filter	= dmc_t7_config_filter,

	.dmc_nr = 1,
	.chann_nr = 8,
	.capability = {~0ULL, ~0ULL},
	.fmt_attr = t7_pmu_format_attrs,
};

static int t7_ddr_pmu_probe(struct platform_device *pdev)
{
	return meson_ddr_pmu_create(pdev);
}

static int t7_ddr_pmu_remove(struct platform_device *pdev)
{
	meson_ddr_pmu_remove(pdev);

	return 0;
}

static const struct of_device_id meson_ddr_pmu_dt_match[] = {
	{
		.compatible = "amlogic,t7-ddr-pmu",
		.data = &t7_dmc_info,
	},
	{}
};

static struct platform_driver t7_ddr_pmu_driver = {
	.probe = t7_ddr_pmu_probe,
	.remove = t7_ddr_pmu_remove,

	.driver = {
		.name = "meson-t7-ddr-pmu",
		.of_match_table = meson_ddr_pmu_dt_match,
	},
};

module_platform_driver(t7_ddr_pmu_driver);
MODULE_AUTHOR("Jiucheng Xu");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Amlogic T7 series SoC DDR PMU");
