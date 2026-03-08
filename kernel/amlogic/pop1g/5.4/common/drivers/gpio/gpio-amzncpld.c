// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright 2021 Amazon Technologies, Inc. All Rights Reserved.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#include <linux/module.h>
#include <linux/slab.h>
#include <linux/i2c.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/sysfs.h>
#include <dt-bindings/gpio/amzncpld-gpio.h>

#include <linux/string.h>
#include <linux/gpio/driver.h>
#include <linux/interrupt.h>
#include <linux/of.h>
#include <linux/delay.h>
#include <linux/spinlock.h>


#define DEVICE_NAME "amz-cpld"

#define REG_IO			0xF0
#define REG_MUTE_L		0xF1
#define REG_INTERRUPT_1		0xF2
#define REG_MUTE		0xF3
#define REG_I2C			0xF4
#define REG_INTERRUPT		0xF5
#define REG_I2C_EXP		0xF6

/* REG_INTERRUPT */
#define MASK_MUTE_STATE_DELTA	(1 << 0)
#define MASK_MUTE_INT		(1 << 1)
#define MASK_ACTION_INT		(1 << 7)
#define MASK_VOL_UP_INT		(1 << 2)
#define MASK_VOL_DN_INT		(1 << 3)
#define MASK_EXT_INT		(1 << 4)
#define MASK_UV_INT		(1 << 5)
/* NA REG_INTERRUPT bit6 */
#define MASK_NA_INT		(1 << 6)

/* REG_IO */
#define MASK_BTN_MUTE_L		(1 << 1)
#define MASK_BTN_ACT_L		(1 << 7)
#define MASK_BTN_VOL_UP_L	(1 << 2)
#define MASK_BTN_VOL_DN_L	(1 << 3)
#define MASK_EXT_INT_L		(1 << 4)

/* REG_MUTE_L */
#define MASK_MUTE_STATE_L	(1 << 5)

/* REG_I2C_EXP */
#define MASK_MUTE_PWM_L		(1 << 5)

#define BIT_INTERRUPT_CLEAR	0
#define BIT_SW_MUTE_SET		1
#define BIT_SW_MUTE_DIR		2
#define BIT_ADC_RST		3
#define BIT_ADC_RST_DIR		4

#define MASK_SW_MUTE_SET	(1 << BIT_SW_MUTE_SET)
#define MASK_ADC_RST		(1 << BIT_ADC_RST)

struct amzncpld_data {
	struct device *dev;
	struct i2c_client *client;
	spinlock_t lock;
	struct mutex irq_lock;
	struct regmap_irq_chip_data *irq_data;
	struct gpio_chip gpio_chip;
	struct timer_list key_timer;
	struct delayed_work work;
	unsigned int sw_debounce_ms;
	char irq_status;
	char irq_type[AMZ_CPLD_GPIO_NR];
	bool irq_mask[AMZ_CPLD_GPIO_NR];
};

static int amzncpld_read_reg(struct i2c_client *client,
			   uint32_t reg)
{
	return i2c_smbus_read_byte_data(client, reg);
}

static int amzncpld_set_bit(struct i2c_client *client,
			    uint32_t reg, uint8_t bit,
			    uint8_t value)
{
	uint8_t val, mask = 1 << bit;
    int ret;

	ret = i2c_smbus_read_byte_data(client, reg);
	if (ret < 0)
		return ret;

	val = ((uint8_t)ret & ~mask) | ((value << bit) & mask);
	return i2c_smbus_write_byte_data(client, reg, val);
}

static int amzncpld_gpio_get_direction(struct gpio_chip *chip, unsigned int offset)
{
	struct amzncpld_data *data = gpiochip_get_data(chip);

	switch (offset) {
	case AMZ_CPLD_GPIO_SW_MUTE_SET:
		if (amzncpld_read_reg(data->client, REG_I2C) & BIT_SW_MUTE_DIR)
			return 0;
		else
			return 1;
	case AMZ_CPLD_GPIO_ADC_RST:
		if (amzncpld_read_reg(data->client, REG_I2C) & BIT_ADC_RST_DIR)
			return 0;
		else
			return 1;
	case AMZ_CPLD_GPIO_BTN_VOL_DN_L:
	case AMZ_CPLD_GPIO_BTN_VOL_UP_L:
	case AMZ_CPLD_GPIO_BTN_ACT_L:
	case AMZ_CPLD_GPIO_BTN_MUTE_L:
	case AMZ_CPLD_GPIO_MUTE_STATE_L:
	case AMZ_CPLD_GPIO_INT_STATUS:
	case AMZ_CPLD_GPIO_MUTE_STATE:
	case AMZ_CPLD_GPIO_MUTE_PWM_L:
		return 1;
	default:
		return -EINVAL;
	}
}

