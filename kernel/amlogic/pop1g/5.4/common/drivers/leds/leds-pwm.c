// SPDX-License-Identifier: GPL-2.0-only
/*
 * linux/drivers/leds-pwm.c
 *
 * simple PWM based LED control
 *
 * Copyright 2009 Luotao Fu @ Pengutronix (l.fu@pengutronix.de)
 *
 * based on leds-gpio.c by Raphael Assenat <raph@8d.com>
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/leds.h>
#include <linux/err.h>
#include <linux/pwm.h>
#include <linux/leds_pwm.h>
#include <linux/slab.h>
#ifdef CONFIG_PWM_MUTEBUTTON
#include "pwm-mutebutton.h"
#endif

#define	PWM_DEBUG(dev, fmt, args...)	dev_dbg(dev, fmt, ##args)

/* ledcalibparams:1,0x00fe0000,0x00ff0000,0x00800000 */
#define IDME_OF_LED "/idme/muteledparams"
#define LED_CAL_FORMAT "mute_led_pwm:ledcalibparams=%d,%x,%x,%x"

struct led_pwm_data {
	struct led_classdev	cdev;
	struct pwm_device	*pwm;
	unsigned int		active_low;
	unsigned int		period;
	int			duty_255;
	struct device		*dev;
};

struct led_pwm_priv {
	int num_leds;
#ifdef CONFIG_PWM_MUTEBUTTON
	struct led_mutebutton_data mute_led_data;
#endif
	struct led_pwm_data leds[1];
};

static void __led_pwm_set(struct led_pwm_data *led_dat, int new_duty_ns)
{
	if (led_dat->active_low)
		new_duty_ns = led_dat->period - new_duty_ns;

	pr_debug("%s: Setting duty_ns: %d\n", __func__, (int)new_duty_ns);

	pwm_config(led_dat->pwm, new_duty_ns, led_dat->period);

	if (new_duty_ns == 0)
		pwm_disable(led_dat->pwm);
	else
		pwm_enable(led_dat->pwm);
}

#ifdef CONFIG_PWM_MUTEBUTTON
/**
 *led_pwm_calibrate() -- Calculate calibrated brightness level on 255 based value
 *led_data->duty_255 is a 255 based value.
 */
static int led_pwm_calibrate(struct device *dev)
{
	struct led_pwm_priv *priv = dev_get_drvdata(dev);
	struct led_mutebutton_data *button_data = &priv->mute_led_data;
	struct led_pwm_data *led_data = &priv->leds[priv->num_leds - 1];
	int led_pwm_scaling_r, led_pwm_max_limit_r, led_pwm_intercept_r;
	int scaledvalue;
	unsigned int period_ns =  led_data->period;
	unsigned int duty_ns =  led_data->duty_255;

	#define LED_PWM_CALI_RR(x) (((x) >> 16) & BYTEMASK)

	PWM_DEBUG(dev, "input duty_ns: %d\n", duty_ns);
	PWM_DEBUG(dev, "input period_ns: %d\n", period_ns);

	mutex_lock(&button_data->lock);
	if (button_data->led_calib_enable) {
		PWM_DEBUG(dev, "Enable Mute LED Brightness Calibration\n");

		led_pwm_scaling_r = LED_PWM_CALI_RR(button_data->led_pwm_scaling);
		led_pwm_max_limit_r = LED_PWM_CALI_RR(button_data->led_pwm_max_limit);
		led_pwm_intercept_r = LED_PWM_CALI_RR(button_data->led_pwm_intercept);

		PWM_DEBUG(dev, "led_pwm_scaling_r: %x\n", led_pwm_scaling_r);
		PWM_DEBUG(dev, "led_pwm_max_limit_r: %x\n", led_pwm_max_limit_r);
		PWM_DEBUG(dev, "led_pwm_intercept_r: %x\n", led_pwm_intercept_r);

		if (button_data->is_two_point_cal_enabled) {
			scaledvalue = duty_ns * led_pwm_scaling_r / LED_PWM_MAX_SCALING
				+ led_pwm_intercept_r - LED_PWM_MAX_SCALING;
		} else {
			scaledvalue = duty_ns * led_pwm_scaling_r / LED_PWM_MAX_SCALING;
		}
		PWM_DEBUG(dev, "scaledvalue: %d\n", scaledvalue);
		duty_ns = max(0, min(scaledvalue, led_pwm_max_limit_r));
	} else {
		PWM_DEBUG(dev, "Disable Mute LED Brightness Calibration\n");
	}
	mutex_unlock(&button_data->lock);

	PWM_DEBUG(dev, "calibrated duty_ns: %d\n", duty_ns);
	PWM_DEBUG(dev, "calibrated period_ns: %d\n", period_ns);

	duty_ns = duty_ns * led_data->period / led_data->cdev.max_brightness;
	//period_ns = led_data->period_ns;

	PWM_DEBUG(dev, "output duty_ns:  %d\n", duty_ns);
	PWM_DEBUG(dev, "output period_ns: %d\n", period_ns);

	__led_pwm_set(led_data, duty_ns);

	return 0;
}

