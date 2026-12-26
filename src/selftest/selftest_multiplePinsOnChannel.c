#ifdef WINDOWS

#include "selftest_local.h"

static int PIN_BUTTON = 10;
static int PIN_LED_n = 11;
static int PIN_RELAY = 9;
static int PIN_RELAY_n = 8;

static void Test_MultiplePins_SimulateButtonClick() {
	// Simulate user pressing a button
	// NOTE: respect BTN_DEBOUNCE_TICKS
	Sim_RunFrames(100, false);
	// user presses the button and shorts it to ground
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, true);
	SIM_SetSimulatedPinValue(PIN_BUTTON, false);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, false);
	// wait multiple frames with button pressed
	Sim_RunFrames(25, false);
	// release button (goes back to default pull up state)
	SIM_SetSimulatedPinValue(PIN_BUTTON, true);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, true);
	Sim_RunFrames(15, false);
	Sim_RunFrames(100, false);
}
void Test_MultiplePinsOnChannel() {
	// reset whole device
	SIM_ClearOBK(0);


	PIN_SetPinRoleForPinIndex(PIN_LED_n, IOR_LED_n);
	PIN_SetPinChannelForPinIndex(PIN_LED_n, 1);

	// by default, button has a pull up resistor
	SIM_SetSimulatedPinValue(PIN_BUTTON, true);
	PIN_SetPinRoleForPinIndex(PIN_BUTTON, IOR_Button);
	PIN_SetPinChannelForPinIndex(PIN_BUTTON, 1);

	PIN_SetPinRoleForPinIndex(PIN_RELAY, IOR_Relay);
	PIN_SetPinChannelForPinIndex(PIN_RELAY, 1);

	PIN_SetPinRoleForPinIndex(PIN_RELAY_n, IOR_Relay_n);
	PIN_SetPinChannelForPinIndex(PIN_RELAY_n, 1);


	SELFTEST_ASSERT_CHANNEL(1, 0);

	// Simulate user pressing a button
	Test_MultiplePins_SimulateButtonClick();

	SELFTEST_ASSERT_CHANNEL(1, 1);
	// Channel value is now 1
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, true);// button always keeps pull up state
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_LED_n, false);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY, true);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY_n, false);


	// Simulate user pressing a button
	Test_MultiplePins_SimulateButtonClick();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	// Channel value is now 0
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, true); // button always keeps pull up state
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_LED_n, true);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY, false);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY_n, true);


	CMD_ExecuteCommand("setChannel 1 0", 0);

	SELFTEST_ASSERT_CHANNEL(1, 0);
	// Channel value is now 0
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, true); // button always keeps pull up state
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_LED_n, true);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY, false);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY_n, true);

	CMD_ExecuteCommand("setChannel 1 1", 0);

	SELFTEST_ASSERT_CHANNEL(1, 1);
	// Channel value is now 1
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, true);// button always keeps pull up state
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_LED_n, false);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY, true);
	SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY_n, false);
}

// count level changes on a pin over a number of frames
static int Test_CountPinChanges(int pin, int frames) {
	int i, changes = 0;
	bool bPrev = SIM_GetSimulatedPinValue(pin);
	for (i = 0; i < frames; i++) {
		Sim_RunFrames(1, false);
		if (SIM_GetSimulatedPinValue(pin) != bPrev) {
			bPrev = !bPrev;
			changes++;
		}
	}
	return changes;
}
void Test_LEDBlinkInAPMode() {
	int ch;

	for (ch = 0; ch < 2; ch++) {
		SIM_ClearOBK(0);
		PIN_SetPinRoleForPinIndex(PIN_LED_n, IOR_LED_n);
		PIN_SetPinChannelForPinIndex(PIN_LED_n, 1);
		PIN_SetPinRoleForPinIndex(PIN_BUTTON, IOR_LED);
		PIN_SetPinChannelForPinIndex(PIN_BUTTON, 1);
		PIN_SetPinRoleForPinIndex(PIN_RELAY, IOR_Relay);
		PIN_SetPinChannelForPinIndex(PIN_RELAY, 1);
		CMD_ExecuteCommand(ch ? "setChannel 1 1" : "setChannel 1 0", 0);

		// no SSID set, so the open AP comes up after 5 seconds
		Sim_RunSeconds(10, false);
		SELFTEST_ASSERT(Main_IsOpenAccessPointMode());

		// flag is off by default, no blinking
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_LED_n, 1000) == 0);
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_BUTTON, 1000) == 0);

		CFG_SetFlag(OBK_FLAG_LED_BLINK_IN_AP_MODE, true);
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_LED_n, 1000) > 5);
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_BUTTON, 1000) > 5);
		// relay is left alone
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_RELAY, 1000) == 0);
		SELFTEST_ASSERT_PIN_BOOLEAN(PIN_RELAY, ch);

		// leave AP mode, LEDs go back to the channel value
		Main_ConnectToWiFiNow();
		SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
		Sim_RunFrames(5, false);
		SELFTEST_ASSERT_CHANNEL(1, ch);
		SELFTEST_ASSERT_PIN_BOOLEAN(PIN_LED_n, !ch);
		SELFTEST_ASSERT_PIN_BOOLEAN(PIN_BUTTON, ch);
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_LED_n, 1000) == 0);
		SELFTEST_ASSERT(Test_CountPinChanges(PIN_BUTTON, 1000) == 0);
	}
	SIM_ClearOBK(0);
}


#endif