static int amzncpld_gpio_direction_output(struct gpio_chip *chip,
				     unsigned int offset, int value)
{
	struct amzncpld_data *data = gpiochip_get_data(chip);

	switch (offset) {
	case AMZ_CPLD_GPIO_SW_MUTE_SET:
		if (amzncpld_set_bit(data->client, REG_I2C, BIT_SW_MUTE_DIR, 0x1))
			return -EIO;
		return amzncpld_set_bit(data->client, REG_I2C, BIT_SW_MUTE_SET, !!value);
	case AMZ_CPLD_GPIO_ADC_RST:
		if (amzncpld_set_bit(data->client, REG_I2C, BIT_ADC_RST_DIR, 0x1))
			return -EIO;
		return amzncpld_set_bit(data->client, REG_I2C, BIT_ADC_RST, !!value);
	default:
		return -EINVAL;
	}
}

static int amzncpld_gpio_direction_input(struct gpio_chip *chip,
				      unsigned int offset)
{
	struct amzncpld_data *data = gpiochip_get_data(chip);

	switch (offset) {
	case AMZ_CPLD_GPIO_BTN_VOL_DN_L:
	case AMZ_CPLD_GPIO_BTN_VOL_UP_L:
	case AMZ_CPLD_GPIO_BTN_ACT_L:
	case AMZ_CPLD_GPIO_BTN_MUTE_L:
	case AMZ_CPLD_GPIO_MUTE_STATE_L:
	case AMZ_CPLD_GPIO_INT_STATUS:
	case AMZ_CPLD_GPIO_MUTE_STATE:
	case AMZ_CPLD_GPIO_MUTE_PWM_L:
		return 0;
	case AMZ_CPLD_GPIO_SW_MUTE_SET:
		return amzncpld_set_bit(data->client, REG_I2C, BIT_SW_MUTE_DIR, 0);
	case AMZ_CPLD_GPIO_ADC_RST:
		return amzncpld_set_bit(data->client, REG_I2C, BIT_ADC_RST_DIR, 0);
	default:
		return 1;
	}
}

static void amzncpld_gpio_set(struct gpio_chip *chip, unsigned int offset,
			  int value)
{
	struct amzncpld_data *data = gpiochip_get_data(chip);

	switch (offset) {
	case AMZ_CPLD_GPIO_SW_MUTE_SET:
		amzncpld_set_bit(data->client, REG_I2C, BIT_SW_MUTE_SET, !!(value));
		return;
	case AMZ_CPLD_GPIO_ADC_RST:
		amzncpld_set_bit(data->client, REG_I2C, BIT_ADC_RST, !!(value));
		return;
	default:
		return;
	}
}

static int amzncpld_gpio_get(struct gpio_chip *chip, unsigned int offset)
{
	u32 reg;
	struct amzncpld_data *data = gpiochip_get_data(chip);

	switch (offset) {
	case AMZ_CPLD_GPIO_BTN_MUTE_L:
		reg = amzncpld_read_reg(data->client, REG_IO) & MASK_BTN_MUTE_L;
		break;
	case AMZ_CPLD_GPIO_BTN_ACT_L:
		reg = amzncpld_read_reg(data->client, REG_IO) & MASK_BTN_ACT_L;
		break;
	case AMZ_CPLD_GPIO_BTN_VOL_UP_L:
		reg = amzncpld_read_reg(data->client, REG_IO) & MASK_BTN_VOL_UP_L;
		break;
	case AMZ_CPLD_GPIO_BTN_VOL_DN_L:
		reg = amzncpld_read_reg(data->client, REG_IO) & MASK_BTN_VOL_DN_L;
		break;
	case AMZ_CPLD_GPIO_MUTE_STATE_L:
		reg = amzncpld_read_reg(data->client, REG_MUTE_L) & MASK_MUTE_STATE_L;
		break;
	case AMZ_CPLD_GPIO_INT_STATUS:
		reg = amzncpld_read_reg(data->client, REG_INTERRUPT_1) & MASK_EXT_INT_L;
		break;
	case AMZ_CPLD_GPIO_MUTE_PWM_L:
		reg = amzncpld_read_reg(data->client, REG_I2C_EXP) & MASK_MUTE_PWM_L;
		break;
	case AMZ_CPLD_GPIO_SW_MUTE_SET:
		reg = amzncpld_read_reg(data->client, REG_I2C) & MASK_SW_MUTE_SET;
		break;
	case AMZ_CPLD_GPIO_ADC_RST:
		reg = amzncpld_read_reg(data->client, REG_I2C) & MASK_ADC_RST;
		break;
	default :
		return -EINVAL;
	}

	return !!reg;
}

