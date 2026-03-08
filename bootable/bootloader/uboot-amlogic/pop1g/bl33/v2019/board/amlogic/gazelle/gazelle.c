// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <common.h>
#include <asm/io.h>
#include <malloc.h>
#include <errno.h>
#include <environment.h>
#include <fdt_support.h>
#include <linux/libfdt.h>
#include <amlogic/cpu_id.h>
#include <asm/arch/secure_apb.h>
#include <asm/arch/pinctrl_init.h>
#include <linux/sizes.h>
#include <asm-generic/gpio.h>
#include <dm.h>
#include <asm/armv8/mmu.h>
#include <amlogic/aml_v3_burning.h>
#include <amlogic/aml_v2_burning.h>
#include <linux/mtd/partitions.h>
#include <asm/arch/bl31_apis.h>
#ifdef CONFIG_AML_VPU
#include <amlogic/media/vpu/vpu.h>
#endif
#ifdef CONFIG_AML_VPP
#include <amlogic/media/vpp/vpp.h>
#endif
#ifdef CONFIG_AML_VOUT
#include <amlogic/media/vout/aml_vout.h>
#endif
#ifdef CONFIG_AML_HDMITX21
#include <amlogic/media/vout/hdmitx21/hdmitx_module.h>
#endif
#ifdef CONFIG_AML_LCD
#include <amlogic/media/vout/lcd/lcd_vout.h>
#endif
#include <asm/arch/pmic_bd71837.h>
#ifdef CONFIG_RX_RTERM
#include <amlogic/aml_hdmirx.h>
#endif
#ifdef CONFIG_IDME
#include <idme.h>
#endif
DECLARE_GLOBAL_DATA_PTR;
#define PMIC_BD718X_I2C_ADDR (0x4b)
#define PMIC_BD718X_I2C_TEST_ADDR (0x5e)
#define PMIC_BD718X_PWRON_B_CONTROL (0x6e)

void sys_led_init(void)
{
}

int serial_set_pin_port(unsigned long port_base)
{
    return 0;
}

int dram_init(void)
{
	gd->ram_size = PHYS_SDRAM_1_SIZE;
	return 0;
}

/* secondary_boot_func
 * this function should be write with asm, here, is is only for compiling pass
 * */
void secondary_boot_func(void)
{
}

int board_eth_init(bd_t *bis)
{
	return 0;
}
#define GATEING_IC_ADDR       0x08
#define GATEING_IC_VOL_UP     0xF0  /*F0, BIT 2 is the voloum up int bit*/
#define GATEING_IC_CONTROL    0xF4  /*F4, BIT 0 is the interrupt clear bit*/
void get_gating_ic_interrupt_source(void)
{
	struct udevice *dev;
	int ret = i2c_get_chip_for_busnum(1, GATEING_IC_ADDR, 1, &dev);
	int ic_int_register;

	if (ret < 0 || !dev) {
		printf("i2c_get_chip_for_busnum 1 failed\n");
		return;
	}

	/* Check gating ic interrupt reason*/
	ic_int_register = dm_i2c_reg_read(dev, GATEING_IC_VOL_UP);
	printf("ic_int_register is %0x\n",ic_int_register);
	if ((ic_int_register & (1<<2)) == 0) {
		printf("volum up key detected\n");
		run_command("run init_display", 0);
		run_command("fastboot 1", 0);
	} else {
		printf("volum up key not detected\n");
	}
}

int active_clk(void)
{
	struct udevice *clk = NULL;
	int err;

	err = uclass_get_device_by_name(UCLASS_CLK,
			"xtal-clk", &clk);
	if (err) {
		pr_err("Can't find xtal-clk clock (%d)\n", err);
		return err;
	}
	err = uclass_get_device_by_name(UCLASS_CLK,
			"clock-controller@0", &clk);
	if (err) {
		pr_err("Can't find clock-controller@0 clock (%d)\n", err);
		return err;
	}

	return 0;
}

