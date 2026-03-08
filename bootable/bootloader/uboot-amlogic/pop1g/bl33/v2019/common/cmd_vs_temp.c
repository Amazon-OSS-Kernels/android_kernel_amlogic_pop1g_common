/* copyright (C) 2022 Amazon
 *
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.

 */

#include <common.h>
#include <asm/io.h>
#include <asm/arch/efuse.h>
#include <command.h>
#include <asm/arch/secure_apb.h>
#include <adc.h>

#ifndef INT32
typedef int INT32;
typedef unsigned int UINT32;
typedef short INT16;
#endif

#define ENV_SARADC_VALUE "saradc_val"

#define DMF 1000
#define NUM_BTS_SENSORS 4
#define NUM_VS 4

#define THERMAL_MAX 99000
#define NORMAL_MAX 60000

#define STICKY0_REG (0xfe010000 + (0xb1 <<2))
#define LCR_THERMAL_SHUTDOWN_MASK 0x7F0000

int offset[NUM_VS][NUM_BTS_SENSORS] =  {{94800, 8650, 40200, 46000},     //bottom
					{67000, -21700, 67000, 58500},   //back
					{67000, -25800, 67000, -10500},  //top
					{67000, -26000, 67000, -8220}};  //virtual
int alpha[NUM_VS][NUM_BTS_SENSORS]  =  {{10, 807, 935, 700},
					{0, 14, 417, 217},
					{0, 679, 417, 1},
					{0, 84, 417, 29}};
int weight[NUM_VS][NUM_BTS_SENSORS] =  {{-302, 637, 304, 236},
					{0, 592, 0, 21},
					{0, 308, 0, 344},
					{0, 302, 0, 325}};
long off_temp[NUM_VS][NUM_BTS_SENSORS] = {{0, 0, 0, 0},
					  {0, 0, 0, 0},
					  {0, 0, 0, 0},
					  {0, 0, 0, 0}};
int threshold_temp[NUM_VS] = {55000, 55000, 55000, 55000};

#define AUX_IN1_NTC (1)
#define AUX_IN2_NTC (2)
#define AUX_IN3_NTC (3)
#define AUX_IN4_NTC (4)

static int ntc_bts_read_temp(int i);

typedef struct{
    INT32 BTS_Temp;
    INT32 TemperatureR;
}BTS_TEMPERATURE;

#define AUX_CHANNEL_NUM 4

#define SARADC_VALUE "saradc_val"


/*
 *=====================================================================================
 *
 * function: get_zone_temperature
 * Description: This return current virtual sensor temperature
 * parameter: NONE
 *=====================================================================================
 */
UINT32 get_zone_temperature(int zone_index, int *zone_temp)
{
	int  i;
	long tempv = 0, temp = 0;

	for (i = 0; i < NUM_BTS_SENSORS; i++)
	{
		temp = ntc_bts_read_temp(i);
		//printf("%s:%d - %d: off_temp = %d, temp=%d\n", __func__, zone_index, i, off_temp[zone_index][i], temp);

		if (off_temp[zone_index][i] == 0)
			off_temp[zone_index][i] = temp - offset[zone_index][i];
		else
		{
			off_temp[zone_index][i] = alpha[zone_index][i] * (temp - offset[zone_index][i]) +
					(DMF - alpha[zone_index][i]) * off_temp[zone_index][i];
			off_temp[zone_index][i] /= DMF;
		}
		tempv += (weight[zone_index][i] * off_temp[zone_index][i]) / DMF;
	}

	*zone_temp = tempv;

	return 0;
}

 /*
 * Get the Virtual Sensor Temperature as per sensor to zone binding.
 */
static bool check_zones(void)
{
	bool ret;
	int i;
	int zone_temp;

	for (i = 0; i < NUM_VS; i++) {
		ret = get_zone_temperature(i, &zone_temp);
		//printf("----> zone_temp is %d\n", zone_temp);
		if (zone_temp >= threshold_temp[i]) {
			//printf("temp for zone %d is %d which is larger than the threshold of %d\n",
			//	i, zone_temp, threshold_temp[i]);
			return true;
		}
	}
	return false;
}

UINT32 check_device_hot(void)
{
	UINT32 reason = 0;

	env_set("is_device_hot", " ");

	reason = (readl(STICKY0_REG) & LCR_THERMAL_SHUTDOWN_MASK);
	if (!reason) {
		env_set("is_device_hot", "false");
		//return;
	}
	env_set("is_device_hot", check_zones() == true ? "true" : "false" );
}

