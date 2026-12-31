#include "../new_common.h"
#include "../new_pins.h"
#include "../cmnds/cmd_public.h"
#include "drv_local.h"
#include "drv_public.h"
#include "../logging/logging.h"
#include "../hal/hal_pins.h"
#include "../mqtt/new_mqtt.h"

/*
 * Bridge control structure */
typedef struct BRIDGE_CONTROL {
    int GPIO_HLW_FWD;                 // Forward direction control pin 
    int GPIO_HLW_REV;                 // reverse direction control pin
    int channel;                      // assigned channel (General Config)
    bool current_state;               // Current state
    bool new_state;                   // New state
    int pulseCnt;                     // Pulse Counter
    int pulseLen;                     // Pulse length
} BRIDGE_CONTROL;

/* Local variables */
static BRIDGE_CONTROL *br_ctrl = NULL;
static int ch_count = 0;
static int bridge_pulse_len = 50;

// Channel callbacks run outside the driver mutex. Keep their targets independent
// of br_ctrl, which can be freed during stop. PWM-only writes send no callback.
static volatile unsigned char bridge_target[CHANNEL_MAX];

void Bridge_driver_OnChannelChanged(int ch, int value)
{
    if (ch < 0 || ch >= CHANNEL_MAX)
        return;
#ifdef __GNUC__
    __atomic_store_n(&bridge_target[ch], value != 0, __ATOMIC_RELAXED);
#else
    bridge_target[ch] = value != 0;
#endif
}

static bool Bridge_GetTarget(int ch)
{
#ifdef __GNUC__
    return __atomic_load_n(&bridge_target[ch], __ATOMIC_RELAXED);
#else
    return bridge_target[ch];
#endif
}

#ifdef WINDOWS
static bool fail_next_allocation;
void Bridge_driver_TestFailNextAllocation(void) {
    fail_next_allocation = true;
}
#endif

/**************************************************************************************/
commandResult_t Bridge_Pulse_length(const void *context, const char *cmd, const char *args, int cmdFlags)
{
    int pulse_len;
    Tokenizer_TokenizeString(args,0);
    // following check must be done after 'Tokenizer_TokenizeString',
    // so we know arguments count in Tokenizer. 'cmd' argument is
    // only for warning display
    if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 1)) 
    {
        return CMD_RES_NOT_ENOUGH_ARGUMENTS;
    }

    pulse_len = atoi(Tokenizer_GetArg(0));
    if (pulse_len < 5)
    {
        pulse_len = 5;   
    } 
    else if (pulse_len > 10000) 
    {
        pulse_len = 10000;
    }

    bridge_pulse_len = pulse_len;
    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Pulse Length: %i", bridge_pulse_len);

    return CMD_RES_OK;
}