static void ir_out_enable(void)
{
	/*Power on ir out 3.3v*/
	writel(readl(PADCTRL_GPIOH_OEN) & (~(1 << 7)), PADCTRL_GPIOH_OEN);
	writel(readl(PADCTRL_GPIOH_O) | (1 << 7), PADCTRL_GPIOX_O);

}
/*USB_POWER EN*/
static void pullup_gpiox16(void)
{
	int usbmode ;
	usbmode = simple_strtoul(env_get("otg_device"),NULL, 0);

	if (usbmode == 0) {
		writel(readl(PADCTRL_GPIOX_OEN) & (~(1 << 16)), PADCTRL_GPIOX_OEN);
		writel(readl(PADCTRL_GPIOX_O) | (1 << 16), PADCTRL_GPIOX_O);
	}
	/* disable usbphy20 for power saving as it is not used*/
	writel(readl(RESETCTRL_RESET0_LEVEL) & (~(1 << 8)), RESETCTRL_RESET0_LEVEL);
}

/*disable I2C_MIC_INT_L GPIOT_5 pull down*/
static void disable_gpiot5_pd(void)
{
	writel(readl(PADCTRL_GPIOT_PULL_EN) & (~(1<<5)), PADCTRL_GPIOT_PULL_EN);
}

#ifdef CONFIG_AML_HDMITX21
static void hdmitx_set_hdmi_5v(void)
{
	/*Power on VCC_5V for HDMI_5V*/
	writel(readl(PADCTRL_GPIOX_OEN) & (~(1 << 18)), PADCTRL_GPIOX_OEN);
	writel(readl(PADCTRL_GPIOX_O) | (1 << 18), PADCTRL_GPIOX_O);
}
#endif
void board_init_mem(void) {
	#if 1
	/* config bootm low size, make sure whole dram/psram space can be used */
	phys_size_t ram_size;
	char *env_tmp;
	env_tmp = env_get("bootm_size");
	if (!env_tmp) {
		ram_size = (readl(SYSCTRL_SEC_STATUS_REG4) & ~0xffffUL) << 4;
		if (ram_size >= 0xe0000000)
			ram_size = 0xe0000000;

		env_set_hex("bootm_low", 0);
		env_set_hex("bootm_size", ram_size);
	}
	#endif
}

int board_init(void)
{
	printf("board init\n");

	/* The non-secure watchdog is enabled in BL2 TEE, disable it */
	run_command("watchdog off", 0);
	printf("watchdog disable\n");

	pmic_bd71837_init();

	aml_set_bootsequence(0);
	//Please keep try usb boot first in board_init, as other init before usb may cause burning failure
#if defined(CONFIG_AML_V3_FACTORY_BURN) && defined(CONFIG_AML_V3_USB_TOOl)
	if ((0x1b8ec003 != readl(SYSCTRL_SEC_STICKY_REG2)) && (0x1b8ec004 != readl(SYSCTRL_SEC_STICKY_REG2)))
	{ aml_v3_factory_usb_burning(0, gd->bd); }
#endif//#if defined(CONFIG_AML_V3_FACTORY_BURN) && defined(CONFIG_AML_V3_USB_TOOl)
	hdmitx_set_hdmi_5v();
	ir_out_enable();
#if 0 //bypass below operations for pxp
	active_clk();
#endif
	pinctrl_devices_active(PIN_CONTROLLER_NUM);
	/*set vcc5V*/
	run_command("gpio set GPIOH_1", 0);
	return 0;
}