struct ntc_ts_bts_channel_param {
	int g_RAP_pull_up_R;
	int g_TAP_over_critical_low;
	int g_RAP_pull_up_voltage;
	int g_RAP_ntc_table;
	int g_RAP_ADC_channel;
	int g_AP_TemperatureR;
	char *channelName;
};

static struct ntc_ts_bts_channel_param bts_channel_param[AUX_CHANNEL_NUM] =
{
	{
		100000, //pull up resister
		4397119, //base on 100K NTC temp default value -40 deg
		1800, //1.8V ,pull up voltage
		1,  //default is //NTCG104EF104F(100K)
		AUX_IN1_NTC,
		0,
		"ntcts_bts1"
	},
	{
		100000, //pull up resister
		4397119, //base on 100K NTC temp default value -40 deg
		1800, //1.8V ,pull up voltage
		1,  //default is //NTCG104EF104F(100K)
		AUX_IN2_NTC,
		0,
		"ntcts_bts2"
	},
	{
		100000, //pull up resister
		4397119, //base on 100K NTC temp default value -40 deg
		1800, //1.8V ,pull up voltage
		1,  //default is //NTCG104EF104F(100K)
		AUX_IN3_NTC,
		0,
		"ntcts_bts3"
	},
	{
		100000, //pull up resister
		4397119, //base on 100K NTC temp default value -40 deg
		1800, //1.8V ,pull up voltage
		1,  //default is //NTCG104EF104F(100K)
		AUX_IN4_NTC,
		0,
		"ntcts_bts4"
	},
};

