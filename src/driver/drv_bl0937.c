// HLW8012 aka BL0937
#include "drv_bl0937.h"
#include "../obk_config.h"
#include "../hal/hal_pins.h"
#include "../new_pins.h"

#if ENABLE_DRIVER_BL0937

#include <math.h>

#include "../cmnds/cmd_public.h"
#include "../logging/logging.h"
#include "../new_cfg.h"
#include "drv_bl_shared.h"
#include "drv_pwrCal.h"
#include "drv_uart.h"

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

// Only the respective ISR writes each aligned 32-bit counter. Unsigned
// differences preserve edges arriving after a read, including across wrap.
volatile uint32_t g_vc_pulses = 0;
volatile uint32_t g_p_pulses = 0;

typedef struct {
	portTickType tick;
	uint32_t cf;
	uint32_t cf1;
} bl0937_sample_t;

static bl0937_sample_t previous;
static portTickType cf1Start;
static bool pinsReady;
static bool haveStart;
static bool haveCF1Start;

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

// A task switch between the tick and counter reads must not extend only
// the numerator. Defer a repeatedly interrupted read to the next callback.
static bool BL0937_Snapshot(bl0937_sample_t *sample)
{
	for (int attempt = 0; attempt < 3; attempt++)
	{
		sample->tick = xTaskGetTickCount();
		sample->cf = g_p_pulses;
		sample->cf1 = g_vc_pulses;
		if (sample->tick == xTaskGetTickCount())
			return true;
	}
	return false;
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
	if (pinsReady)
	{
		HAL_DetachInterrupt(GPIO_HLW_CF);
		HAL_DetachInterrupt(GPIO_HLW_CF1);
		pinsReady = false;
	}
}

// Return true when we can sample the existing CF interval.
static bool BL0937_UpdatePins(void)
{
	int cf = PIN_FindPinIndexForRole(IOR_BL0937_CF, GPIO_HLW_CF);
	int cf1 = PIN_FindPinIndexForRole(IOR_BL0937_CF1, GPIO_HLW_CF1);
	int sel = PIN_FindPinIndexForRole(IOR_BL0937_SEL_n, -1);
	bool invert = sel != -1;
	if (!invert)
		sel = PIN_FindPinIndexForRole(IOR_BL0937_SEL, -1);
	if (sel == -1)
	{
		sel = GPIO_HLW_SEL;
		invert = g_invertSEL;
	}

	// During a multi-step edit a fallback pin may still have another role.
	// Wait for a valid map before touching any interrupt or cached index.
	if (cf == cf1 || cf == sel || cf1 == sel ||
		cf >= PLATFORM_GPIO_MAX || cf1 >= PLATFORM_GPIO_MAX || sel >= PLATFORM_GPIO_MAX)
		return false;

	bool setupCF = !pinsReady || cf != GPIO_HLW_CF;
	bool setupCF1 = !pinsReady || cf1 != GPIO_HLW_CF1;
	bool setupSEL = !pinsReady || sel != GPIO_HLW_SEL || invert != g_invertSEL;
	if (!setupCF && !setupCF1 && !setupSEL)
		return true;

	// Detach the old inputs before setting up any new roles (pin swaps).
	if (pinsReady)
	{
		if (setupCF)
			HAL_DetachInterrupt(GPIO_HLW_CF);
		if (setupCF1)
			HAL_DetachInterrupt(GPIO_HLW_CF1);
	}
	GPIO_HLW_CF = cf;
	GPIO_HLW_CF1 = cf1;
	GPIO_HLW_SEL = sel;
	g_invertSEL = invert;

	if (setupSEL)
	{
		HAL_PIN_Setup_Output(GPIO_HLW_SEL);
		HAL_PIN_SetOutputValue(GPIO_HLW_SEL, g_sel);
	}
	if (setupCF)
	{
		HAL_PIN_Setup_Input_Pullup(GPIO_HLW_CF);
		HAL_AttachInterrupt(GPIO_HLW_CF, INTERRUPT_FALLING, HlwCfInterrupt);
	}
	if (setupCF1)
	{
		HAL_PIN_Setup_Input_Pullup(GPIO_HLW_CF1);
		HAL_AttachInterrupt(GPIO_HLW_CF1, INTERRUPT_FALLING, HlwCf1Interrupt);
	}

	BL0937_PMAX = CFG_GetPowerMeasurementCalibrationFloat(CFG_OBK_POWER_MAX, BL0937_PMAX);
	res_v = res_c = 0;
	voltageTicks = currentTicks = 0;
	PwrCal_ResetSamples();
	// With CF still running, Acquire will close its window and start
	// CF1 from a fresh snapshot after the change.
	haveCF1Start = false;
	if (setupCF)
	{
		res_p = 0;
		last_p = 0.0f;
		haveStart = BL0937_Snapshot(&previous);
		haveCF1Start = haveStart;
		cf1Start = previous.tick;
	}
	if (pinsReady)
		addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, "BL0937 pin change");
	pinsReady = true;
	return !setupCF;
}

