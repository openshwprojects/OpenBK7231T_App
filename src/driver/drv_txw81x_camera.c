#include "../new_common.h"
#include "../new_pins.h"
#include "../new_cfg.h"
// Commands register, execution API and cmd tokenizer
#include "../cmnds/cmd_public.h"
#include "../cmnds/cmd_local.h"
#include "../logging/logging.h"

#if PLATFORM_TXW81X

#include "sys_config.h"
#include "typesdef.h"
#include "osal/work.h"
#include "lib/skb/skbpool.h"
#include "lib/syscfg/syscfg.h"
#include "syscfg.h"
#include "lib/net/eloop/eloop.h"
#include "lib/video/dvp/jpeg/jpg.h"
#include "project_config.h"
#include "../libraries/obktime/obktime.h"	// for time functions
#include "hal/i2c.h"

// The already-open I2C handle the sensor driver (sdk/lib/video/dvp/cmos_sensor/csi_v2.c)
// uses, left pointed at whichever sensor sensorAutoCheck() matched at boot. Reusing it here
// lets us poke sensor registers live over the console, without a rebuild/reflash cycle for
// every value tried during tuning.
extern struct i2c_device *iic_test;
extern struct vpp_device* vpp_test;
extern void csi_set_swap_d5_d6(uint8 enable);

extern struct vpp_device* vpp_test;
bool isStarted = false;
bool showTimestamp = false;
extern time_t g_ntpTime;
extern void set_time_watermark(uint16 year, uint16 month, uint16 day, uint16 hour, uint16 min, uint16 sec);
int dvp_scl = PC_2;
int dvp_sda = PC_3;

uint8 vcam_en()
{
	uint8 ret = TRUE;
#if VCAM_EN
	pmu_vcam_dis();
	os_sleep_ms(1);
	pmu_set_vcam_vol(VCAM_VOL_2V80);
	pmu_vcam_lc_en();
	pmu_vcam_oc_detect_dis();
	pmu_vcam_oc_int_dis();
	pmu_vcam_discharge_dis();
	pmu_vcam_pg_dis();
#ifdef VCAM_33
	pmu_set_vcam_vol(VCAM_VOL_3V25);
	pmu_vcam_en();
	os_sleep_ms(1);
	pmu_vcam_pg_en();
#else
	pmu_vcam_en();
	os_sleep_ms(1);
#endif    
	//    sys_reset_pending_clr();
	pmu_vcam_lc_dis();
#ifndef VCAM_33
	pmu_vcam_oc_detect_en();
#endif
	if(PMU_VCAM_OC_PENDING)
	{
		return FALSE;
	}
	pmu_vcam_oc_detect_dis();
	pmu_vcam_oc_int_dis();
	pmu_lvd_oe_en();
#endif
	return ret;
}

void CMD_ShowTimestamp(const void* context, const char* cmd, const char* args, int cmdFlags)
{
	Tokenizer_TokenizeString(args, 0);
	showTimestamp = Tokenizer_GetArgInteger(0) > 0 ? 1 : 0;
	vpp_set_watermark0_enable(vpp_test, showTimestamp);
}

void CMD_CamSetReg(const void* context, const char* cmd, const char* args, int cmdFlags)
{
	uint8 reg, val;
	int32 ret;

	if (!iic_test) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "CamSetReg: iic_test is NULL");
		return;
	}
	Tokenizer_TokenizeString(args, 0);
	if (Tokenizer_GetArgsCount() < 2) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "CamSetReg: usage CamSetReg <reg> <value>, e.g. CamSetReg 0x86 0x30");
		return;
	}
	reg = (uint8)Tokenizer_GetArgInteger(0);
	val = (uint8)Tokenizer_GetArgInteger(1);

	ret = i2c_write(iic_test, (int8*)&reg, 1, (int8*)&val, 1);
	ADDLOG_INFO(LOG_FEATURE_CMD, "CamSetReg: wrote 0x%02x = 0x%02x (ret=%d)", reg, val, ret);
}

void CMD_CamGetReg(const void* context, const char* cmd, const char* args, int cmdFlags)
{
	uint8 reg, val = 0;
	int32 ret;

	if (!iic_test) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "CamGetReg: iic_test is NULL");
		return;
	}
	Tokenizer_TokenizeString(args, 0);
	if (Tokenizer_GetArgsCount() < 1) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "CamGetReg: usage CamGetReg <reg>, e.g. CamGetReg 0x86");
		return;
	}
	reg = (uint8)Tokenizer_GetArgInteger(0);

	ret = i2c_read(iic_test, (int8*)&reg, 1, (int8*)&val, 1);
	ADDLOG_INFO(LOG_FEATURE_CMD, "CamGetReg: 0x%02x = 0x%02x (ret=%d)", reg, val, ret);
}

