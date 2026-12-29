#ifdef PLATFORM_ECR6600

#include "../hal_generic.h"
#include "../../logging/logging.h"
#include "os/oshal.h"
#include "hal_system.h"
#include "hal_wdt.h"
#include "wdt.h"
#include "psm_mode_ctrl.h"
#include "psm_system.h"
#include "psm_user.h"
#include "rtc.h"
#include "system_wifi.h"

#define ECR6600_DEEPSLEEP_PREPARE_DELAY_MS       500U
#define ECR6600_DEEPSLEEP_DISCONNECT_TIMEOUT_MS 3000U
#define ECR6600_DEEPSLEEP_POLL_MS                  20U
#define ECR6600_DEEPSLEEP_SETTLE_MS               200U
#define ECR6600_DEEPSLEEP_TASK_STACK_SIZE        4096
#define ECR6600_DEEPSLEEP_TASK_PRIORITY             4

static volatile bool g_ecr6600DeepSleepPending;
static unsigned int g_ecr6600DeepSleepSeconds;

/* Exported by the current PSM library, but missing from its public headers. */
extern int psm_clear_pcu_isr(void);

static void __attribute__((noinline, section(".ilm_text_pm"))) ECR6600_EnterDeepSleep(void)
{
	psm_enter_sleep(DEEP_SLEEP);

	/* XIP may still be unavailable if the SDK sleep primitive returns. */
	drv_wdt_chip_reset();
	for (;;) {
	}
}

static void ECR6600_DeepSleepTask(void *arg)
{
	unsigned int waitedMS = 0;
	unsigned int sleepSeconds = g_ecr6600DeepSleepSeconds;
	wifi_status_e wifiStatus;
	bool disconnectedByTask = false;

	(void)arg;
	os_msleep(ECR6600_DEEPSLEEP_PREPARE_DELAY_MS);

	wifiStatus = wifi_get_sta_status();
	if (wifiStatus != STA_STATUS_STOP) {
		ADDLOG_INFO(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: requesting WiFi disconnect (status %u)",
			(unsigned int)wifiStatus);
		if (wifi_disconnect() != SYS_OK) {
			ADDLOG_ERROR(LOG_FEATURE_CMD,
				"ECR6600 deep sleep: failed to queue WiFi disconnect");
			goto abort;
		}
		disconnectedByTask = true;
	}

	do {
		wifiStatus = wifi_get_sta_status();
		if (wifiStatus == STA_STATUS_STOP || wifiStatus == STA_STATUS_DISCON) {
			break;
		}
		os_msleep(ECR6600_DEEPSLEEP_POLL_MS);
		waitedMS += ECR6600_DEEPSLEEP_POLL_MS;
	} while (waitedMS < ECR6600_DEEPSLEEP_DISCONNECT_TIMEOUT_MS);

	if (wifiStatus != STA_STATUS_STOP && wifiStatus != STA_STATUS_DISCON) {
		ADDLOG_ERROR(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: WiFi did not disconnect after %u ms "
			"(status=%u); aborting",
			waitedMS, (unsigned int)wifiStatus);
		goto abort;
	}

	os_msleep(ECR6600_DEEPSLEEP_SETTLE_MS);
	wifiStatus = wifi_get_sta_status();
	if (wifiStatus != STA_STATUS_STOP && wifiStatus != STA_STATUS_DISCON) {
		ADDLOG_ERROR(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: WiFi reconnected during preparation; aborting");
		goto abort;
	}

	if (!psm_check_single_device_idle(PSM_DEVICE_WIFI_AP) ||
		!psm_check_single_device_idle(PSM_DEVICE_BLE)) {
		ADDLOG_ERROR(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: AP or BLE PSM user is still busy; aborting");
		goto abort;
	}
	/* The SDK enables GPIO17 as a wake source by default. */
	if (!psm_wakeup_gpio_conf(GPIO_NUM_17, 0)) {
		ADDLOG_ERROR(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: failed to disable default GPIO17 wake");
		goto abort;
	}
	psm_wake_clear_trigger_level();
	psm_set_wifi_status(PSM_OFF_LINE);
	/* The SDK can leave STA marked active after disable_network. */
	psm_set_device_status(PSM_DEVICE_WIFI_STA, PSM_DEVICE_STATUS_IDLE);

	{
		unsigned int rtcTicks = sleepSeconds * 32768U;
		unsigned int rtcAlarm;

		ADDLOG_INFO(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: disconnected after %u ms; "
			"arming %u seconds (%u RTC ticks)",
			waitedMS, sleepSeconds, rtcTicks);
		os_msleep(50);
		psm_clear_pcu_isr();
		rtcAlarm = drv_rtc_set_alarm_relative(rtcTicks);
		ADDLOG_INFO(LOG_FEATURE_CMD,
			"ECR6600 deep sleep: RTC alarm armed (0x%08X); entering sleep",
			rtcAlarm);
		/* Allow the alarm log and a concurrent status line to drain at 115200. */
		os_msleep(50);
		ECR6600_EnterDeepSleep();
	}

abort:
	if (disconnectedByTask) {
		wifi_config_commit(STATION_IF);
	}
	g_ecr6600DeepSleepPending = false;
	os_task_delete(os_task_get_running_handle());
}

int HAL_ECR6600_ScheduleDeepSleep(unsigned int sleepSeconds)
{
	int taskHandle;

	os_scheduler_lock();
	if (g_ecr6600DeepSleepPending) {
		os_scheduler_unlock();
		return 0;
	}
	g_ecr6600DeepSleepPending = true;
	g_ecr6600DeepSleepSeconds = sleepSeconds;
	os_scheduler_unlock();

	taskHandle = os_task_create("obk_deepsleep",
		ECR6600_DEEPSLEEP_TASK_PRIORITY,
		ECR6600_DEEPSLEEP_TASK_STACK_SIZE,
		ECR6600_DeepSleepTask,
		NULL);
	if (taskHandle < 0) {
		g_ecr6600DeepSleepPending = false;
		return 0;
	}
	return 1;
}

void HAL_RebootModule()
{
	hal_system_reset(RST_TYPE_SOFTWARE_REBOOT);
}

void HAL_Delay_us(int delay)
{
	os_usdelay(delay);
}

void HAL_Configure_WDT()
{
	unsigned int effect_time = 0;
	hal_wdt_init(10000, &effect_time);
	hal_wdt_start();
}

void HAL_Run_WDT()
{
	hal_wdt_feed();
}

#endif // PLATFORM_ECR6600