void disable_pmic_reset_reg(void)
{
	struct udevice *dev;
	int ret = i2c_get_chip_for_busnum(6, PMIC_BD718X_I2C_ADDR, 1, &dev);

	if (ret < 0 || !dev) {
		printf("%s i2c_get_chip_for_busnum 6 failed\n", __func__);
		return;
	}
	ret = dm_i2c_reg_write(dev, 0xfe, 0x8c);
	if (ret < 0) {
		printf("%s():i2c_write 0xfe 0x8c  failed", __func__);
	}

	/* Enable PMIC test register */
	ret = i2c_get_chip_for_busnum(6, PMIC_BD718X_I2C_TEST_ADDR, 1, &dev);
	if (ret < 0 || !dev) {
		printf("%s i2c_get_chip_for_busnum 2 failed\n", __func__);
		return;
	}
	ret = dm_i2c_reg_write(dev, 0x00, 0x01);
	if (ret < 0) {
		printf("%s():i2c_write 0x00 0x01  failed", __func__);
		return;
	}
	/* PWRON_B disalbe */
	ret = dm_i2c_reg_write(dev, PMIC_BD718X_PWRON_B_CONTROL, 0x03);
	if (ret < 0) {
		printf("%s():i2c_write 0x6e 0x00  failed", __func__);
	}
}
int board_late_init(void)
{
	struct hdmitx_dev *hdev;
	int hdp_st = 0;

	printf("board late init\n");
	//default uboot env need before anyone use it
	if (env_get("default_env")) {
		printf("factory reset, need default all uboot env.\n");
		run_command("defenv_reserv; setenv upgrade_step 2; saveenv;", 0);
	}

	run_command("echo upgrade_step $upgrade_step; if itest ${upgrade_step} == 1; then "\
			"defenv_reserv; setenv upgrade_step 2; saveenv; fi;", 0);
	run_command("env default storeargs", 0);
	board_init_mem();
	run_command("run bcb_cmd", 0);

#ifndef DTB_BIND_KERNEL
	int ret;
	ret = run_command("store dtb read $dtb_mem_addr", 1);
	if (ret) {
		printf("%s(): [store dtb read $dtb_mem_addr] fail\n", __func__);
#ifdef CONFIG_DTB_MEM_ADDR
		char cmd[64];
		printf("load dtb to %x\n", CONFIG_DTB_MEM_ADDR);
		sprintf(cmd, "store dtb read %x", CONFIG_DTB_MEM_ADDR);
		ret = run_command(cmd, 1);
		if (ret) {
		    printf("%s(): %s fail\n", __func__, cmd);
		}
#endif
	}
#elif defined(CONFIG_DTB_MEM_ADDR)
	{
		char cmd[128];
		int ret;
		if (!getenv("dtb_mem_addr")) {
		    sprintf(cmd, "setenv dtb_mem_addr 0x%x", CONFIG_DTB_MEM_ADDR);
		    run_command(cmd, 0);
		}
		sprintf(cmd, "imgread dtb boot ${dtb_mem_addr}");
		ret = run_command(cmd, 0);
		if (ret) {
		    printf("%s(): cmd[%s] fail, ret=%d\n", __func__, cmd, ret);
		}
	}
#endif// #ifndef DTB_BIND_KERNEL

#ifndef CONFIG_SYSTEM_RTOS //prue rtos not need dtb
	if ( run_command("run common_dtb_load", 0) ) {
		printf("Fail in load dtb with cmd[%s]\n", env_get("common_dtb_load"));
	} else {
		//load dtb here then users can directly use 'fdt' command
		run_command("if fdt addr ${dtb_mem_addr}; then else echo no valid dtb at ${dtb_mem_addr};fi;", 0);
	}
#endif//#ifndef CONFIG_SYSTEM_RTOS //prue rtos not need dtb

#ifdef CONFIG_AML_FACTORY_BURN_LOCAL_UPGRADE //try auto upgrade from ext-sdcard
	aml_try_factory_sdcard_burning(0, gd->bd);
#endif//#ifdef CONFIG_AML_FACTORY_BURN_LOCAL_UPGRADE
	//auto enter usb mode after board_late_init if 'adnl.exe setvar burnsteps 0x1b8ec003'
#if defined(CONFIG_AML_V3_FACTORY_BURN) && defined(CONFIG_AML_V3_USB_TOOl)
	if (0x1b8ec003 == readl(SYSCTRL_SEC_STICKY_REG2))
	{ aml_v3_factory_usb_burning(0, gd->bd); }
#endif//#if defined(CONFIG_AML_V3_FACTORY_BURN) && defined(CONFIG_AML_V3_USB_TOOl)
	run_command("musb mode", 0);
#ifdef CONFIG_AML_VPU
	vpu_probe();
#endif
#ifdef CONFIG_AML_HDMITX21
	hdmitx_set_hdmi_5v();
	hdmitx21_init();
	hdev = get_hdmitx21_device();
	hdp_st = hdev->hwop.get_hpd_state();
#endif
	char *hdmimode;
	hdmimode = get_logoparam_value("logoparam.var.hdmi_mode");
	printf("do_hpd_detect: hdmimode=%s\n", hdmimode);
#ifdef CONFIG_AML_VPP
	vpp_init();
#endif
#ifdef CONFIG_RX_RTERM
	rx_set_phy_rterm();
#endif
#ifdef CONFIG_AML_VOUT
	vout_probe();
#endif
#ifdef CONFIG_AML_LCD
	lcd_probe();
#endif
	/*usbpwr_en*/
	pullup_gpiox16();
	/*disable gpiot_5 pd*/
	disable_gpiot5_pd();
	get_gating_ic_interrupt_source();
	unsigned char chipid[16];

	memset(chipid, 0, 16);

	if (get_chip_id(chipid, 16) != -1) {
		char chipid_str[32];
		int i, j;
		char buf_tmp[4];

		memset(chipid_str, 0, 32);

		char *buff = &chipid_str[0];

		for (i = 0, j = 0; i < 12; ++i) {
			sprintf(&buf_tmp[0], "%02x", chipid[15 - i]);
			if (strcmp(buf_tmp, "00") != 0) {
				sprintf(buff + j, "%02x", chipid[15 - i]);
				j = j + 2;
			}
		}
		env_set("cpu_id", chipid_str);
		printf("buff: %s\n", buff);
	} else {
		env_set("cpu_id", "1234567890");
	}

	disable_pmic_reset_reg();
	return 0;
}
#define MAX_STRING_SERIAL 256
int misc_init_r(void)
{
	char serial[MAX_STRING_SERIAL];

#ifdef CONFIG_IDME
	idme_initialize();
	idme_boot_info();

	if (!idme_get_var_external("serial", serial, sizeof(serial)))
		env_set("serial#", serial);

	env_set("idme.serial", serial);
#endif

	return 0;
}