static ssize_t ledcalibenable_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t len)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret, val;

	ret = kstrtoint(buf, 10, &val);
	if (ret)
		return ret;
	if (val < 0 || val > 1)
		return -EINVAL;
	mutex_lock(&data->lock);
	data->led_calib_enable = val;
	mutex_unlock(&data->lock);
	led_pwm_calibrate(dev);
	return len;
}

static ssize_t ledcalibenable_show(struct device *dev,
				   struct device_attribute *attr, char *buf)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret;

	mutex_lock(&data->lock);
	ret = sprintf(buf, "%d\n", data->led_calib_enable);
	mutex_unlock(&data->lock);
	return ret;
}
static DEVICE_ATTR_RW(ledcalibenable);

static ssize_t ledpwmscaling_store(struct device *dev,
				   struct device_attribute *attr,
				   const char *buf, size_t len)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret, val;

	ret = kstrtoint(buf, 16, &val);
	if (ret)
		return ret;
	mutex_lock(&data->lock);
	data->led_pwm_scaling = val;
	mutex_unlock(&data->lock);
	led_pwm_calibrate(dev);
	return len;
}

static ssize_t ledpwmscaling_show(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret;

	mutex_lock(&data->lock);
	ret = sprintf(buf, "0x%x\n", data->led_pwm_scaling);
	mutex_unlock(&data->lock);
	return ret;
}
static DEVICE_ATTR_RW(ledpwmscaling);

static ssize_t ledpwmmaxlimit_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t len)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret, val;

	ret = kstrtoint(buf, 16, &val);
	if (ret)
		return ret;
	mutex_lock(&data->lock);
	data->led_pwm_max_limit = val;
	mutex_unlock(&data->lock);
	led_pwm_calibrate(dev);
	return len;
}

static ssize_t ledpwmmaxlimit_show(struct device *dev,
				   struct device_attribute *attr, char *buf)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret;

	mutex_lock(&data->lock);
	ret = sprintf(buf, "0x%x\n", data->led_pwm_max_limit);
	mutex_unlock(&data->lock);
	return ret;
}
static DEVICE_ATTR_RW(ledpwmmaxlimit);

static ssize_t ledpwmintercept_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t len)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret, val;

	ret = kstrtoint(buf, 16, &val);
	if (ret)
		return ret;
	mutex_lock(&data->lock);
	data->led_pwm_intercept = val;
	mutex_unlock(&data->lock);
	led_pwm_calibrate(dev);
	return len;
}

static ssize_t ledpwmintercept_show(struct device *dev,
				   struct device_attribute *attr, char *buf)
{
	struct led_pwm_priv *led_pwm = dev_get_drvdata(dev);
	struct led_mutebutton_data *data = &led_pwm->mute_led_data;
	int ret;

	mutex_lock(&data->lock);
	ret = sprintf(buf, "0x%x\n", data->led_pwm_intercept);
	mutex_unlock(&data->lock);
	return ret;
}
static DEVICE_ATTR_RW(ledpwmintercept);

