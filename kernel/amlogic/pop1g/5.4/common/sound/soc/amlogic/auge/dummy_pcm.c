// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <linux/kernel.h>
#include <linux/dma-mapping.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/workqueue.h>
#include <linux/timer.h>
#include <linux/pinctrl/consumer.h>

#include <sound/soc.h>
#include <uapi/sound/asound.h>
#include "dummy_pcm.h"

#define SND_DUMMY_DRIVER	"snd_dummy"

/* defaults */
#define MAX_BUFFER_SIZE		(512 * 1024)
#define MIN_PERIOD_SIZE		64
#define MAX_PERIOD_SIZE		MAX_BUFFER_SIZE
#define USE_FORMATS		(SNDRV_PCM_FMTBIT_S16 | \
				SNDRV_PCM_FMTBIT_S24 | \
				SNDRV_PCM_FMTBIT_S24_3LE |\
				SNDRV_PCM_FMTBIT_S32)
#define USE_RATE		(SNDRV_PCM_RATE_CONTINUOUS | \
				SNDRV_PCM_RATE_8000_192000)
#define USE_RATE_MIN		8000
#define USE_RATE_MAX		192000
#define USE_CHANNELS_MIN	1
#define USE_CHANNELS_MAX	16
#define USE_PERIODS_MIN		1
#define USE_PERIODS_MAX		1024

static struct snd_pcm_hardware aml_dummy_hardware = {
	.info			=
					SNDRV_PCM_INFO_MMAP |
					SNDRV_PCM_INFO_MMAP_VALID |
					SNDRV_PCM_INFO_INTERLEAVED |
					SNDRV_PCM_INFO_PAUSE |
					SNDRV_PCM_INFO_RESUME,

	.formats		=	SNDRV_PCM_FMTBIT_S16 |
					SNDRV_PCM_FMTBIT_S24 |
					SNDRV_PCM_FMTBIT_S24_3LE |
					SNDRV_PCM_FMTBIT_S32,

	.rate_min			=	USE_RATE_MIN,
	.rate_max			=	USE_RATE_MAX,

	.channels_min		=	USE_CHANNELS_MIN,
	.channels_max		=	USE_CHANNELS_MAX,

	.buffer_bytes_max	=	MAX_BUFFER_SIZE,
	.period_bytes_max	=	256 * 1024,
	.period_bytes_min	=	32,
	.periods_min		=	2,
	.periods_max		=	1024,
	.fifo_size		=	0,
};

struct dummy_timer_ops {
	int (*create)(struct snd_pcm_substream *ss);
	void (*free)(struct snd_pcm_substream *ss);
	int (*prepare)(struct snd_pcm_substream *ss);
	int (*start)(struct snd_pcm_substream *ss);
	int (*stop)(struct snd_pcm_substream *ss);
	snd_pcm_uframes_t (*pointer)(struct snd_pcm_substream *ss);
};

#define get_dummy_ops(substream) \
	(*(const struct dummy_timer_ops **)(substream)->runtime->private_data)

/*
 * system timer interface
 */

struct dummy_systimer_pcm {
	/* ops must be the first item */
	const struct dummy_timer_ops *timer_ops;
	spinlock_t lock; /* spinlock */
	struct work_struct work;
	struct timer_list timer;
	unsigned long base_time;
	unsigned int frac_pos;	/* fractional sample position (based HZ) */
	unsigned int frac_period_rest;
	unsigned int frac_buffer_size;	/* buffer_size * HZ */
	unsigned int frac_period_size;	/* period_size * HZ */
	unsigned int rate;
	int elapsed;
	struct snd_pcm_substream *substream;
};

static void dummy_systimer_rearm(struct dummy_systimer_pcm *dpcm)
{
	mod_timer(&dpcm->timer, jiffies +
		(dpcm->frac_period_rest + dpcm->rate - 1) / dpcm->rate);
}

static void dummy_systimer_update(struct dummy_systimer_pcm *dpcm)
{
	unsigned long delta;

	delta = jiffies - dpcm->base_time;
	if (!delta)
		return;
	dpcm->base_time += delta;
	delta *= dpcm->rate;
	dpcm->frac_pos += delta;
	while (dpcm->frac_pos >= dpcm->frac_buffer_size)
		dpcm->frac_pos -= dpcm->frac_buffer_size;
	while (dpcm->frac_period_rest <= delta) {
		dpcm->elapsed++;
		dpcm->frac_period_rest += dpcm->frac_period_size;
	}
	dpcm->frac_period_rest -= delta;
}

