// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2000
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 */

/* #define	DEBUG	*/

#include <common.h>
#include <autoboot.h>
#include <cli.h>
#include <console.h>
#include <version.h>
#ifdef CONFIG_IDME
#include <idme.h>
#endif

#if defined(UFBL_FEATURE_FASTBOOT_LOCKDOWN)
#include "amzn_lockdown.h"
#else
#error "UFBL_FEATURE_FASTBOOT_LOCKDOWN is required"
#endif
/*
 * Board-specific Platform code can reimplement show_boot_progress () if needed
 */
__weak void show_boot_progress(int val) {}

static void run_preboot_environment_command(void)
{
#ifdef CONFIG_PREBOOT
	char *p;

	p = env_get("preboot");
	if (p != NULL) {
		int prev = 0;

		if (IS_ENABLED(CONFIG_AUTOBOOT_KEYED))
			prev = disable_ctrlc(1); /* disable Ctrl-C checking */

		run_command_list(p, -1, 0);

		if (IS_ENABLED(CONFIG_AUTOBOOT_KEYED))
			disable_ctrlc(prev);	/* restore Ctrl-C checking */
	}
#endif /* CONFIG_PREBOOT */
}

/* We come here after U-Boot is initialised and ready to process commands */
void main_loop(void)
{
	const char *s;

	bootstage_mark_name(BOOTSTAGE_ID_MAIN_LOOP, "main_loop");

#ifdef CONFIG_MDUMP_COMPRESS
	extern void ramdump_init(void);
	ramdump_init();
#endif

	if (IS_ENABLED(CONFIG_VERSION_VARIABLE))
		env_set("ver", version_string);  /* set version variable */

	cli_init();

#ifdef CONFIG_IDME
#define DEV_FLAGS_SELINUX_FORCE_ENFORCING 32
#define DEV_FLAGS_SELINUX_FORCE_PERMISSIVE 64
        char dev_flags_str[19] = { 0 };
        unsigned long long dev_flags = 0;

        if(0 != idme_get_var_external("dev_flags", dev_flags_str, 16)) {
                printf("Error getting dev_flags value\n");
        } else {
                dev_flags = simple_strtoul(dev_flags_str, NULL, 16);
                if ((dev_flags & DEV_FLAGS_SELINUX_FORCE_ENFORCING) == DEV_FLAGS_SELINUX_FORCE_ENFORCING) {
                        printf("Force selinux enforcing mode\n");
                        env_set("EnableSelinux", "enforcing");

                } else if ((dev_flags & DEV_FLAGS_SELINUX_FORCE_PERMISSIVE) == DEV_FLAGS_SELINUX_FORCE_PERMISSIVE) {
                        printf("Force selinux permissive mode\n");
                        env_set("EnableSelinux", "permissive");
                }
        }

#endif /* CONFIG_IDME */

	run_preboot_environment_command();

	if (IS_ENABLED(CONFIG_UPDATE_TFTP))
		update_tftp(0UL, NULL, NULL);

	s = bootdelay_process();
	if (cli_process_fdt(&s))
		cli_secure_boot_cmd(s);

	autoboot_command(s);
#if defined(UFBL_FEATURE_FASTBOOT_LOCKDOWN)
	/* We are hitting interactive prompt, begin commands lock down */
	amzn_block_commands();
#endif
	cli_loop();
	panic("No CLI available");
}