static BTS_TEMPERATURE BTS_Temperature_Table[] = {
	{0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	{0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	{0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	{0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	{0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	{0,0}, {0,0}, {0,0}, {0,0}, {0,0},
	{0,0}, {0,0}, {0,0}, {0,0}
};

/*NCPXXWF104(100K)*/
BTS_TEMPERATURE BTS_Temperature_Table1[] = {
	{-40,4397119}, {-35,3088599}, {-30,2197225}, {-25,1581881}, {-20,1151037},
	{-15,846579},  {-10,628988},  { -5,471632},  {  0,357012},  {  5,272500},
	{ 10,209710},  { 15,162651},  { 20,127080},  { 25,100000},/*100K*/ { 30,79222},
	{ 35,63167},   { 40,50677},   { 45,40904},   { 50,33195},   { 55,27091},
	{ 60,22224},   { 65,18323},   { 70,15184},   { 75,12635},   { 80,10566},
	{ 85, 8873},   { 90, 7481},   { 95, 6337},   { 100,5384},   { 105,4594},
	{ 110,3934},   { 115,3380},   { 120,2916},   { 125,2522}
};

/* =========== bts temp read ========== */

/* convert register to temperature  */
static INT16 ntc_bts_thermistor_conver_temp(INT32 Res)
{
	int i=0;
	int asize=0;
	INT32 RES1=0,RES2=0;
	INT32 TAP_Value=-200,TMP1=0,TMP2=0;

	asize = (sizeof(BTS_Temperature_Table)/sizeof(BTS_TEMPERATURE));
	if(Res >= BTS_Temperature_Table[0].TemperatureR)
	{
		TAP_Value = -40; /* min */
	}
	else if(Res <= BTS_Temperature_Table[asize-1].TemperatureR)
	{
		TAP_Value = 125; /* max */
	}
	else
	{
		RES1 = BTS_Temperature_Table[0].TemperatureR;
		TMP1 = BTS_Temperature_Table[0].BTS_Temp;

		for(i=0; i < asize; i++)
		{
			if(Res >= BTS_Temperature_Table[i].TemperatureR)
			{
				RES2 = BTS_Temperature_Table[i].TemperatureR;
				TMP2 = BTS_Temperature_Table[i].BTS_Temp;
				break;
			}
			else
			{
				RES1 = BTS_Temperature_Table[i].TemperatureR;
				TMP1 = BTS_Temperature_Table[i].BTS_Temp;
			}
		}
		TAP_Value = (((Res-RES2)*TMP1)+((RES1-Res)*TMP2))/(RES1-RES2);
	}

	return TAP_Value;
}


/* convert ADC_AP_temp_volt to register */
/* Volt to Temp formula same with 6589  */
static INT16 saradc_volt_to_temp(int index, UINT32 dwVolt)
{
    INT32 TRes;
    INT32 dwVCriAP = 0;
    INT32 BTS_TMP = -100;

    /* SW workaround-----------------------------------------------------
      dwVCriAP = (TAP_OVER_CRITICAL_LOW * 1800) / (TAP_OVER_CRITICAL_LOW + 39000);
      dwVCriAP = (TAP_OVER_CRITICAL_LOW * RAP_PULL_UP_VOLT) / (TAP_OVER_CRITICAL_LOW + RAP_PULL_UP_R);
    */
    dwVCriAP = (bts_channel_param[index].g_TAP_over_critical_low * bts_channel_param[index].g_RAP_pull_up_voltage) / 
    			(bts_channel_param[index].g_TAP_over_critical_low + bts_channel_param[index].g_RAP_pull_up_R);

    if(dwVolt > dwVCriAP)
    {
        TRes = bts_channel_param[index].g_TAP_over_critical_low;
    }
    else
    {
        TRes = (bts_channel_param[index].g_RAP_pull_up_R*dwVolt) / (bts_channel_param[index].g_RAP_pull_up_voltage-dwVolt);
    }

    bts_channel_param[index].g_AP_TemperatureR = TRes;

    /* convert resistance to temperature */
    BTS_TMP = ntc_bts_thermistor_conver_temp(TRes);

    return BTS_TMP;
}

static int get_hw_bts_temp(int index)
{

	int ret = 0, i, ret_value = 0, ret_temp = 0, output;
	int times=2, Channel = bts_channel_param[index].g_RAP_ADC_channel;
	int v_pullup = bts_channel_param[index].g_RAP_pull_up_voltage;
	int adc_range = 1024; /*10bit*/
	static int valid_temp;
	char str[128];

	i = times;
	sprintf(str, "saradc open %d ",Channel);
	run_command(str, 0);
	while (i--)
	{
		run_command("saradc getval", 0);
		//ret_temp = (int)simple_strtoul(getenv(ENV_SARADC_VALUE), NULL, 0);
		adc_channel_single_shot_mode("adc", ADC_MODE_AVERAGE,
					   Channel, &ret_temp);

		if (ret_temp > 0) //FIXME
		{
			valid_temp = ret_temp;
			ret += ret_temp;
			//printf("[thermal_auxadc_get_data]: ret_temp=%d\n",ret_temp);
			break;
		}
		run_command("sleep 1", 0);
	}

	if(ret == 0)
	{
		printf("SARADC channel %d reading error\n",Channel );
	}

	/* Convert ADC reading(0-1024) to voltage */
	ret = ret*v_pullup/adc_range;
	//printf("Channel = %d\n", Channel);
	//printf("saradc reading 0x%x, output mV = %d\n",ret_temp, ret);
	output = saradc_volt_to_temp(index, ret);
	//printf("BTS output temperature = %d\n",output);

	return output;
}

int ntc_bts_get_hw_temp(int index)
{
	int t_ret=0;

	/* get HW AP temp (TSAP)
	   cat /sys/class/power_supply/AP/AP_temp
	*/
	t_ret = get_hw_bts_temp(index);
	t_ret = t_ret * 1000;

	if (t_ret > 60000) {/* abnormal high temp */
		printf("[Power/BTS_Thermal] abnormal T_AP=%d\n", t_ret);
	}
	if (t_ret < -1000) {/* abnormal low temp */
		printf("[Power/BTS_Thermal] abnormal T_AP=%d\n", t_ret);
	}

	//printf("[ntcts_bts_get_hw_temp] T_AP, %d\n", t_ret);
	return t_ret;
}

/* ========= bts table/tzbts_param handling =========== */

void ntc_bts_copy_table(BTS_TEMPERATURE *des,BTS_TEMPERATURE *src)
{
	int i=0;
	int j=0;

	j = (sizeof(BTS_Temperature_Table)/sizeof(BTS_TEMPERATURE));
	for(i=0; i<j; i++)
	{
		des[i] = src[i];
	}
}

void ntc_bts_prepare_table(int table_num)
{
	//printf("Thermal %s with %d\n", __func__, table_num);

	switch(table_num)
	{
		case 1://NCPXXWF104
			ntc_bts_copy_table(BTS_Temperature_Table,BTS_Temperature_Table1);
			break;

		default://NCPXXWF104
			ntc_bts_copy_table(BTS_Temperature_Table,BTS_Temperature_Table1);
			break;
	}
}

static int ntc_bts_read_temp(int i)
{
	if (i >= AUX_CHANNEL_NUM)
		return -127000;

	ntc_bts_prepare_table(bts_channel_param[i].g_RAP_ntc_table);

	return ntc_bts_get_hw_temp(i);
}



U_BOOT_CMD(
	read_vs_temp,	1,	0,	check_device_hot,
	"Thermal Virtual temp-system",
	"read_vs pos"
)