static int dummy_systimer_start(struct snd_pcm_substream *substream)
{
	struct dummy_systimer_pcm *dpcm = substream->runtime->private_data;

	spin_lock(&dpcm->lock);
	dpcm->base_time = jiffies;
	dummy_systimer_rearm(dpcm);
	spin_unlock(&dpcm->lock);

	return 0;
}

static int dummy_systimer_stop(struct snd_pcm_substream *substream)
{
	struct dummy_systimer_pcm *dpcm = substream->runtime->private_data;

	spin_lock(&dpcm->lock);
	if (in_softirq())
		del_timer(&dpcm->timer);
	spin_unlock(&dpcm->lock);

	return 0;
}

static int dummy_systimer_prepare(struct snd_pcm_substream *substream)
{
	struct snd_pcm_runtime *runtime = substream->runtime;
	struct dummy_systimer_pcm *dpcm = runtime->private_data;

	dpcm->frac_pos = 0;
	dpcm->rate = runtime->rate;
	dpcm->frac_buffer_size = runtime->buffer_size * HZ;
	dpcm->frac_period_size = runtime->period_size * HZ;
	dpcm->frac_period_rest = dpcm->frac_period_size;
	dpcm->elapsed = 0;

	return 0;
}

static void dummy_work_update(struct dummy_systimer_pcm *dpcm)
{
	snd_pcm_period_elapsed(dpcm->substream);
}

static void dummy_systimer_callback(struct timer_list *t)
{
	struct dummy_systimer_pcm *dpcm = from_timer(dpcm, t, timer);
	//unsigned long flags;
	int elapsed = 0;
	spin_lock(&dpcm->lock);
	dummy_systimer_update(dpcm);
	dummy_systimer_rearm(dpcm);
	elapsed = dpcm->elapsed;
	dpcm->elapsed = 0;
	spin_unlock(&dpcm->lock);
	if (elapsed)
		dummy_work_update(dpcm);
}

static snd_pcm_uframes_t
dummy_systimer_pointer(struct snd_pcm_substream *substream)
{
	struct dummy_systimer_pcm *dpcm = substream->runtime->private_data;
	snd_pcm_uframes_t pos;

	dummy_systimer_update(dpcm);
	pos = dpcm->frac_pos / HZ;
	return pos;
}

static int dummy_systimer_create(struct snd_pcm_substream *substream)
{
	struct dummy_systimer_pcm *dpcm;

	dpcm = kzalloc(sizeof(*dpcm), GFP_KERNEL);
	if (!dpcm)
		return -ENOMEM;
	substream->runtime->private_data = dpcm;
	timer_setup(&dpcm->timer, dummy_systimer_callback, 0);
	spin_lock_init(&dpcm->lock);
	dpcm->substream = substream;

	return 0;
}

static void dummy_systimer_free(struct snd_pcm_substream *substream)
{
	struct dummy_systimer_pcm *dpcm;

	dpcm = substream->runtime->private_data;
	//cancel_work_sync(&dpcm->work);
	if (in_task())
		del_timer_sync(&dpcm->timer);
	kfree(substream->runtime->private_data);
}

static const struct dummy_timer_ops dummy_systimer_ops = {
	.create =	dummy_systimer_create,
	.free =		dummy_systimer_free,
	.prepare =	dummy_systimer_prepare,
	.start =	dummy_systimer_start,
	.stop =		dummy_systimer_stop,
	.pointer =	dummy_systimer_pointer,
};

static int dummy_pcm_hw_params(struct snd_pcm_substream *substream,
			       struct snd_pcm_hw_params *hw_params)
{
	return snd_pcm_lib_malloc_pages(substream,
					params_buffer_bytes(hw_params));
}

static int dummy_pcm_hw_free(struct snd_pcm_substream *substream)
{
	return snd_pcm_lib_free_pages(substream);
}

static int dummy_pcm_open(struct snd_pcm_substream *substream)
{
	const struct dummy_timer_ops *ops;
	int err;

	substream->pcm->nonatomic = 0;

	snd_soc_set_runtime_hwparams(substream, &aml_dummy_hardware);

	ops = &dummy_systimer_ops;

	err = ops->create(substream);
	if (err < 0)
		return err;
	get_dummy_ops(substream) = ops;

	return 0;
}

