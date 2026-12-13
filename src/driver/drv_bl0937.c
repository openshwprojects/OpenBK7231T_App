// HLW8012 aka BL0937
#include "drv_bl0937.h"
#include "../obk_config.h"
#include "../hal/hal_pins.h"
#include "../new_pins.h"

#if ENABLE_DRIVER_BL0937

//dummy
#include <math.h>

#include "../cmnds/cmd_public.h"
#include "../hal/hal_pins.h"
#include "../logging/logging.h"
#include "../new_cfg.h"
#include "../new_pins.h"
#include "drv_bl_shared.h"
#include "drv_pwrCal.h"
#include "drv_uart.h"

#if PLATFORM_LN882H
// The LN882H SDK macros form a single block. Preserve unmasked metering here.
#undef GLOBAL_INT_DECLARATION
#undef GLOBAL_INT_DISABLE
#undef GLOBAL_INT_RESTORE
#define GLOBAL_INT_DECLARATION()
#define GLOBAL_INT_DISABLE()
#define GLOBAL_INT_RESTORE()
#endif

#define DEFAULT_VOLTAGE_CAL 0.13253012048f
#define DEFAULT_CURRENT_CAL 0.0118577075f
#define DEFAULT_POWER_CAL 1.5f

// Those can be set by Web page pins configurator
// The below are default values for Mycket smart socket
int GPIO_HLW_SEL = 24; // pwm4
bool g_invertSEL = false;
int GPIO_HLW_CF = 7;
int GPIO_HLW_CF1 = 8;

bool g_sel = true;
uint32_t res_v = 0;
uint32_t res_c = 0;
uint32_t res_p = 0;
float BL0937_PMAX = 3680.0f;
float last_p = 0.0f;

volatile uint32_t g_vc_pulses = 0;
volatile uint32_t g_p_pulses = 0;
static portTickType pulseStamp;
// Each retained CF1 count belongs to its own completed selector window.
// A zero duration means that channel has not been sampled since pin setup.
static portTickType voltageTicks;
static portTickType currentTicks;


void HlwCf1Interrupt(int pinNum)
{
	g_vc_pulses++;
}
void HlwCfInterrupt(int pinNum)
{
	g_p_pulses++;
}

commandResult_t BL0937_PowerMax(const void* context, const char* cmd, const char* args, int cmdFlags)
{
	float maxPower;

	if(args == 0 || *args == 0)
	{
		addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, "This command needs one argument");
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}
	maxPower = atof(args);
	if((maxPower > 200.0) && (maxPower < 7200.0f))
	{
		BL0937_PMAX = maxPower;
		// UPDATE: now they are automatically saved
		CFG_SetPowerMeasurementCalibrationFloat(CFG_OBK_POWER_MAX, BL0937_PMAX);
		{
			char dbg[128];
			snprintf(dbg, sizeof(dbg), "PowerMax: set max to %f\n", BL0937_PMAX);
			addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, dbg);
		}
	}
	return CMD_RES_OK;
}

void BL0937_Shutdown_Pins()
{
	HAL_DetachInterrupt(GPIO_HLW_CF);
	HAL_DetachInterrupt(GPIO_HLW_CF1);
}

void BL0937_Init_Pins()
{
	int tmp;

	// if not found, this will return the already set value
	tmp = PIN_FindPinIndexForRole(IOR_BL0937_SEL_n, -1);
	if(tmp != -1)
	{
		g_invertSEL = true;
		GPIO_HLW_SEL = tmp;
	}
	else
	{
		g_invertSEL = false;
		GPIO_HLW_SEL = PIN_FindPinIndexForRole(IOR_BL0937_SEL, GPIO_HLW_SEL);
	}
	GPIO_HLW_CF = PIN_FindPinIndexForRole(IOR_BL0937_CF, GPIO_HLW_CF);
	GPIO_HLW_CF1 = PIN_FindPinIndexForRole(IOR_BL0937_CF1, GPIO_HLW_CF1);

	BL0937_PMAX = CFG_GetPowerMeasurementCalibrationFloat(CFG_OBK_POWER_MAX, BL0937_PMAX);

	HAL_PIN_Setup_Output(GPIO_HLW_SEL);
	HAL_PIN_SetOutputValue(GPIO_HLW_SEL, g_sel);

	HAL_PIN_Setup_Input_Pullup(GPIO_HLW_CF1);
	HAL_PIN_Setup_Input_Pullup(GPIO_HLW_CF);

	HAL_AttachInterrupt(GPIO_HLW_CF, INTERRUPT_FALLING, HlwCfInterrupt);
	HAL_AttachInterrupt(GPIO_HLW_CF1, INTERRUPT_FALLING, HlwCf1Interrupt);

	GLOBAL_INT_DECLARATION();
	GLOBAL_INT_DISABLE();
	g_vc_pulses = 0;
	g_p_pulses = 0;
	res_v = res_c = res_p = 0;
	voltageTicks = currentTicks = 0;
	last_p = 0.0f;
	PwrCal_ResetSamples();
	pulseStamp = xTaskGetTickCount();
	GLOBAL_INT_RESTORE();
}