phys_size_t get_effective_memsize(void)
{
	phys_size_t ddr_size;

	// >>16 -> MB, <<20 -> real size, so >>16<<20 = <<4
#if defined(CONFIG_SYS_MEM_TOP_HIDE)
	ddr_size = (readl(SYSCTRL_SEC_STATUS_REG4) & ~0xffffUL) << 4;
	return (ddr_size - CONFIG_SYS_MEM_TOP_HIDE);
#else
	ddr_size = (readl(SYSCTRL_SEC_STATUS_REG4) & ~0xffffUL) << 4;
	return ddr_size
#endif /* CONFIG_SYS_MEM_TOP_HIDE */

}

ulong board_get_usable_ram_top(ulong total_size)
{
	unsigned long top = gd->ram_top;

	if (top >= 0xE0000000UL) {
		return 0xE0000000UL;
	}
	return top;
}

static struct mm_region bd_mem_map[] = {
	{
		.virt = 0x00000000UL,
		.phys = 0x00000000UL,
		.size = 0x05100000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		.virt = 0x09000000UL,
		.phys = 0x09000000UL,
		.size = 0x77000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		.virt = 0x80000000UL,
		.phys = 0x80000000UL,
		.size = 0x80000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		/* List terminator */
		0,
	}
};

struct mm_region *mem_map = bd_mem_map;

int mach_cpu_init(void) {
	//printf("\nmach_cpu_init\n");
#ifdef 	CONFIG_UPDATE_MMU_TABLE
	unsigned long nddrSize = (readl(SYSCTRL_SEC_STATUS_REG4) & ~0xffffUL) << 4;

	if (nddrSize >= 0xe0000000) {
		bd_mem_map[1].size = 0xe0000000UL - bd_mem_map[1].phys;
		bd_mem_map[2].virt = 0xe0000000UL;
		bd_mem_map[2].phys = 0xe0000000UL;
		bd_mem_map[2].size = 0x20000000UL;
	}

#endif
	return 0;
}

int ft_board_setup(void *blob, bd_t *bd)
{
#ifdef CONFIG_IDME
	struct fdt_header *fdt_ptr = (struct fdt_header *)blob;
	unsigned int newsize = fdt_totalsize(fdt_ptr) + CONFIG_IDME_SIZE;

	fdt_open_into(fdt_ptr, fdt_ptr, newsize);
	idme_device_tree_initialize(fdt_ptr);
	printf("IDME inserted into FDT\n");
#endif
	/* eg: bl31/32 rsv */
	return 0;
}

/* partition table for spinor flash */
#ifdef CONFIG_SPI_FLASH
static const struct mtd_partition spiflash_partitions[] = {
	{
		.name = "env",
		.offset = 0,
		.size = 1 * SZ_256K,
	},
	{
		.name = "dtb",
		.offset = 0,
		.size = 1 * SZ_256K,
	},
	{
		.name = "boot",
		.offset = 0,
		.size = 2 * SZ_1M,
	},
	/* last partition get the rest capacity */
	{
		.name = "user",
		.offset = MTDPART_OFS_APPEND,
		.size = MTDPART_SIZ_FULL,
	}
};