static void amzncpld_irq_mask(struct irq_data *d)
{
	struct gpio_chip *gc = irq_data_get_irq_chip_data(d);
	struct amzncpld_data *chip = gpiochip_get_data(gc);

	chip->irq_mask[d->hwirq] = true;
}

static void amzncpld_irq_unmask(struct irq_data *d)
{
	struct gpio_chip *gc = irq_data_get_irq_chip_data(d);
	struct amzncpld_data *chip = gpiochip_get_data(gc);

	chip->irq_mask[d->hwirq] = false;
}

static void amzncpld_irq_bus_lock(struct irq_data *d)
{
	struct gpio_chip *gc = irq_data_get_irq_chip_data(d);
	struct amzncpld_data *chip = gpiochip_get_data(gc);

	mutex_lock(&chip->irq_lock);
}

static void amzncpld_irq_bus_sync_unlock(struct irq_data *d)
{
	struct gpio_chip *gc = irq_data_get_irq_chip_data(d);
	struct amzncpld_data *chip = gpiochip_get_data(gc);

	mutex_unlock(&chip->irq_lock);
}

static int amzncpld_irq_set_type(struct irq_data *d, unsigned int type)
{
	struct gpio_chip *gc = irq_data_get_irq_chip_data(d);
	struct amzncpld_data *chip = gpiochip_get_data(gc);

	chip->irq_type[d->hwirq] = type;

	return 0;
}

static struct irq_chip amzncpld_irq_chip = {
	.name			= "cpld",
	.irq_mask		= amzncpld_irq_mask,
	.irq_unmask		= amzncpld_irq_unmask,
	.irq_bus_lock		= amzncpld_irq_bus_lock,
	.irq_bus_sync_unlock	= amzncpld_irq_bus_sync_unlock,
	.irq_set_type		= amzncpld_irq_set_type,
};

