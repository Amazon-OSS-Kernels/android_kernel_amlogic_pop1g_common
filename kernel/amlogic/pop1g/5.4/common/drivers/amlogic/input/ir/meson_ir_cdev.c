// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/list.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include "meson_ir_main.h"
#include "meson_ir_sysfs.h"

#define AML_REMOTE_NAME "amremote"
extern int rframe_size;

static int meson_ir_open(struct inode *inode, struct file *file)
{
	struct meson_ir_chip *chip;

	chip = container_of(inode->i_cdev, struct meson_ir_chip, chrdev);
	file->private_data = chip;
	return 0;
}

static long meson_ir_ioctl(struct file *file, unsigned int cmd,
			   unsigned long arg)
{
	struct meson_ir_chip *chip = (struct meson_ir_chip *)file->private_data;
	struct ir_sw_decode_para sw_data;
	struct meson_ir_map_tab_list *ir_map;
	struct meson_ir_map_tab_list *ptable;
	void __user *parg = (void __user *)arg;
	unsigned long flags;
	u32 value;
	int retval = 0, i = 0;
	unsigned int *rp;
	unsigned int *op;

	if (!parg) {
		dev_err(chip->dev, "%s invalid user space pointer\n", __func__);
		return -EINVAL;
	}

	mutex_lock(&chip->file_lock);
	switch (cmd) {
	case IR_IOC_GET_DATA_VERSION:
		if (copy_to_user(parg, SHARE_DATA_VERSION,
				 sizeof(SHARE_DATA_VERSION))) {
			retval = -EFAULT;
			goto err;
		}
		break;

	case IR_IOC_SET_KEY_NUMBER:
		if (copy_from_user(&value, parg, sizeof(u32))) {
			chip->key_num.update_flag = false;
			retval = -EFAULT;
			goto err;
		}
		chip->key_num.update_flag = true;
		chip->key_num.value = value;
		break;

	case IR_IOC_SET_KEY_MAPPING_TAB:
		if (chip->key_num.update_flag) {
			ir_map = kzalloc(sizeof(*ir_map) + chip->key_num.value *
					 sizeof(union _codemap),
			    GFP_KERNEL);
			if (!ir_map) {
				dev_err(chip->dev, "%s ir map table alloc err\n",
					__func__);
				retval = -ENOMEM;
				goto err;
			}
			if (copy_from_user(&ir_map->tab, parg,
					   sizeof(struct ir_map_tab) +
				chip->key_num.value * sizeof(union _codemap))) {
				meson_ir_tab_free(ir_map);
				retval = -EFAULT;
				goto err;
			}

			/* Check data whether valid or not*/
			if (chip->key_num.value != ir_map->tab.map_size) {
				meson_ir_tab_free(ir_map);
				retval = -EFAULT;
				goto err;
			}
			/*scancode sort*/
			meson_ir_scancode_sort(&ir_map->tab);

			/*overwrite the old map table or insert new map table*/
			spin_lock_irqsave(&chip->slock, flags);
			ptable = meson_ir_seek_map_tab(chip,
						       ir_map->tab.custom_code);
			if (ptable) {
				if (ptable == chip->cur_tab)
					chip->cur_tab = ir_map;
				list_del(&ptable->list);
				meson_ir_tab_free(ptable);
			}
			list_add_tail(&ir_map->list, &chip->map_tab_head);
			spin_unlock_irqrestore(&chip->slock, flags);
			chip->key_num.update_flag = false;
		}
		break;

	case IR_IOC_SET_SW_DECODE_PARA:
		if (copy_from_user(&sw_data, parg,
				   sizeof(struct ir_sw_decode_para))) {
			retval = -EFAULT;
			goto err;
		}
		chip->r_dev->max_frame_time = sw_data.max_frame_time;
		break;

	case IR_IOC_GET_IR_LEARNING:
		if (copy_to_user(parg, &chip->r_dev->ir_learning_on,
			sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
		break;

	case IR_IOC_GET_FSIZE:
		if (copy_to_user(parg, &rframe_size,
				sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
	break;

	case IR_IOC_SET_IR_LEARNING:
		/*reset demudolation and carrier detect*/
		demod_reset(chip);
		if (copy_from_user(&value, parg, sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
		if (!!value) {
			if (meson_ir_pulses_malloc(chip) < 0) {
				retval = -ENOMEM;
				goto err;
			}
			chip->r_dev->ir_learning_done = false;
			enable_irq(chip->irqno);
			chip->set_register_config(chip, REMOTE_TYPE_RAW_NEC);
		} else {
			disable_irq(chip->irqno);
			chip->set_register_config(chip, chip->protocol);
			meson_ir_pulses_free(chip);
			chip->r_dev->ir_learning_done = false;
		}
		chip->r_dev->ir_learning_on = !!value;
		rframe_size = 0;
		break;

	case IR_IOC_GET_RAW_DATA:
		rp = kzalloc(sizeof(unsigned int) * rframe_size, GFP_KERNEL);
		if (!rp) {
			pr_err("kzalloc rp error!\n");
			retval = -EFAULT;
			goto err;
		}
		op = rp;
		for (i = 0; i < rframe_size; i++) {
			*rp = chip->r_dev->pulses->pulse[i] & 0x7fffffff;
			pr_info("rp is %ds\n", *rp);
			rp++;
		}

		if (copy_to_user(parg, op, rframe_size * sizeof(unsigned int))) {
			pr_err("raw error\n");
			retval = -EFAULT;
			goto err;
		}
		memset(chip->r_dev->pulses, 0, sizeof(struct pulse_group) +
			chip->r_dev->max_learned_pulse *
			sizeof(unsigned int));
		demod_reset(chip);
		chip->r_dev->ir_learning_done = false;
		kfree(op);
		break;

	case IR_IOC_GET_SUM_CNT0:
		remote_reg_read(chip, MULTI_IR_ID, REG_DEMOD_SUM_CNT0,
				&value);
		if (copy_to_user(parg, &value, sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
		break;

	case IR_IOC_GET_SUM_CNT1:
		remote_reg_read(chip, MULTI_IR_ID, REG_DEMOD_SUM_CNT1,
				&value);
		if (copy_to_user(parg, &value, sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
		break;

	case IR_IOC_GET_FREQ:
		value = chip->freq;
		if (value < 38000 || value > 39000)
			value = 38000;
		if (copy_to_user(parg, &value, sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
		break;

	case IR_IOC_GET_DUTYCYCLE:
		value = getduty(chip);
		if (copy_to_user(parg, &value, sizeof(u32))) {
			retval = -EFAULT;
			goto err;
		}
		break;

		default:
		retval = -ENOTTY;
		goto err;
	}
err:
	mutex_unlock(&chip->file_lock);
	return retval;
}

static int meson_ir_release(struct inode *inode, struct file *file)
{

	file->private_data = NULL;
	return 0;
}

static const struct file_operations meson_ir_fops = {
	.owner = THIS_MODULE,
	.open = meson_ir_open,
#ifdef CONFIG_COMPAT
	.compat_ioctl = meson_ir_ioctl,
#endif
	.unlocked_ioctl = meson_ir_ioctl,
	.release = meson_ir_release,
};

int meson_ir_cdev_init(struct meson_ir_chip *chip)
{
	int ret = 0;

	chip->dev_name  = AML_REMOTE_NAME;
	ret = alloc_chrdev_region(&chip->chr_devno,
				  0, 1, AML_REMOTE_NAME);
	if (ret < 0) {
		dev_err(chip->dev, "failed to allocate major number\n");
		return ret;
	}
	cdev_init(&chip->chrdev, &meson_ir_fops);
	chip->chrdev.owner = THIS_MODULE;
	ret = cdev_add(&chip->chrdev, chip->chr_devno, 1);
	if (ret < 0) {
		dev_err(chip->dev, "failed to cdev_add\n");
		goto err_cdev_add;
	}

	ret = meson_ir_sysfs_init(chip);
	if (ret < 0) {
		dev_err(chip->dev, "failed to ir_sys create %d\n", ret);
		goto err_ir_sys;
	}
	return 0;

err_ir_sys:
	cdev_del(&chip->chrdev);
err_cdev_add:
	unregister_chrdev_region(chip->chr_devno, 1);
	return ret;
}
EXPORT_SYMBOL(meson_ir_cdev_init);

void meson_ir_cdev_free(struct meson_ir_chip *chip)
{
	meson_ir_sysfs_exit(chip);
	cdev_del(&chip->chrdev);
	unregister_chrdev_region(chip->chr_devno, 1);
}
EXPORT_SYMBOL(meson_ir_cdev_free);

