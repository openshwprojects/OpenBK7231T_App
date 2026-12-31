#ifdef WINDOWS

#include "selftest_local.h"
#include "../driver/drv_local.h"
#include "../driver/drv_public.h"
#include "../hal/hal_flashVars.h"

void Test_Pins() {
	// reset whole device
	SIM_ClearOBK(0);

/*
we are testing against this alias definition

const char *HAL_PIN_GetPinNameAlias(int index) {
	// some of pins have special roles
	if (index == 23)
		return "ADC3";
	if (index == 26)
		return "PWM5";
	if (index == 24)
		return "PWM4";
	if (index == 6)
		return "PWM0";
	if (index == 7)
		return "PWM1";
	if (index == 0)
		return "TXD2";
	if (index == 1)
		return "RXD2";
	if (index == 9)
		return "PWM3";
	if (index == 8)
		return "PWM2";
	if (index == 10)
		return "RXD1";
	if (index == 11)
		return "TXD1";
	return "N/A";
}

*/
//	printf("################################################################# Start Selftest PIN_FindIndexFromString() #################################################################\r\n");
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("TXD1"), 11);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("ADC3"), 23);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("TXD2"), 0);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("PWM0"), 6);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("PWM4"), 24);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("1"), 1);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("14"), 14);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("12A"), -1);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("A12"), -1);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("RXD"), -1);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("PWM"), -1);
	SELFTEST_ASSERT_INTCOMPARE(PIN_FindIndexFromString("TDX2"),-1);
//	printf("################################################################## End Selftest PIN_FindIndexFromString() ##################################################################\r\n");
}

void Test_Bridge() {
    int i;

    SIM_ClearOBK(0);
    PIN_SetPinChannelForPinIndex(10, 0);
    PIN_SetPinChannelForPinIndex(11, 0);
    PIN_SetPinRoleForPinIndex(10, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(11, IOR_BridgeReverse);
    DRV_StartDriver("Bridge");
    // An existing OFF setup must stay idle while waiting for its startup script.
    for (i = 0; i < 51; i++) {
        Bridge_driver_QuickFrame();
        SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
        SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    }
    CMD_ExecuteCommand("BridgePulseLength 5", 0);

    // PWM writes change the shared value without sending a relay command.
    CHANNEL_Set_FloatPWM(0, 1.0f, 0);
    SELFTEST_ASSERT_CHANNEL(0, 1);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    CHANNEL_Set_FloatPWM(0, 0.0f, 0);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);

    CHANNEL_Set(0, 1, 0);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    CHANNEL_Set(0, 0, 0);
    for (i = 0; i < 5; i++) Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 1);
    DRV_StopDriver("Bridge");
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);

    CHANNEL_Set(0, 1, 0);
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 1);
    DRV_StopDriver("Bridge");
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);

    g_cfg.startChannelValues[0] = -1;
    CFG_ApplyChannelStartValues();
    SELFTEST_ASSERT_CHANNEL(0, 0);
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    DRV_StopDriver("Bridge");

    HAL_FlashVars_TestSetChannelValue(0, 1);
    CFG_ApplyChannelStartValues();
    SELFTEST_ASSERT_CHANNEL(0, 1);
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    DRV_StopDriver("Bridge");
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    HAL_FlashVars_TestSetChannelValue(-1, 0);

    SIM_ClearOBK(0);
    PIN_SetPinChannelForPinIndex(20, 10);
    PIN_SetPinChannelForPinIndex(21, 10);
    PIN_SetPinRoleForPinIndex(20, IOR_BridgeReverse);
    PIN_SetPinRoleForPinIndex(21, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(22, IOR_BridgeReverse);
    CHANNEL_Set(10, 1, 0);
    DRV_StartDriver("Bridge");
    CMD_ExecuteCommand("BridgePulseLength 100", 0);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(20, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(21, 1);
    for (i = 0; i < 99; i++) Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(21, 1);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(21, 0);
    CHANNEL_Set(10, 0, 0);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(20, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(21, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(22, 0);
    DRV_StopDriver("Bridge");
    SELFTEST_ASSERT_PIN_BOOLEAN(20, 0);

    SIM_ClearOBK(0);
    PIN_SetPinChannelForPinIndex(5, 0);
    PIN_SetPinChannelForPinIndex(22, 0);
    PIN_SetPinChannelForPinIndex(20, 1);
    PIN_SetPinChannelForPinIndex(3, 1);
    PIN_SetPinRoleForPinIndex(5, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(20, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(3, IOR_BridgeReverse);
    PIN_SetPinRoleForPinIndex(22, IOR_BridgeReverse);
    CHANNEL_Set(0, 1, 0);
    DRV_StartDriver("Bridge");
    CMD_ExecuteCommand("BridgePulseLength 5", 0);
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(5, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(22, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(20, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(3, 0);
    for (i = 0; i < 5; i++) Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(5, 0);
    CHANNEL_Set(0, 0, 0);
    Bridge_driver_QuickFrame();
    // The released driver selects REV pins by GPIO order.
    SELFTEST_ASSERT_PIN_BOOLEAN(3, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(22, 0);
    DRV_StopDriver("Bridge");
    SELFTEST_ASSERT_PIN_BOOLEAN(3, 0);

    PIN_SetPinRoleForPinIndex(22, IOR_AlwaysLow);
    CHANNEL_Set(0, 1, 0);
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(5, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(3, 0);
    DRV_StopDriver("Bridge");

    SIM_ClearOBK(0);
    PIN_SetPinChannelForPinIndex(5, 0);
    PIN_SetPinChannelForPinIndex(6, 0);
    PIN_SetPinChannelForPinIndex(7, 0);
    PIN_SetPinChannelForPinIndex(8, 0);
    PIN_SetPinRoleForPinIndex(5, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(6, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(7, IOR_BridgeReverse);
    PIN_SetPinRoleForPinIndex(8, IOR_BridgeReverse);
    CHANNEL_Set(0, 1, 0);
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(5, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(6, 1);
    SELFTEST_ASSERT_PIN_BOOLEAN(7, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(8, 0);
    DRV_StopDriver("Bridge");

    SIM_ClearOBK(0);
    PIN_SetPinChannelForPinIndex(10, 0);
    PIN_SetPinChannelForPinIndex(11, 0);
    PIN_SetPinRoleForPinIndex(10, IOR_BridgeForward);
    PIN_SetPinRoleForPinIndex(11, IOR_BridgeReverse);
    CHANNEL_Set(0, 1, 0);
    Bridge_driver_TestFailNextAllocation();
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    DRV_StopDriver("Bridge");
    g_cfg.pins.channels[10] = CHANNEL_MAX;
    DRV_StartDriver("Bridge");
    Bridge_driver_QuickFrame();
    SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
    SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    DRV_StopDriver("Bridge");
    g_cfg.pins.channels[10] = 0;
    for (i = 0; i < 3; i++) {
        DRV_StartDriver("Bridge");
        Bridge_driver_QuickFrame();
        SELFTEST_ASSERT_PIN_BOOLEAN(10, 1);
        DRV_StopDriver("Bridge");
        SELFTEST_ASSERT_PIN_BOOLEAN(10, 0);
        SELFTEST_ASSERT_PIN_BOOLEAN(11, 0);
    }

    SIM_ClearOBK(0);
}

#endif