void BL0937_Init_Pins()
{
	BL0937_Shutdown_Pins();
	BL0937_UpdatePins();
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

#define BL0937_TICKS_PER_SECOND (1000.0f / (float)portTICK_PERIOD_MS)

// Keep one copy of this conversion in the size-constrained C3 2 MB image.
#if defined(__GNUC__) && defined(CONFIG_IDF_TARGET_ESP32C3) && defined(OBK_VARIANT) && OBK_VARIANT == 1
__attribute__((noinline))
#endif
static float BL0937_PulseRate(uint32_t pulses, portTickType ticks)
{
	if (ticks == 0)
		return 0.0f;
	return (float)pulses * BL0937_TICKS_PER_SECOND / (float)ticks;
}

// Capture both counts before touching SEL. CF continues independently
// through the selector write, even on ports with no interrupt mask.
static portTickType BL0937_Acquire(void)
{
	bl0937_sample_t sample;
	if (!BL0937_Snapshot(&sample))
		return 0;
	if (!haveStart)
	{
		previous = sample;
		cf1Start = sample.tick;
		haveStart = haveCF1Start = true;
		return 0;
	}
	portTickType ticks = (portTickType)(sample.tick - previous.tick);
	if (!ticks)
	{
		// A same-tick remap can start CF1 without consuming pending CF.
		if (!haveCF1Start)
		{
			previous.cf1 = sample.cf1;
			cf1Start = sample.tick;
			haveCF1Start = true;
		}
		return 0;
	}

	res_p = sample.cf - previous.cf;
	portTickType phaseTicks = (portTickType)(sample.tick - cf1Start);
	if (haveCF1Start && !phaseTicks)
	{
		// CF can have a measurable interval before CF1 after a delayed
		// switch. Do not consume pulses from a zero-tick CF1 interval.
		previous.cf = sample.cf;
		previous.tick = sample.tick;
		return ticks;
	}
	if (haveCF1Start)
	{
		if (g_sel != g_invertSEL)
		{
			res_v = sample.cf1 - previous.cf1;
			voltageTicks = phaseTicks;
		}
		else
		{
			res_c = sample.cf1 - previous.cf1;
			currentTicks = phaseTicks;
		}
		g_sel = !g_sel;
		HAL_PIN_SetOutputValue(GPIO_HLW_SEL, g_sel);
		// Like the original post-write clear, exclude CF1 edges during
		// the transition, even when SEL changes within the same tick.
		sample.cf1 = g_vc_pulses;
	}

	previous = sample;
	cf1Start = sample.tick;
	haveCF1Start = true;
	// If pre-empted during SEL, edges in the gap cannot reliably be
	// assigned to either phase. Restart just CF1 after the transition.
	if (xTaskGetTickCount() != sample.tick)
	{
		haveCF1Start = BL0937_Snapshot(&sample);
		previous.cf1 = sample.cf1;
		cf1Start = sample.tick;
	}
	return ticks;
}

void BL0937_RunEverySecond(void)
{
	float final_v, final_c, final_p;
	portTickType ticks;

	if (!BL0937_UpdatePins())
		return;

#if PLATFORM_BEKEN || PLATFORM_ARMINO
	GLOBAL_INT_DECLARATION();
	GLOBAL_INT_DISABLE();
#endif
	ticks = BL0937_Acquire();
#if PLATFORM_BEKEN || PLATFORM_ARMINO
	GLOBAL_INT_RESTORE();
#endif
	if (!ticks)
		return;

	PwrCal_ScalePulses(BL0937_PulseRate(res_v, voltageTicks),
		BL0937_PulseRate(res_c, currentTicks), res_p,
		BL0937_TICKS_PER_SECOND, ticks, &final_v, &final_c, &final_p);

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
	if (!isfinite(final_v) || !isfinite(final_c))
		return;
	// An unmeasured phase is different from a real zero-pulse window.
	BL_ProcessUpdateWindow(voltageTicks ? final_v : NAN,
		currentTicks ? final_c : NAN, final_p, previous.tick, ticks);
}

// close ENABLE_DRIVER_BL0937
#endif

