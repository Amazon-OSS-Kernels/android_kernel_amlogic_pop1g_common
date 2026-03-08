/*
 * Copyright (c) 2014 Amlogic, Inc. All rights reserved.
 *
 * This source code is subject to the terms and conditions defined in the
 * file 'LICENSE' which is part of this source code package.
 *
 * Description: c++ file
 */

#define LOG_TAG "tvserver"
#define LOG_TV_TAG "tvutils"

#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <ctype.h>
#include <sys/prctl.h>
#include <stdlib.h>
#include <android/log.h>
#include <cutils/android_reboot.h>
#include <cutils/properties.h>
#include <dirent.h>

#include <utils/threads.h>
#include <binder/IServiceManager.h>
#include <systemcontrol/SystemControlClient.h>

#include "include/tvconfig.h"
#include "include/tvutils.h"
#include "include/CTvLog.h"

#include <vector>
#include <map>
#include <string>
using namespace android;

static Mutex amLock;
static sp<SystemControlClient> sysctrlClient = nullptr;
static const sp<SystemControlClient> &getSystemControlService()
{
    Mutex::Autolock _l(amLock);
    if (sysctrlClient == nullptr) {
        sysctrlClient = new SystemControlClient();
    }
    ALOGE_IF(sysctrlClient == nullptr, "no System Control Service!?");

    return sysctrlClient;
}

int getBootEnv(const char *key, char *value, const char *def_val)
{
    const sp<SystemControlClient> sws = getSystemControlService();
    if (sws != nullptr) {
        std::string v;
        if (sws->getBootEnv(key, v)) {
            strcpy(value, v.c_str());
            return 0;
        }
    }

    strcpy(value, def_val);
    return -1;
}

int main()
{
    const sp<SystemControlClient> &sws = getSystemControlService();
    if (sws != nullptr) {
        sws->setBootEnv("logoparam.var.otg_device", "0");
    }
    std::string v;
	sws->getBootEnv("logoparam.var.otg_device", v);
	ALOGE("i am pare :%s", v.c_str());
	
	return 0;
}