/**************************************************************************************/
// MosFet Bridge driver
void Bridge_driver_Init() 
{
    int i;
    int ch = 0;
    int reverse = 0;
    int reverseCount;

    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver Init.");	
   
    if (br_ctrl != NULL)
        Bridge_driver_DeInit();

    ch_count = PIN_CountPinsWithRole(IOR_BridgeForward);
    reverseCount = PIN_CountPinsWithRole(IOR_BridgeReverse);
    if (ch_count != reverseCount)
    {
        addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "Bridge Driver Pins mismatched");
        if (ch_count > reverseCount)
            ch_count = 0;
    }

    if (ch_count > 0)
    {
#ifdef WINDOWS
        br_ctrl = fail_next_allocation ? NULL : (BRIDGE_CONTROL *)os_malloc(sizeof(BRIDGE_CONTROL) * ch_count);
        fail_next_allocation = false;
#else
        br_ctrl = (BRIDGE_CONTROL *)os_malloc(sizeof(BRIDGE_CONTROL) * ch_count);
#endif
        if (br_ctrl == NULL)
        {
            addLogAdv(LOG_ERROR, LOG_FEATURE_DRV, "Bridge Driver allocation failed");
            ch_count = 0;
        }
        else
        {
            int valid = 1;
            ch = 0;
            for (i = 0; i < PLATFORM_GPIO_MAX && valid; i++)
            {
                int channel;
                if (PIN_GetPinRoleForPinIndex(i) != IOR_BridgeForward)
                    continue;

                channel = PIN_GetPinChannelForPinIndex(i);
                if (ch == ch_count || channel < 0 || channel >= CHANNEL_MAX)
                {
                    valid = 0;
                    break;
                }
                // Keep the released driver's pairing by GPIO order.
                while (reverse < PLATFORM_GPIO_MAX && PIN_GetPinRoleForPinIndex(reverse) != IOR_BridgeReverse)
                    reverse++;
                if (reverse == PLATFORM_GPIO_MAX)
                {
                    valid = 0;
                    break;
                }

                if (PIN_GetPinChannelForPinIndex(reverse) != channel)
                {
                    addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "Bridge P%i/P%i: FWD and REV have different channels", i, reverse);
                }

                br_ctrl[ch].GPIO_HLW_FWD = i;
                br_ctrl[ch].GPIO_HLW_REV = reverse;
                br_ctrl[ch].channel = channel;
                br_ctrl[ch].current_state = 0;
                br_ctrl[ch].new_state = CHANNEL_Get(channel);
                Bridge_driver_OnChannelChanged(channel, br_ctrl[ch].new_state);
                br_ctrl[ch].pulseCnt = 0;
                br_ctrl[ch].pulseLen = bridge_pulse_len;
                reverse++;
                ch++;
            }
            if (!valid || ch != ch_count)
            {
                addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "Bridge Driver invalid pin map");
                os_free(br_ctrl);
                br_ctrl = NULL;
                ch_count = 0;
            }
            else
            {
                addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Detected %i bridge channels", ch_count);
                for (ch = 0; ch < ch_count; ch++)
                {
                    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "BR%i FWD = %i REV = %i Channel = %i State = %i",
                        ch, br_ctrl[ch].GPIO_HLW_FWD, br_ctrl[ch].GPIO_HLW_REV,
                        br_ctrl[ch].channel, br_ctrl[ch].new_state);
                }
            }
        }
    }

    /* register commands */
    //cmddetail:{"name":"BridgePulseLength","args":"[FloatValue]",
    //cmddetail:"descr":"Setup value for bridge pulse len",
    //cmddetail:"fn":"Bridge_Pulse_length","file":"driver/drv_bridge_driver.c","requires":"",
    //cmddetail:"examples":""}
    CMD_RegisterCommand("BridgePulseLength", Bridge_Pulse_length, NULL);

}

/***************************************************************************************/
void Bridge_driver_DeInit()
{
    if (br_ctrl != NULL)
    {
        for (int ch = 0; ch < ch_count; ch++)
        {
            HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_FWD, 0);
            HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_REV, 0);
        }
        os_free(br_ctrl);
    }
    br_ctrl = NULL;
    ch_count = 0;
}

/***************************************************************************************/
void Bridge_driver_QuickFrame() 
{
    int ch;

    if (br_ctrl != NULL)
    {
        for (ch=0;ch<ch_count;ch++)
        {
            br_ctrl[ch].new_state = Bridge_GetTarget(br_ctrl[ch].channel);
            if (br_ctrl[ch].pulseCnt>0)
            {
                /* Pulse timer */
                br_ctrl[ch].pulseCnt--;
                if (br_ctrl[ch].pulseCnt == 0)
                {
                    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver: %lu :PULSE Complete. HOLD", (unsigned long)xTaskGetTickCount());
                    HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_FWD, 0);
                    HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_REV, 0);
                }
            } 
            else if (br_ctrl[ch].current_state < br_ctrl[ch].new_state)
            {
                /* Detected change in state - Forward Move */
                addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver: %lu : FORWARD PULSE", (unsigned long)xTaskGetTickCount());
                br_ctrl[ch].pulseLen = bridge_pulse_len;
                br_ctrl[ch].pulseCnt = br_ctrl[ch].pulseLen;
                HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_FWD, 1);
                br_ctrl[ch].current_state = br_ctrl[ch].new_state;
                CHANNEL_Set(br_ctrl[ch].channel, br_ctrl[ch].new_state,0);
            }
            else if (br_ctrl[ch].current_state > br_ctrl[ch].new_state)
            {
                /* Detected change in state - Reverse Move */
                addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver: %lu : REVERSE PULSE", (unsigned long)xTaskGetTickCount());
                br_ctrl[ch].current_state = br_ctrl[ch].new_state;
                br_ctrl[ch].pulseLen = bridge_pulse_len;
                br_ctrl[ch].pulseCnt = br_ctrl[ch].pulseLen;
                HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_REV, 1);
                br_ctrl[ch].current_state = br_ctrl[ch].new_state;
				CHANNEL_Set(br_ctrl[ch].channel, br_ctrl[ch].new_state, 0);
            }
        }
    }
}

/***************************************************************************************/

