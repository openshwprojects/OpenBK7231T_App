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
    bool initial_state_pending;       // Initial physical state still needs to be applied
    int pulseCnt;                     // Pulse Counter
    int pulseLen;                     // Pulse length
} BRIDGE_CONTROL;

/* Local variables */
static BRIDGE_CONTROL *br_ctrl = NULL;
static int ch_count = 0;
static int bridge_pulse_len = 50;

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

    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver Init.");	
   
    if (br_ctrl != NULL)
        Bridge_driver_DeInit();

    ch_count = PIN_CountPinsWithRole(IOR_BridgeForward);
    if (ch_count != PIN_CountPinsWithRole(IOR_BridgeReverse))
    {
        addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "Bridge Driver Pins mismatched");
        ch_count = 0;
    }

    if (ch_count > 0)
    {
        br_ctrl = (BRIDGE_CONTROL *)os_malloc(sizeof(BRIDGE_CONTROL) * ch_count);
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
                int j;
                int channel;
                int reverse = -1;
                if (PIN_GetPinRoleForPinIndex(i) != IOR_BridgeForward)
                    continue;

                channel = PIN_GetPinChannelForPinIndex(i);
                if (channel < 0 || channel >= CHANNEL_MAX)
                {
                    valid = 0;
                    break;
                }
                for (j = 0; j < ch; j++)
                {
                    if (br_ctrl[j].channel == channel)
                    {
                        valid = 0;
                        break;
                    }
                }
                if (!valid)
                    break;
                for (j = 0; j < PLATFORM_GPIO_MAX; j++)
                {
                    if (PIN_GetPinRoleForPinIndex(j) == IOR_BridgeReverse &&
                        PIN_GetPinChannelForPinIndex(j) == channel)
                    {
                        if (reverse != -1)
                        {
                            valid = 0;
                            break;
                        }
                        reverse = j;
                    }
                }
                if (!valid || reverse == -1)
                {
                    valid = 0;
                    break;
                }

                br_ctrl[ch].GPIO_HLW_FWD = i;
                br_ctrl[ch].GPIO_HLW_REV = reverse;
                br_ctrl[ch].channel = channel;
                br_ctrl[ch].current_state = 0;
                br_ctrl[ch].new_state = CHANNEL_Get(channel);
                br_ctrl[ch].initial_state_pending = true;
                br_ctrl[ch].pulseCnt = 0;
                br_ctrl[ch].pulseLen = bridge_pulse_len;
                ch++;
            }
            if (!valid || ch != ch_count)
            {
                addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "Bridge Driver requires one FWD and one REV pin per channel");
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
            else if (br_ctrl[ch].initial_state_pending)
            {
                /* A bistable relay retains its physical state across MCU restart. */
                br_ctrl[ch].initial_state_pending = false;
                br_ctrl[ch].pulseLen = bridge_pulse_len;
                br_ctrl[ch].pulseCnt = br_ctrl[ch].pulseLen;
                br_ctrl[ch].current_state = br_ctrl[ch].new_state;
                if (br_ctrl[ch].current_state)
                {
                    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver: %lu : INITIAL FORWARD PULSE", (unsigned long)xTaskGetTickCount());
                    HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_FWD, 1);
                }
                else
                {
                    addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "Bridge Driver: %lu : INITIAL REVERSE PULSE", (unsigned long)xTaskGetTickCount());
                    HAL_PIN_SetOutputValue(br_ctrl[ch].GPIO_HLW_REV, 1);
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
void Bridge_driver_OnChannelChanged(int ch, int value)
{
    int i;

    if (br_ctrl != NULL)
    {
        for (i=0;i<ch_count;i++)
        {
            if (br_ctrl[i].channel == ch)
            {
                addLogAdv(LOG_DEBUG, LOG_FEATURE_DRV, "Bridge Driver OnChannelChanged: CH:%i VAL:%i", ch, value);
                br_ctrl[i].new_state = value;
            }
        }
    }
}

/***************************************************************************************/