static int dummy_pcm_close(struct snd_pcm_substream *substream)
{
	substream->pcm->nonatomic = 1;
	get_dummy_ops(substream)->free(substream);
	return 0;
}

/*
 * PCM interface
 */

static int dummy_pcm_trigger(struct snd_pcm_substream *substream, int cmd)
{
	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
	case SNDRV_PCM_TRIGGER_RESUME:
		return get_dummy_ops(substream)->start(substream);
	case SNDRV_PCM_TRIGGER_STOP:
	case SNDRV_PCM_TRIGGER_SUSPEND:
		return get_dummy_ops(substream)->stop(substream);
	}
	return -EINVAL;
}

static int dummy_pcm_prepare(struct snd_pcm_substream *substream)
{
	return get_dummy_ops(substream)->prepare(substream);
}

static snd_pcm_uframes_t dummy_pcm_pointer(struct snd_pcm_substream *substream)
{
	return get_dummy_ops(substream)->pointer(substream);
}

static int dummy_pcm_copy(struct snd_pcm_substream *substream,
			  int channel, snd_pcm_uframes_t pos,
			  void __user *dst, snd_pcm_uframes_t count)
{
	return 0; /* do nothing */
}

static struct snd_pcm_ops dummy_pcm_ops = {
	.open =		dummy_pcm_open,
	.close =	dummy_pcm_close,
	.ioctl =	snd_pcm_lib_ioctl,
	.hw_params =	dummy_pcm_hw_params,
	.hw_free =	dummy_pcm_hw_free,
	.prepare =	dummy_pcm_prepare,
	.trigger =	dummy_pcm_trigger,
	.pointer =	dummy_pcm_pointer,
	.copy_user =	dummy_pcm_copy,
};

static int dummy_pcm_new(struct snd_soc_pcm_runtime *rtd)
{
	snd_pcm_lib_preallocate_pages_for_all(rtd->pcm,
		SNDRV_DMA_TYPE_DEV,
		rtd->card->snd_card->dev,
		MAX_BUFFER_SIZE, MAX_BUFFER_SIZE);

	return 0;
}

struct snd_soc_dai_driver aml_dummy_dai[] = {
	{
		.name = "dummy",
		.capture = {
			.channels_min =	USE_CHANNELS_MIN,
			.channels_max = USE_CHANNELS_MAX,
			.rates        = USE_RATE,
			.formats      = USE_FORMATS,
		},
	},
};

static const struct snd_soc_component_driver aml_dummy_component = {
	.name = SND_DUMMY_DRIVER,
	.pcm_new = dummy_pcm_new,
	.ops = &dummy_pcm_ops,
};

static int aml_dummy_platform_probe(struct platform_device *pdev)
{
	struct pinctrl *pin_ctl;
	int ret;

	pin_ctl = devm_pinctrl_get_select(&pdev->dev, "tdm_pins");
	if (IS_ERR(pin_ctl))
		dev_warn(&pdev->dev, "aml_dummy_get_pins error!\n");

	ret = devm_snd_soc_register_component(&pdev->dev,
				&aml_dummy_component,
				aml_dummy_dai,
				ARRAY_SIZE(aml_dummy_dai));

	if (ret)
		dev_err(&pdev->dev,
			"snd_soc_register_component failed\n");

	return ret;
}

static int aml_dummy_platform_remove(struct platform_device *pdev)
{
	snd_soc_unregister_component(&pdev->dev);

	return 0;
}

static const struct of_device_id aml_dummy_device_id[] = {
	{
		.compatible = "amlogic,dummy_pcm",
	},
	{}
};

struct platform_driver aml_dummy_driver = {
	.driver  = {
		.name           = SND_DUMMY_DRIVER,
		.owner          = THIS_MODULE,
		.of_match_table = of_match_ptr(aml_dummy_device_id),
	},
	.probe   = aml_dummy_platform_probe,
	.remove  = aml_dummy_platform_remove,
};
module_platform_driver(aml_dummy_driver);

MODULE_AUTHOR("AMLogic, Inc.");
MODULE_DESCRIPTION("Amlogic dummy pcm ASoc driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:" SND_DUMMY_DRIVER);
