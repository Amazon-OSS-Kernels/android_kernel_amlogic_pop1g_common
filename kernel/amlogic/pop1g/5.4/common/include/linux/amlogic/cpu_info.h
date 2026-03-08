/* SPDX-License-Identifier: (GPL-2.0+ OR MIT) */
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#ifndef __CPU_INFO_H_
#define __CPU_INFO_H_

#define CHIPID_LEN 16
void cpuinfo_get_chipid(unsigned char *cid, unsigned int size);
#ifdef CONFIG_AMZN_CHIP_ID_FORMAT
extern unsigned int amzn_serial_low;
extern unsigned int amzn_serial_high;
#endif
#endif
