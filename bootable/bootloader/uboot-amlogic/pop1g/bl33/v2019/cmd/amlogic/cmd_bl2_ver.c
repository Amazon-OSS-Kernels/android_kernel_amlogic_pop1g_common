// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (c) 2019 Amlogic, Inc. All rights reserved.
 */

#include <config.h>
#include <common.h>
#include <asm/arch/io.h>
#include <command.h>
#include <malloc.h>
#include <asm/arch/efuse.h>
#include <asm/arch/bl31_apis.h>



#ifdef CONFIG_BL2_VERSION_INFO_ADDR

static void get_bl2_version(void)
{
	int i,n,flag;
	char *bl2_ver = (char *)CONFIG_BL2_VERSION_INFO_ADDR;
	//char *pbl2_replace = bl2_ver;
	char *pstr2;
	char *pbuff=NULL;

	char *buff =malloc(strlen(bl2_ver) + 8);
	if (!buff) {
		return ;
	}
	pstr2 = strstr(bl2_ver, ".");
	if (pstr2) {
		//printf("test1:%s\n",pstr2);
		n = pstr2 - bl2_ver;
		pbuff = malloc(n+1);
		if (!pbuff) {
			goto exit;
		}
		memset(pbuff, 0, n+1);
		memcpy(pbuff, bl2_ver, n);
		pstr2 = strstr(pbuff, ",");
		//printf("test12:%d:%s\n",__LINE__,pstr2);

		if (pstr2) {
			pstr2++;
			//printf("test12:%d:%s\n",__LINE__,pstr2);

			n = strlen(pstr2);
			for (i=0;i<n;i++) {
				if (pstr2[i] == ' ') {
					memcpy(&pstr2[i], &pstr2[i+1], n-i);
					i--;
					n--;
				}
				else {
					break;
				}
			}
			flag = 0;
			for (i=0;i<n;i++) {
				if (flag == 0) {
					if (pstr2[i] == ' ') {
						pstr2[i] = '-';
						flag = 1;
					}
				}
				else {
					if (pstr2[i] == ' ') {
						memcpy(&pstr2[i], &pstr2[i+1], n-i);
						i--;
					}
					else {
						flag = 0;
					}
				}
			}
		}
		pstr2 = pbuff;
	}
	else {
		pstr2 = bl2_ver;
	}

	n = 0;
	memset(buff, 0, strlen(pstr2) + 8);
	strcpy(&buff[n], pstr2);
	n += strlen(pstr2);
	env_set("bl2ver", buff);

	if (pbuff) {
		free(pbuff);
	}
exit:
	free(buff);
}

static int get_bl33_version()
{
	char *version = env_get("ver");
	char temp[50];
	int i = 0;
	strcpy(temp,version);
	for (i =0; i < sizeof(temp); i++)
		{
			if (temp[i] != NULL && temp[i] == ' ') {
				temp[i] = '.';
			}
		}
	env_set("bl33ver", temp);
	return 0;
}


static int do_bl2_ops(cmd_tbl_t *cmdtp, int flag, int argc, char * const argv[])
{
	//char *pbl2_ver;

	if (strncmp(argv[1], "version", 7) == 0) {
		get_bl2_version();
		get_bl33_version();
		//printf("%s:%d bl2:%s\n",__func__,__LINE__,pbl2_ver);
		//pbl2_ver = env_get("bl2ver");
		//printf("\n%s\n", pbl2_ver);
		return 0;
	}
	return -1;
}

U_BOOT_CMD(
        bl2_ver, 2, 0, do_bl2_ops,
        "bl2_ver",
        "\nThis command will get bl2 version\n"
		"bl2_ver version"
        );

#endif