static void amzncpld_irq_work_func(struct work_struct *work)
{
	struct amzncpld_data *data = container_of(work, struct amzncpld_data, work.work);
	struct i2c_client *client = data->client;
	u8 cur_status, priv_status, val;
	unsigned nhandled = 0;
	unsigned long flags = 0;

	priv_status = data->irq_status;
	cur_status = amzncpld_read_reg(client, REG_INTERRUPT);
	if (cur_status < 0) {
		dev_err(&client->dev, "failed to read irq  status %d\n", cur_status);
		goto out;
	}

	val = amzncpld_set_bit(data->client, REG_I2C, BIT_INTERRUPT_CLEAR , 0x1);
	if (val < 0) {
		dev_err(&client->dev, "failed to clear ir %d\n", val);
		goto out;
	}

	usleep_range(1000, 1100);

	val = amzncpld_set_bit(data->client, REG_I2C, BIT_INTERRUPT_CLEAR , 0);
	if (val < 0) {
		dev_err(&client->dev, "failed to clear ir %d\n", val);
		goto out;
	}

	val = amzncpld_set_bit(data->client, REG_I2C, BIT_SW_MUTE_SET, 0);
	if (val < 0) {
		dev_err(&client->dev, "failed to clear ir %d\n", val);
		goto out;
	}

        spin_lock_irqsave(&data->lock, flags);

	/* Call corresponding interrupt handler for every change in interrupt status.
	 * We have to keep checking back for interrupt statuses untill all the interrupts
	 * gets handled and cleared. Incase of gpios we have to detect and handle the rising
	 * and falling edge of interrupt by handling nested irq twice for every interrupt
	 * event */
	if (cur_status != (MASK_UV_INT | MASK_NA_INT) || (priv_status != cur_status)) {
		if ((!data->irq_mask[AMZ_CPLD_GPIO_BTN_MUTE_L]) &&
			((cur_status & MASK_MUTE_INT) != (priv_status & MASK_MUTE_INT))) {
			generic_handle_irq(irq_find_mapping(data->gpio_chip.irq.domain,
				AMZ_CPLD_GPIO_BTN_MUTE_L));
			nhandled++;
		}

		if ((!data->irq_mask[AMZ_CPLD_GPIO_BTN_ACT_L]) &&
			((cur_status & MASK_ACTION_INT) != (priv_status & MASK_ACTION_INT))) {
			generic_handle_irq(irq_find_mapping(data->gpio_chip.irq.domain,
				AMZ_CPLD_GPIO_BTN_ACT_L));
			nhandled++;
		}

		if ((!data->irq_mask[AMZ_CPLD_GPIO_BTN_VOL_UP_L]) &&
			((cur_status & MASK_VOL_UP_INT) != (priv_status & MASK_VOL_UP_INT))) {
			generic_handle_irq(irq_find_mapping(data->gpio_chip.irq.domain,
				AMZ_CPLD_GPIO_BTN_VOL_UP_L));
			nhandled++;
		}

		if ((!data->irq_mask[AMZ_CPLD_GPIO_BTN_VOL_DN_L]) &&
			((cur_status & MASK_VOL_DN_INT) != (priv_status & MASK_VOL_DN_INT))) {
			generic_handle_irq(irq_find_mapping(data->gpio_chip.irq.domain,
				AMZ_CPLD_GPIO_BTN_VOL_DN_L));
			nhandled++;
		}

		if ((!data->irq_mask[AMZ_CPLD_GPIO_INT_STATUS]) &&
			((cur_status & MASK_EXT_INT) != (priv_status & MASK_EXT_INT))) {
			switch (data->irq_type[AMZ_CPLD_GPIO_INT_STATUS]) {
			case IRQ_TYPE_EDGE_RISING:
			case IRQ_TYPE_LEVEL_HIGH:
				val = (cur_status & MASK_EXT_INT);
				break;
			case IRQ_TYPE_EDGE_FALLING:
			case IRQ_TYPE_LEVEL_LOW:
				val = !(cur_status & MASK_EXT_INT);
				break;
			case IRQ_TYPE_EDGE_BOTH:
			default:
				val = 1;
				break;
			}
			if (val)
				generic_handle_irq(irq_find_mapping(data->gpio_chip.irq.domain,
					AMZ_CPLD_GPIO_INT_STATUS));
			nhandled++;
		}

		if ((!data->irq_mask[AMZ_CPLD_GPIO_MUTE_STATE_L]) &&
			((cur_status & MASK_MUTE_STATE_DELTA) != (priv_status & MASK_MUTE_STATE_DELTA))) {
			generic_handle_irq(irq_find_mapping(data->gpio_chip.irq.domain,
				AMZ_CPLD_GPIO_MUTE_STATE_L));
			nhandled++;
		}

		pr_debug("%s: Current interrupt status:0x%x handled:%d \n", __func__,
				cur_status, nhandled);
	}
out:
	data->irq_status = cur_status;
	spin_unlock_irqrestore(&data->lock, flags);
	if (cur_status != (MASK_UV_INT | MASK_NA_INT) || (priv_status != cur_status)) {
		mod_delayed_work(system_wq,
			 &data->work, msecs_to_jiffies(data->sw_debounce_ms));
	}
}

static irqreturn_t amzncpld_irq_handler(int irq, void *d)
{
	struct amzncpld_data *data = d;

	mod_delayed_work(system_wq,
			 &data->work,
			 msecs_to_jiffies(data->sw_debounce_ms));
	return IRQ_HANDLED;
}

