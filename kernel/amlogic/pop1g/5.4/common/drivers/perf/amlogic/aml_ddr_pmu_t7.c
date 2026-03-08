// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <linux/err.h>
#include <linux/types.h>
#include <linux/printk.h>
#include <asm-generic/io.h>

#include <linux/amlogic/cpu_version.h>
#include <soc/amlogic/aml_ddr_pmu.h>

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

static const u32 dmc_version_supported_list[] = {0x01000009};

static unsigned long t7_get_dmc_freq_quick(struct dmc_hw_info *info)
{
	unsigned int val;
	unsigned int n, m, od1;
	unsigned int od_div = 0xfff;
	unsigned long freq = 0;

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
	freq = DEFAULT_XTAL_FREQ / 1000;	/* avoid overflow */
	if (n)
		freq = ((((freq * m) / n) >> od1) / od_div) * 1000;

	return freq;
}

static void dmc_t7_set_timer(struct dmc_hw_info *info)
{
	unsigned long clock_count = info->timer_value;

	pr_debug("ddr clock is %lu\n", clock_count);

	/* set timer trigger clock_cnt 1s*/
	writel(clock_count, info->ddr_reg + DMC_MON_TIMER);
}

static void dmc_t7_counter_enable(struct dmc_hw_info *info)
{
	//enable bit
	writel((0x01 << 31), info->ddr_reg + DMC_MON_CTRL0);
}

static void dmc_t7_config_fiter(struct dmc_hw_info *info,
		int port, int channel)
{
	unsigned int val;
	unsigned long off;
	void *io;

	io  = info->ddr_reg;
	off = DMC_MON0_CTRL + channel * 16;

	if (port < 0) {
		/* clear all port mask */
		writel(0, io + off);
	} else {
		val  =  (1 << 31) | (0x03 << 29) | (0x7 << 24);
		val |= port;
		writel(val, io + off);	/* DMC_MON*_CTRL */
	}
}

static void dmc_t7_counter_disable(struct dmc_hw_info *info)
{
	unsigned int val;
	int i;

	val = readl(info->ddr_reg + DMC_MON_CTRL0);
	writel(val, info->ddr_reg + DMC_MON_CTRL0);

	for (i = 0; i < info->chann_nr; i++)
		dmc_t7_config_fiter(info, -1, i);
}

static void dmc_t7_get_counters(struct dmc_hw_info *info,
				struct ddr_grant_info *dg)
{
	unsigned int i, off;
	void *io = info->ddr_reg;

	/* get total bytes by each channel, each cycle 16 bytes */
	dg->all_grant = readl(io + DMC_MON_ALL_BW);

	for (i = 0; i < info->chann_nr; i++) {
		off = i * 16 + DMC_MON0_BW;
		dg->channel_grant[i] = readl(io + off);
	}
}

static int dmc_t7_irq_handler(struct dmc_hw_info *info,
				struct ddr_grant_info *dg)
{
	unsigned int val;
	void *io;
	int ret = -1;

	io  = info->ddr_reg;
	val = readl(io + DMC_MON_CTRL0);
	if (val & DMC_QOS_IRQ) {
		dmc_t7_get_counters(info, dg);
		/* clear irq flags */
		writel(val, io + DMC_MON_CTRL0);
		ret = 0;
	}

	return ret;
}

static int dmc_t7_irq_identify(struct dmc_hw_info *info)
{
	/* check if ddr bandwidth enable the irq
	 * ddr bandwidth set dmc with high freq
	 */
	if (info->timer_value != readl(info->ddr_reg + DMC_MON_TIMER))
		return 0;

	return 1;
}

static struct dmc_pmu_hw_ops t7_ops = {
	.enable		= dmc_t7_counter_enable,
	.disable	= dmc_t7_counter_disable,
	.irq_handler	= dmc_t7_irq_handler,
	.irq_identify	= dmc_t7_irq_identify,
	.get_counters	= dmc_t7_get_counters,
	.config_port	= dmc_t7_config_fiter,
};

/* the event list which t7 supports */
static const int event_support[] = {
	CYCLE_COUNTER_ID,
	ALL_CHAN_COUNTER_ID,
	CHAN1_COUNTER_ID,
	CHAN2_COUNTER_ID,
	CHAN3_COUNTER_ID,
	CHAN4_COUNTER_ID,
	CHAN5_COUNTER_ID,
	CHAN6_COUNTER_ID,
	CHAN7_COUNTER_ID,
	CHAN8_COUNTER_ID,
};

static void t7_dmc_range_config(struct dmc_hw_info *info, int channel,
				unsigned long start, unsigned long end)
{
	unsigned int off = 0;
	void *io;

	start >>= 12;
	end   >>= 12;

	io  = info->ddr_reg;

	off = DMC_MON0_STA + channel * 16;

	writel(start, io + off);	/* DMC_MON*_STA */
	writel(end, io + off + 4);	/* DMC_MON*_EDA */
}

struct dmc_pmu_hw_ops *dmc_t7_pmu_init(struct dmc_hw_info *info)
{
	unsigned int i;
	unsigned int version = readl(info->ddr_reg + DMC_VERSION);

	pr_info("readl(info->ddr_reg + DMC_VERSION) %x\n", version);

	for (i = 0; i < ARRAY_SIZE(dmc_version_supported_list); i++)
		if (dmc_version_supported_list[i] == version) {
			pr_info("find the supported dmc %x\n", version);
			break;
		}

	if (i == ARRAY_SIZE(dmc_version_supported_list))
		return ERR_PTR(-ENODEV);

	info->chann_nr = 8;

	for (i = 0; i < ARRAY_SIZE(event_support); i++)
		info->event_flag[event_support[i]] = EVENT_SUPPORT;

	info->timer_value = t7_get_dmc_freq_quick(info) / 10; //100ms

	for (i = 0; i < info->chann_nr; i++)
		t7_dmc_range_config(info, i, 0, 0x3ffffffffULL);

	dmc_t7_set_timer(info);

	dmc_t7_counter_disable(info);

	strcpy(info->name, "t7_ddr_pmu");

	return &t7_ops;
}