const struct mtd_partition *get_spiflash_partition_table(int *partitions)
{
	*partitions = ARRAY_SIZE(spiflash_partitions);
	return spiflash_partitions;
}
#endif /* CONFIG_SPI_FLASH */

#ifdef CONFIG_MESON_NFC
static struct mtd_partition normal_partition_info[] = {
{
	.name = BOOT_BL2E,
	.offset = 0,
	.size = 0,
},
{
	.name = BOOT_BL2X,
	.offset = 0,
	.size = 0,
},
{
	.name = BOOT_DDRFIP,
	.offset = 0,
	.size = 0,
},
{
	.name = BOOT_DEVFIP,
	.offset = 0,
	.size = 0,
},
{
	.name = "logo",
	.offset = 0,
	.size = 2*SZ_1M,
},
{
	.name = "recovery",
	.offset = 0,
	.size = 16*SZ_1M,
},
{
	.name = "boot",
	.offset = 0,
	.size = 16*SZ_1M,
},
{
	.name = "system",
	.offset = 0,
	.size = 64*SZ_1M,
},
/* last partition get the rest capacity */
{
	.name = "data",
	.offset = MTDPART_OFS_APPEND,
	.size = MTDPART_SIZ_FULL,
},
};

struct mtd_partition *get_aml_mtd_partition(void)
{
        return normal_partition_info;
}

int get_aml_partition_count(void)
{
        return ARRAY_SIZE(normal_partition_info);
}

#endif

/* partition table */
/* partition table for spinand flash */
#if (defined(CONFIG_SPI_NAND) || defined(CONFIG_MTD_SPI_NAND))
static const struct mtd_partition spinand_partitions[] = {
	{
		.name = "logo",
		.offset = 0,
		.size = 2 * SZ_1M,
	},
	{
		.name = "recovery",
		.offset = 0,
		.size = 16 * SZ_1M,
	},
	{
		.name = "boot",
		.offset = 0,
		.size = 16 * SZ_1M,
	},
	{
		.name = "system",
		.offset = 0,
		.size = 64 * SZ_1M,
	},
	/* last partition get the rest capacity */
	{
		.name = "data",
		.offset = MTDPART_OFS_APPEND,
		.size = MTDPART_SIZ_FULL,
	}
};
const struct mtd_partition *get_partition_table(int *partitions)
{
	*partitions = ARRAY_SIZE(spinand_partitions);
	return spinand_partitions;
}
#endif /* CONFIG_SPI_NAND */

#ifdef CONFIG_MULTI_DTB
int checkhw(char * name)
{
	char loc_name[64] = {0};
#ifdef CONFIG_IDME
	char buf[24] = "";
	if (!idme_get_var_external("board_id", buf, sizeof(buf))) {
		printf("IDME board_id = %s\n",buf);
		if(!strcmp(buf,"3150000100130022")) {
			strcpy(loc_name, "t7_gazelle_hvt\0");
		}
		else if(!strcmp(buf,"3150001200030022")) {
			strcpy(loc_name, "t7_gazelle_evt\0");
		}
		else if(!strcmp(buf,"3150001300030022")) {
			strcpy(loc_name, "t7_gazelle_dvt\0");
		}
		else if(!strcmp(buf,"3150001400030022")) {
			strcpy(loc_name, "t7_gazelle_pvt\0");
		}
		else {
			strcpy(loc_name, "t7_gazelle_hvt\0");
		}
	} else {
		strcpy(loc_name, "t7_gazelle_hvt\0");
	}
#else
	strcpy(loc_name, "t7_gazelle_hvt\0");
#endif
	strcpy(name, loc_name);
	env_set("aml_dt", loc_name);
	return 0;
}
#endif

const char * const _env_args_reserve_[] =
{
	"lock",
	"upgrade_step",
	"bootloader_version",

	NULL//Keep NULL be last to tell END
};

int __attribute__((weak)) mmc_initialize(bd_t *bis){ return 0;}

int __attribute__((weak)) do_bootm(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[]){ return 0;}

void __attribute__((weak)) set_working_fdt_addr(ulong addr) {}

int __attribute__((weak)) ofnode_read_u32_default(ofnode node, const char *propname, u32 def) {return 0;}

void __attribute__((weak)) md5_wd (unsigned char *input, int len, unsigned char output[16],	unsigned int chunk_sz){}