#endif

static int led_pwm_set(struct led_classdev *led_cdev,
		       enum led_brightness brightness)
{
	struct led_pwm_data *led_data =
		container_of(led_cdev, struct led_pwm_data, cdev);

	led_data->duty_255 = brightness;
	led_pwm_calibrate(led_data->dev);

	return 0;
}

static int led_pwm_add(struct device *dev, struct led_pwm_priv *priv,
		       struct led_pwm *led, struct fwnode_handle *fwnode)
{
	struct led_pwm_data *led_data = &priv->leds[priv->num_leds];
	struct pwm_args pargs;
	int ret;

	led_data->dev = dev;
	led_data->active_low = led->active_low;
	led_data->cdev.name = led->name;
	led_data->cdev.default_trigger = led->default_trigger;
	led_data->cdev.brightness = LED_HALF;
	led_data->cdev.max_brightness = led->max_brightness;
	led_data->cdev.flags = LED_CORE_SUSPENDRESUME;

	if (fwnode)
		led_data->pwm = devm_fwnode_pwm_get(dev, fwnode, NULL);
	else
		led_data->pwm = devm_pwm_get(dev, led->name);
	if (IS_ERR(led_data->pwm)) {
		ret = PTR_ERR(led_data->pwm);
		if (ret != -EPROBE_DEFER)
			dev_err(dev, "unable to request PWM for %s: %d\n",
				led->name, ret);
		return ret;
	}

	led_data->cdev.brightness_set_blocking = led_pwm_set;

	/*
	 * FIXME: pwm_apply_args() should be removed when switching to the
	 * atomic PWM API.
	 */
	pwm_apply_args(led_data->pwm);

	pwm_get_args(led_data->pwm, &pargs);

	led_data->period = pargs.period;
	if (!led_data->period && (led->pwm_period_ns > 0))
		led_data->period = led->pwm_period_ns;

	pr_info("%s: led->pwm_period_ns : %d.\n", __func__, led->pwm_period_ns);
	pr_info("%s: led_data->period : %d.\n", __func__, led_data->period);
	ret = devm_led_classdev_register(dev, &led_data->cdev);
	if (ret == 0) {
		priv->num_leds++;
		//led_pwm_set(&led_data->cdev, led_data->cdev.brightness);
	} else {
		dev_err(dev, "failed to register PWM led for %s: %d\n",
			led->name, ret);
	}
	pr_info("%s: priv->num_leds : %d.\n", __func__, priv->num_leds);
	return ret;
}

static int led_pwm_create_fwnode(struct device *dev, struct led_pwm_priv *priv)
{
	struct fwnode_handle *fwnode;
	struct led_pwm led;
	int ret = 0;

	memset(&led, 0, sizeof(led));

	device_for_each_child_node(dev, fwnode) {
		ret = fwnode_property_read_string(fwnode, "label", &led.name);
		if (ret && is_of_node(fwnode))
			led.name = to_of_node(fwnode)->name;

		if (!led.name) {
			fwnode_handle_put(fwnode);
			return -EINVAL;
		}

		fwnode_property_read_string(fwnode, "linux,default-trigger",
					    &led.default_trigger);

		led.active_low = fwnode_property_read_bool(fwnode,
							   "active-low");
		fwnode_property_read_u32(fwnode, "max-brightness",
					 &led.max_brightness);

		ret = led_pwm_add(dev, priv, &led, fwnode);
		if (ret) {
			fwnode_handle_put(fwnode);
			break;
		}
	}

	return ret;
}