static int amzncpld_irq_setup(struct amzncpld_data *data)
{
	struct i2c_client *client = data->client;
	int ret;

	if (client->irq) {
		mutex_init(&data->irq_lock);

		INIT_DELAYED_WORK(&data->work, amzncpld_irq_work_func);
		ret = devm_request_threaded_irq(&client->dev,
					client->irq,
					   NULL,
					   amzncpld_irq_handler,
					   IRQF_ONESHOT | IRQF_SHARED,
					   dev_name(&client->dev), data);
		if (ret) {
			dev_err(&client->dev, "failed to request irq %d\n",
				client->irq);
			return ret;
		}

		ret =  gpiochip_irqchip_add(&data->gpio_chip,
					    &amzncpld_irq_chip,
					    0,
					    handle_simple_irq,
					    IRQ_TYPE_NONE);
		if (ret) {
			dev_err(&client->dev,
				"failed to add irqchip to gpiochip\n");
			return ret;
		}

		gpiochip_set_chained_irqchip(&data->gpio_chip,
					     &amzncpld_irq_chip,
					     client->irq, NULL);

		/* Schedule irq work func to clear interrupt status at boot time */
		mod_delayed_work(system_wq,
			 &data->work, msecs_to_jiffies(data->sw_debounce_ms));
	}

	return 0;
}

static int amzncpld_gpio_init(struct amzncpld_data *cpld)
{
	int ret = 0;

	cpld->gpio_chip.parent = cpld->dev;
	cpld->gpio_chip.owner = THIS_MODULE;
	cpld->gpio_chip.label = DEVICE_NAME;
	cpld->gpio_chip.ngpio = AMZ_CPLD_GPIO_NR;
	cpld->gpio_chip.get_direction = amzncpld_gpio_get_direction;
	cpld->gpio_chip.direction_input = amzncpld_gpio_direction_input;
	cpld->gpio_chip.direction_output = amzncpld_gpio_direction_output;
	cpld->gpio_chip.set = amzncpld_gpio_set;
	cpld->gpio_chip.get = amzncpld_gpio_get;
	cpld->gpio_chip.base = -1;
	cpld->gpio_chip.can_sleep = 1;

	ret = devm_gpiochip_add_data(cpld->dev, &cpld->gpio_chip, cpld);
	if (ret < 0) {
		dev_err(&cpld->client->dev, "failed to add gpiochip %d\n", ret);
		goto out;
	}

	ret = amzncpld_irq_setup(cpld);
	if (ret) {
		dev_err(&cpld->client->dev,
			"failed to initialize gpio irq, ret=%d\n", ret);
	}
out:
	return ret;

}

static int amzncpld_probe(struct i2c_client *client,
					const struct i2c_device_id *id)
{
	int ret = 0;
	struct amzncpld_data *data;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_SMBUS_BYTE_DATA)) {
		dev_err(&client->dev,
			"Required i2c functionality is not supported\n");
		return -EIO;
	}

	data = devm_kzalloc(&client->dev,
						 sizeof(struct amzncpld_data),
						 GFP_KERNEL);
	if (!data) {
		dev_err(&client->dev,
			"Failed to allocate memory for cpld data, ret=%d\n",
			ret);
		ret = -ENOMEM;
		goto out;
	}

	data->client = client;
	data->dev = &client->dev;
	spin_lock_init(&data->lock);
	if (of_property_read_u32(client->dev.of_node, "swdebounce-interval",
				&data->sw_debounce_ms))
		data->sw_debounce_ms = 50;

	i2c_set_clientdata(client, data);

	ret = amzncpld_gpio_init(data);
	if (ret) {
		dev_err(&client->dev,
			"failed to initialize gpio, ret=%d\n", ret);
		goto out;
	}

	dev_info(&client->dev, "%s cpld chip probed\n", client->name);
	/* temporarily set LED_DRVR_EN high*/
	amzncpld_set_bit(data->client, REG_I2C, 5, 0x1);
out:
	return ret;
}

static int amzncpld_remove(struct i2c_client *client)
{
	return 0;
}

static struct i2c_device_id amzncpld_id[] = {
	{ "amzn_cpld", 0 },
	{ }
};

MODULE_DEVICE_TABLE(i2c, amzncpld_id);

static const struct of_device_id amzncpld_of_match[] = {
	{ .compatible = "amzn,cpld45165"},
	{},
};
MODULE_DEVICE_TABLE(of, amzncpld_of_match);

static struct i2c_driver amzncpld_driver = {
	.driver = {
		.name = "amzn_cpld",
		.of_match_table = of_match_ptr(amzncpld_of_match),
	},
	.probe = amzncpld_probe,
	.remove = amzncpld_remove,
	.id_table = amzncpld_id,
};

module_i2c_driver(amzncpld_driver);

MODULE_AUTHOR("Yadwinder Singh Brar <ybbrar@amazon.com>");
MODULE_DESCRIPTION("Amazon Custom CPLD Driver");
MODULE_LICENSE("GPL v2");