void BL0937_Init(void)
{
	BL_Shared_Init();

	PwrCal_Init(PWR_CAL_MULTIPLY, DEFAULT_VOLTAGE_CAL, DEFAULT_CURRENT_CAL,
		DEFAULT_POWER_CAL);

	//cmddetail:{"name":"PowerMax","args":"[MaxPowerInW]",
	//cmddetail:"descr":"Sets the maximum power limit for BL measurement used to filter incorrect values",
	//cmddetail:"fn":"BL0937_PowerMax","file":"driver/drv_bl0937.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("PowerMax", BL0937_PowerMax, NULL);

	BL0937_Init_Pins();
}

// Keep one copy of the conversion in the tight ESP32-C3 2 MB image.
#if defined(__GNUC__) && defined(CONFIG_IDF_TARGET_ESP32C3) && defined(OBK_VARIANT) && OBK_VARIANT == 1
__attribute__((noinline))
#endif
static float BL0937_PulseRate(uint32_t pulses, portTickType ticks)
{
	if(ticks == 0)
		return 0.0f;
	return (float)pulses * (1000.0f / (float)portTICK_PERIOD_MS) / (float)ticks;
}

void BL0937_RunEverySecond(void)
{
	float final_v;
	float final_c;
	float final_p;
	float voltageHz;
	float currentHz;
	float powerHz;
	bool bNeedRestart;
	portTickType ticksElapsed;
	portTickType xPassedTicks;

	bNeedRestart = GPIO_HLW_SEL != PIN_FindPinIndexForRole(
		g_invertSEL ? IOR_BL0937_SEL_n : IOR_BL0937_SEL, GPIO_HLW_SEL);
	if(GPIO_HLW_CF != PIN_FindPinIndexForRole(IOR_BL0937_CF, GPIO_HLW_CF))
	{
		bNeedRestart = true;
	}
	if(GPIO_HLW_CF1 != PIN_FindPinIndexForRole(IOR_BL0937_CF1, GPIO_HLW_CF1))
	{
		bNeedRestart = true;
	}


	GLOBAL_INT_DECLARATION();
	GLOBAL_INT_DISABLE();

#if 1
	if(bNeedRestart)
	{
		addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, "BL0937 pin change");

		BL0937_Shutdown_Pins();
		BL0937_Init_Pins();
		GLOBAL_INT_RESTORE();
		return;
	}


#endif
	// Use the counter boundary, before IRQ restoration can delay this task.
	xPassedTicks = xTaskGetTickCount();
	ticksElapsed = (portTickType)(xPassedTicks - pulseStamp);
	if(ticksElapsed == 0)
	{
		// A timer catch-up callback may run within the same RTOS tick. Keep
		// its pulses and selector state for the next measurable window.
		GLOBAL_INT_RESTORE();
		return;
	}
	if(g_sel != g_invertSEL)
	{
		res_v = g_vc_pulses;
		voltageTicks = ticksElapsed;
	}
	else
	{
		res_c = g_vc_pulses;
		currentTicks = ticksElapsed;
	}
	g_sel = !g_sel;
	HAL_PIN_SetOutputValue(GPIO_HLW_SEL, g_sel);
	g_vc_pulses = 0;

	res_p = g_p_pulses;
	g_p_pulses = 0;
	pulseStamp = xPassedTicks;
	GLOBAL_INT_RESTORE();
	//addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER,"Voltage pulses %i, current %i, power %i", res_v, res_c, res_p);

	// Normalize before calibration so calibration commands see the same
	// pulse frequency as the displayed reading, including fractional Hz.
	voltageHz = BL0937_PulseRate(res_v, voltageTicks);
	currentHz = BL0937_PulseRate(res_c, currentTicks);
	powerHz = BL0937_PulseRate(res_p, ticksElapsed);
	PwrCal_ScaleFloat(voltageHz, currentHz, powerHz, &final_v, &final_c, &final_p);

	/* Keep the last finite power for an invalid or out-of-range sample. */
	bool overPowerMax = final_p > BL0937_PMAX;
	if(overPowerMax || !isfinite(final_p))
	{
		if(!isfinite(last_p))
			last_p = 0.0f;
		if(overPowerMax)
		{
			addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER,
				"PowerMax %f > %f, keep %f\n",
				final_p, BL0937_PMAX, last_p);
		}
		final_p = last_p;
	}
	else
	{
		last_p = final_p;
	}
#if 0
	{
		char dbg[128];
		snprintf(dbg, sizeof(dbg), "Voltage %f, current %f, power %f\n", final_v, final_c, final_p);
		addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, dbg);
	}
#endif
	if(!isfinite(final_v) || !isfinite(final_c))
		return;
	BL_ProcessUpdate(final_v, final_c, final_p, NAN, NAN);
}

// close ENABLE_DRIVER_BL0937
#endif

