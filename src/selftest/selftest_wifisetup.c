#ifdef WINDOWS
#include "../new_common.h"

#include "../cmnds/cmd_public.h"
#include "../hal/hal_wifi.h"
#include "../new_cfg.h"
#include "selftest_local.h"

#if ENABLE_WIFI_SETUP

void SIM_SetWiFiFailure(HALWifiFailure_t reason);

static void WiFiSetup_RunSeconds(int seconds) {
	int i;
	for (i = 0; i < seconds; i++) {
		Main_OnEverySecond();
	}
}

static void WiFiSetup_OpenAccessPoint(void) {
	CMD_ExecuteCommand("OpenAP", 0);
	WiFiSetup_RunSeconds(5);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
}

void Test_WiFiSetup(void) {
	char savedSSID[64];
	char savedPass[64];

	strcpy_safe(savedSSID, CFG_GetWiFiSSID(), sizeof(savedSSID));
	strcpy_safe(savedPass, CFG_GetWiFiPass(), sizeof(savedPass));
	CFG_SetWiFiSSID("");
	CFG_SetWiFiPass("");

	// A configured station never tries other networks;
	// setup starts from the open access point.
	Main_ConnectToWiFiNow();
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi Home secret", 0) == CMD_RES_ERROR);

	WiFiSetup_OpenAccessPoint();
	SELFTEST_ASSERT(CMD_ExecuteCommand(
		"TryWiFi 0123456789012345678901234567890123456789012345678901234567890123 secret", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi 012345678901234567890123456789012 secret", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_IDLE);

	// A failed attempt reopens the access point,
	// keeps the name for the form and saves nothing.
	SIM_SetWiFiFailure(WIFI_FAILURE_WRONG_PASSWORD);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi \"Home Net\" wrong", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_TRYING);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi Other secret", 0) == CMD_RES_ERROR);
	WiFiSetup_RunSeconds(1);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
	WiFiSetup_RunSeconds(1);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	WiFiSetup_RunSeconds(29);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_TRYING);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	WiFiSetup_RunSeconds(1);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_WRONG_PASSWORD);
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
	SELFTEST_ASSERT(!strcmp(Main_GetWiFiSetupSSID(), "Home Net"));
	SELFTEST_ASSERT(*CFG_GetWiFiSSID() == 0);
	SELFTEST_ASSERT(*CFG_GetWiFiPass() == 0);

	// Success saves the credentials and leaves the access point down.
	SIM_SetWiFiFailure(WIFI_FAILURE_NONE);
	SELFTEST_ASSERT(CMD_ExecuteCommand("TryWiFi \"Home Net\" right", 0) == CMD_RES_OK);
	WiFiSetup_RunSeconds(3);
	SELFTEST_ASSERT(Main_GetWiFiSetupState() == WIFI_SETUP_JOINED);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());
	SELFTEST_ASSERT(!strcmp(CFG_GetWiFiSSID(), "Home Net"));
	SELFTEST_ASSERT(!strcmp(CFG_GetWiFiPass(), "right"));
	WiFiSetup_RunSeconds(40);
	SELFTEST_ASSERT(!Main_IsOpenAccessPointMode());

	CFG_SetWiFiSSID(savedSSID);
	CFG_SetWiFiPass(savedPass);
}

#endif
#endif