void CMD_TXWCAM_SwapD5D6(const void* context, const char* cmd, const char* args, int cmdFlags)
{
	uint8 enable;

	Tokenizer_TokenizeString(args, 0);
	if (Tokenizer_GetArgsCount() < 1) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "TXWCAM_SwapD5D6: usage TXWCAM_SwapD5D6 <0|1>");
		return;
	}
	enable = Tokenizer_GetArgInteger(0) > 0 ? 1 : 0;
	csi_set_swap_d5_d6(enable);
	ADDLOG_INFO(LOG_FEATURE_CMD, "TXWCAM_SwapD5D6: %s", enable ? "ON (swapped)" : "OFF (normal)");
}

void TXW_Cam_Init(void)
{
	if(!isStarted)
	{
		dvp_scl = PIN_FindPinIndexForRole(IOR_SOFT_SCL, dvp_scl);
		dvp_sda = PIN_FindPinIndexForRole(IOR_SOFT_SDA, dvp_sda);
		uint32_t buf_size = Tokenizer_GetArgIntegerDefault(1, 60 * 1000);
		uint8 vcam;
		vcam = vcam_en();
		void* custom_buf = (void*)os_malloc(buf_size);
		custom_mem_init(custom_buf, buf_size);
		print_custom_sram();
		stream_work_queue_start();
		jpg_cfg(HG_JPG0_DEVID, VPP_DATA0);
		bool csi_ret;
		bool csi_cfg();
		csi_ret = csi_cfg();
		bool csi_open();
		if(csi_ret)
			csi_open();
		audio_adc_init();
		spook_init();
	}
	isStarted = true;

	//cmddetail:{"name":"CAM_Show_Timestamp","args":"CMD_ShowTimestamp",
	//cmddetail:"descr":"",
	//cmddetail:"fn":"CMD_ShowTimestamp","file":"driver/drv_txw81x_camera.c","requires":"NTP",
	//cmddetail:"examples":"CAM_Show_Timestamp 1"}
	CMD_RegisterCommand("CAM_Show_Timestamp", CMD_ShowTimestamp, NULL);

	//cmddetail:{"name":"CamSetReg","args":"[Register][Value]",
	//cmddetail:"descr":"Writes a single byte directly to the active camera sensor's I2C register, live, for tuning without a rebuild/reflash cycle. Both args accept hex (0x..) or decimal.",
	//cmddetail:"fn":"CMD_CamSetReg","file":"driver/drv_txw81x_camera.c","requires":"",
	//cmddetail:"examples":"CamSetReg 0x86 0x30"}
	CMD_RegisterCommand("CamSetReg", CMD_CamSetReg, NULL);

	//cmddetail:{"name":"CamGetReg","args":"[Register]",
	//cmddetail:"descr":"Reads back a single byte from the active camera sensor's I2C register and prints it to the log.",
	//cmddetail:"fn":"CMD_CamGetReg","file":"driver/drv_txw81x_camera.c","requires":"",
	//cmddetail:"examples":"CamGetReg 0x86"}
	CMD_RegisterCommand("CamGetReg", CMD_CamGetReg, NULL);

	//cmddetail:{"name":"TXWCAM_SwapD5D6","args":"[0|1]",
	//cmddetail:"descr":"Swaps DVP data lines D5 and D6 in hardware (TXW81x BIT(16) of DVP CON) for boards with crossed D5/D6 PCB traces.",
	//cmddetail:"fn":"CMD_TXWCAM_SwapD5D6","file":"driver/drv_txw81x_camera.c","requires":"",
	//cmddetail:"examples":"TXWCAM_SwapD5D6 1"}
	CMD_RegisterCommand("TXWCAM_SwapD5D6", CMD_TXWCAM_SwapD5D6, NULL);;
}

void TXW_Cam_RunEverySecond(void)
{
	if(showTimestamp)
	{
/*
		struct tm* ltm = gmtime(&g_ntpTime);
		set_time_watermark(ltm->tm_year + 1900, ltm->tm_mon + 1, ltm->tm_mday, ltm->tm_hour, ltm->tm_min, ltm->tm_sec);
*/
		TimeComponents tc;
		tc=calculateComponents(TIME_GetCurrentTime());
		set_time_watermark(tc.year, tc.month, tc.day, tc.hour, tc.minute, tc.second);

	}
}

#endif
