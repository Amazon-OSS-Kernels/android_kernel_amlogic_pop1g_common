/*
 * Copyright (C) 2014-2018 Amlogic, Inc. All rights reserved.
 *
 * All information contained herein is Amlogic confidential.
 *
 * This software is provided to you pursuant to Software License Agreement
 * (SLA) with Amlogic Inc ("Amlogic"). This software may be used
 * only in accordance with the terms of this agreement.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification is strictly prohibited without prior written permission from
 * Amlogic.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include "keypad.h"
#include "gpio.h"
#include "common.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "FreeRTOS.h"
#include <timers.h>
#include <task.h>
#include "meson_i2c.h"
#include "bd71837.h"

struct xOneGpioKeyInfo {
	uint16_t keyJitterCount;
	enum KeyState keyState;
	struct xGpioKeyInfo *gpioKeyInfo;
	struct xOneGpioKeyInfo *xNext;
};

static struct xOneGpioKeyInfo *xHeadKey;
static TimerHandle_t xGpioKeyCycleTimer;
static void disablePmicLongPressReset(void)
{
	unsigned char ctrl_reg = 0x0;
	int ret;
	printf("disablePmicLongPressReset\n");

	ctrl_reg = 0x03;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonWrite(bd718x7_slave_address_5e,0x6e,&ctrl_reg,1);
	if (ret < 0) {
		printf("set (i2c->5e,addr->6e) failed\n");
	}
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonRead(bd718x7_slave_address_5e,0x6e,&ctrl_reg,1);
	if (ret < 0) {
		printf("read (i2c->5e,addr->6e) failed\n");
	}
	printf("read (i2c->5e,addr->6e)  0x%x\n",ctrl_reg);

}

static void enablePmicLongPressReset(void)
{
	unsigned char ctrl_reg = 0x0;
	int ret;
	printf("enablePmicLongPressReset\n");
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonWrite(bd718x7_slave_address_5e,0x6e,&ctrl_reg,1);
	if (ret < 0) {
		printf("set (i2c->5e,addr->6e) failed\n");
	}
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonRead(bd718x7_slave_address_5e,0x6e,&ctrl_reg,1);
	if (ret < 0) {
		printf("read (i2c->5e,addr->6e) failed\n");
	}
	printf("read (i2c->5e,addr->6e)  0x%x\n",ctrl_reg);

}

static void setPmicToIdleMode(void)
{
	unsigned char ctrl_reg = 0x0;
	int ret;
	//enable pmic long press
	enablePmicLongPressReset();

	//config PWRONCONFIG1 to 10ms to wake up pmic
	ctrl_reg = 0x00; //0F:15s,00:10ms,11:3s
	ret = xI2cMesonWrite(bd718x7_slave_address,0x28,&ctrl_reg,1);
	if (ret < 0) {
		printf("set pmic push timer fail\n");
	}
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonRead(bd718x7_slave_address,0x28,&ctrl_reg,1);
	if (ret < 0) {
		printf("set pmic push timer failed\n");
	}
	printf("ctrl_reg is 0x%x,set pmic push timer success\n",ctrl_reg);
	//un mask reglock
	vTaskDelay(pdMS_TO_TICKS(30));
	ctrl_reg = 0x10;
	ret = xI2cMesonWrite(bd718x7_slave_address,0x2F,&ctrl_reg,1);
	if (ret < 0) {
		printf("un mask reglock fail\n");
	}
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonRead(bd718x7_slave_address,0x2F,&ctrl_reg,1);
	if (ret < 0) {
		printf("un mask reglock read failed\n");
	}
	printf("ctrl_reg is 0x%x,un mask reglock\n",ctrl_reg);

	//mask WDOGB Reset
	vTaskDelay(pdMS_TO_TICKS(30));
	ctrl_reg = 0xA0;
	ret = xI2cMesonWrite(bd718x7_slave_address,0x03,&ctrl_reg,1);
	if (ret < 0) {
		printf("mask WDOGB Reset write fail\n");
	}
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonRead(bd718x7_slave_address,0x03,&ctrl_reg,1);
	if (ret < 0) {
		printf("mask WDOGB Reset read failed\n");
	}
	printf("ctrl_reg is 0x%x,mask WDOGB Reset\n",ctrl_reg);

	//set pmic enter idle mode
	vTaskDelay(pdMS_TO_TICKS(30));
	ctrl_reg = 0x1; //bit0 = 1, enter idle from run
	ret = xI2cMesonWrite(bd718x7_slave_address,0x04,&ctrl_reg,1);
	if (ret < 0) {
		printf("pmic idle mode write fail\n");
	}
	ctrl_reg = 0x00;
	vTaskDelay(pdMS_TO_TICKS(30));
	ret = xI2cMesonRead(bd718x7_slave_address,0x04,&ctrl_reg,1);
	if (ret < 0) {
		printf("pmic idle mode read failed\n");
	}
	printf("ctrl_reg is 0x%x,enabled pmic idle mode\n",ctrl_reg);
}

static void prReportEvent(struct xGpioKeyInfo *xKey, uint32_t event)
{
	struct xReportEvent reportEvent;

	reportEvent.ulCode = xKey->keyInitInfo.ulKeyId;
	reportEvent.data = xKey->keyInitInfo.data;
	reportEvent.event = event;
	reportEvent.responseTime = 0;

	if (xKey->keyInitInfo.CallBack)
		xKey->keyInitInfo.CallBack(reportEvent);
}

static void prRunPollFromISR(void)
{
	if (xGpioKeyCycleTimer)
		xTimerChangePeriodFromISR(xGpioKeyCycleTimer,
					  1,
					  NULL);
}

static void prvDetectGpioKey(TimerHandle_t xTimer)
{
	int uiValue;
	uint8_t isPressingKey = 0;
	struct xOneGpioKeyInfo *xPassBtn = xHeadKey;
	struct xGpioKeyInfo *gpioKeyInfo;

	(void)xTimer;
	for (xPassBtn = xHeadKey; xPassBtn != NULL;
						xPassBtn = xPassBtn->xNext) {
		gpioKeyInfo = xPassBtn->gpioKeyInfo;

		uiValue = xGpioGetValue(gpioKeyInfo->keyInitInfo.ulKeyId);
		if (uiValue != gpioKeyInfo->ulInitLevel
					&& xPassBtn->keyState == UP) {
			isPressingKey = 1;

			if (xPassBtn->keyJitterCount < KEY_JITTER_COUNT) {
				xPassBtn->keyJitterCount++;
				continue;
			}
			xPassBtn->keyJitterCount = 0;
			xPassBtn->keyState = DOWN;
			prReportEvent(xPassBtn->gpioKeyInfo, EVENT_SHORT);
		} else if (uiValue == gpioKeyInfo->ulInitLevel
			   && xPassBtn->keyState == DOWN) {
			xPassBtn->keyState = UP;
			if (xPassBtn->keyJitterCount < KEY_JITTER_COUNT) {
				xPassBtn->keyJitterCount++;
				isPressingKey = 1;
				continue;
			}
			xPassBtn->keyJitterCount = 0;
			xPassBtn->keyState = UP;
			printf("key is up, set pmic to idle mode....\n");
			setPmicToIdleMode();
		} else if (uiValue != gpioKeyInfo->ulInitLevel
			   && xPassBtn->keyState == DOWN) {
			isPressingKey = 1;
		} else {
			printf("key is default up, set pmic to idle mode....\n");
			setPmicToIdleMode();
		}
	}

	if (isPressingKey) {
		xTimerChangePeriod(xGpioKeyCycleTimer,
				   pdMS_TO_TICKS(TIMER_CYCLE_TIME),
				   0);
	}
}

static void prvAddGpioKey(struct xOneGpioKeyInfo *xKey)
{
	if (!xKey)
		return;
	xKey->xNext = xHeadKey;
	xHeadKey = xKey;
}

static void prvGpioKeyHandler(void)
{
	UBaseType_t uxSavedIntStaus;

	uxSavedIntStaus = taskENTER_CRITICAL_FROM_ISR();
	prRunPollFromISR();
	taskEXIT_CRITICAL_FROM_ISR(uxSavedIntStaus);
}

void vCreateGpioKey(struct xGpioKeyInfo *keyArr, uint16_t keyNum)
{
	struct xOneGpioKeyInfo *xOneKey;
	struct xGpioKeyInfo *gpioKeyInfo;
	uint16_t i;

	if (!xGpioKeyCycleTimer) {
		xGpioKeyCycleTimer = xTimerCreate((const char *)"xGpioKeyTimer",
						  1,
						  pdFALSE,
						  (void *)1,
						  (TimerCallbackFunction_t)
						  prvDetectGpioKey);
		if (!xGpioKeyCycleTimer) {
			printf("gpio timer create failed!\n");
			return;
		}
	}

	for (i = 0; i < keyNum; i++) {
		xOneKey = pvPortMalloc(sizeof(struct xOneGpioKeyInfo));
		if (xOneKey == NULL)
			goto fail_alloc2;

		gpioKeyInfo = pvPortMalloc(sizeof(struct xGpioKeyInfo));
		if (gpioKeyInfo == NULL)
			goto fail_alloc1;

		memcpy(gpioKeyInfo, &keyArr[i], sizeof(struct xGpioKeyInfo));
		memset(xOneKey, 0, sizeof(struct xOneGpioKeyInfo));
		xOneKey->keyJitterCount = 0;
		xOneKey->keyState = UP;
		xOneKey->gpioKeyInfo = gpioKeyInfo;
		prvAddGpioKey(xOneKey);

		printf("keypad: add gpio key [%ld]\n",
			xOneKey->gpioKeyInfo->keyInitInfo.ulKeyId);
	}

	return;

fail_alloc1:
	vPortFree(xOneKey);
fail_alloc2:
	printf("gpio key: [%d] malloc failed!\n", i);
}

void vDestoryGpioKey(void)
{
	struct xOneGpioKeyInfo *xPassBtn, *xTmpBtn;
	uint32_t key_id;

	for (xPassBtn = xHeadKey; xPassBtn != NULL;) {
		key_id = xHeadKey->gpioKeyInfo->keyInitInfo.ulKeyId;

		vPortFree(xPassBtn->gpioKeyInfo);

		xTmpBtn = xPassBtn;
		xPassBtn = xPassBtn->xNext;

		vPortFree(xTmpBtn);

		printf("keypad: del gpio key [%ld]\n", key_id);
	}

	xHeadKey = NULL;
}

void vGpioKeyEnable(void)
{
	struct xOneGpioKeyInfo *xPassBtn = xHeadKey;
	struct xKeyInitInfo *keyInitInfo;
	xPinmuxSet(GPIOD_3, PIN_FUNC1);
	printf("enable i2c_ao_ao clk....\n");
	disablePmicLongPressReset();

	for (xPassBtn = xHeadKey; xPassBtn != NULL;
						xPassBtn = xPassBtn->xNext) {
		keyInitInfo = &(xPassBtn->gpioKeyInfo->keyInitInfo);

		xPinmuxSet(keyInitInfo->ulKeyId, PIN_FUNC0);
		xGpioSetDir(keyInitInfo->ulKeyId, GPIO_DIR_IN);
		xPinconfSet(keyInitInfo->ulKeyId,
				(xPassBtn->gpioKeyInfo->ulInitLevel == HIGH) ?
				PINF_CONFIG_BIAS_PULL_UP :
				PINF_CONFIG_BIAS_PULL_DOWN);
		xRequestGpioIRQ(keyInitInfo->ulKeyId, prvGpioKeyHandler,
				IRQF_TRIGGER_BOTH);
		if (!xGpioGetValue(GPIOW_6)) {
			xHeadKey->keyState = DOWN;
			printf("checked gpio is pressed, so init key status to down\n");
		} else {
			printf("checked gpio is not pressed, enter pmic idle mode\n");
			setPmicToIdleMode();
		}
	}
}

void vGpioKeyDisable(void)
{
	struct xOneGpioKeyInfo *xPassBtn = xHeadKey;
	struct xKeyInitInfo *keyInitInfo;

	for (xPassBtn = xHeadKey; xPassBtn != NULL;
						xPassBtn = xPassBtn->xNext) {
		keyInitInfo = &(xPassBtn->gpioKeyInfo->keyInitInfo);

		vFreeGpioIRQ(keyInitInfo->ulKeyId);
	}
}

int vGpioKeyIsEmpty(void)
{
	return (!xHeadKey);
}