static int led_pwm_probe(struct platform_device *pdev)
{
	struct led_pwm_platform_data *pdata = dev_get_platdata(&pdev->dev);
	struct led_pwm_priv *priv;
	int count, i;
	int ret = 0;
#ifdef CONFIG_PWM_MUTEBUTTON
	struct led_mutebutton_data *data;
	struct device_node *node = pdev->dev.of_node, *ap;
	int n;
	const char *led_idme = NULL;
	char *ptr;
#endif

	if (pdata)
		count = pdata->num_leds;
	else
		count = device_get_child_node_count(&pdev->dev);
	if (!count)
		return -EINVAL;

	priv = devm_kzalloc(&pdev->dev, struct_size(priv, leds, count),
			    GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
#ifdef CONFIG_PWM_MUTEBUTTON
	data = &(priv->mute_led_data);
	mutex_init(&priv->mute_led_data.lock);
	data->is_two_point_cal_enabled = of_property_read_bool(node,
		"muteled-enable-two-point-cal");
	dev_info(&pdev->dev, "muteled-enable-two-point-cal is: %d\n",
		 data->is_two_point_cal_enabled);

	ret = device_create_file(&pdev->dev, &dev_attr_ledcalibenable);
	if (ret)
		dev_err(&pdev->dev, "Create ledcalibenable sysfs failed, ret = %d\n", ret);

	ret = device_create_file(&pdev->dev, &dev_attr_ledpwmscaling);
	if (ret)
		dev_err(&pdev->dev, "Create ledpwmscaling sysfs failed, ret = %d\n", ret);

	ret = device_create_file(&pdev->dev, &dev_attr_ledpwmmaxlimit);
	if (ret)
		dev_err(&pdev->dev, "Create ledpwmmaxlimit sysfs failed, ret = %d\n", ret);

	ret = device_create_file(&pdev->dev, &dev_attr_ledpwmintercept);
	if (ret)
		dev_err(&pdev->dev, "Create ledpwmintercept sysfs failed, ret = %d\n", ret);

	ap = of_find_node_by_path(IDME_OF_LED);
	if (ap)
		led_idme = (const char *)of_get_property(ap, "value", NULL);
	else
		dev_err(&pdev->dev, "of_find_node_by_path failed\n");

	/* search for signature and skip the leading spaces */
	ptr = strstr(led_idme, "mute_led_pwm:ledcalibparams");
	if (ptr == NULL) {
		pr_warn("%s: LED: Calibration data not found in DT\n", __func__);
		data->led_calib_enable = LED_CALIB_ENABLE_DEFAULT;
		data->led_pwm_scaling = LED_PWM_SCALING_DEFAULT;
		data->led_pwm_max_limit = LED_PWM_MAX_LIMIT_DEFAULT;
		data->led_pwm_intercept = LED_PWM_INTERCEPT_DEFAULT;
	} else {
		n = sscanf(ptr, LED_CAL_FORMAT,
			(&data->led_calib_enable),
			(&data->led_pwm_scaling),
			(&data->led_pwm_max_limit),
			(&data->led_pwm_intercept));
		if (n != 4) {
			dev_err(&pdev->dev, "mute led calibration data has bad format in DT\n");
			return -EINVAL;
		}
	}

	if (data->led_calib_enable < 0 || data->led_calib_enable > 1) {
		dev_err(&pdev->dev, "mute led calibration data led_calib_enable %d is not 0 or 1\n",
				data->led_calib_enable);
		return -EINVAL;
	}
#endif

	if (pdata) {
		for (i = 0; i < count; i++) {
			ret = led_pwm_add(&pdev->dev, priv, &pdata->leds[i],
					  NULL);
			if (ret)
				break;
		}
	} else {
		ret = led_pwm_create_fwnode(&pdev->dev, priv);
	}

	if (ret)
		goto fail;

	platform_set_drvdata(pdev, priv);

	return 0;
fail:
	pr_err("%s Probe failed\n", __func__);
	return ret;
}

static const struct of_device_id of_pwm_leds_match[] = {
	{ .compatible = "pwm-leds", },
	{},
};
MODULE_DEVICE_TABLE(of, of_pwm_leds_match);

static struct platform_driver led_pwm_driver = {
	.probe		= led_pwm_probe,
	.driver		= {
		.name	= "leds_pwm",
		.of_match_table = of_pwm_leds_match,
	},
};

module_platform_driver(led_pwm_driver);

MODULE_AUTHOR("Luotao Fu <l.fu@pengutronix.de>");
MODULE_DESCRIPTION("generic PWM LED driver");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:leds-pwm");
