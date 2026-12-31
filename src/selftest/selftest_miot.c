#ifdef WINDOWS
#include "../new_common.h"

#include "../driver/drv_miot.h"
#include "../driver/drv_public.h"
#include "../driver/drv_uart.h"
#include "../hal/hal_wifi.h"
#include "../mqtt/new_mqtt.h"
#include "../quicktick.h"
#include "selftest_local.h"

#if ENABLE_DRIVER_MIOT
void Main_OnWiFiStatusChange(int code);
extern int g_bDoingUnitTestsNow;

static void MIoT_TestReceive(const char *text) {
	while (*text)
		UART_AppendByteToReceiveRingBuffer((unsigned char)*text++);
	DRV_RunQuickTick();
}

static void MIoT_TestExpect(const char *text) {
	while (*text) {
		SELFTEST_ASSERT(SIM_UART_GetDataSize() > 0);
		if (!SIM_UART_GetDataSize())
			return;
		SELFTEST_ASSERT(SIM_UART_GetByte(0) == (unsigned char)*text++);
		SIM_UART_ConsumeBytes(1);
	}
	SELFTEST_ASSERT_HAS_UART_EMPTY();
}

static void MIoT_TestSetup(void) {
	SIM_ClearOBK(0);
	CFG_SetWiFiSSID("miot-test");
	Main_ConnectToWiFiNow();
	Main_OnWiFiStatusChange(WIFI_STA_DISCONNECTED);
	SIM_UART_InitReceiveRingBuffer(8192);
	SELFTEST_ASSERT(CMD_ExecuteCommand("startDriver MIoT", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("MIOTMAP 2 1 1 bool 0 1 1", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 5 2 int 1 100 1", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 2 3 int 0 255 0", 0) == CMD_RES_OK);
	MIoT_TestReceive("model xiaomi.fan.p45\rnet\r");
	MIoT_TestExpect("ok\roffline\r");
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down get_properties 2 1\r");
	MIoT_TestReceive("result 2 1 0 false\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 5\r");
	MIoT_TestReceive("result 2 5 0 1\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 2\r");
	MIoT_TestReceive("result 2 2 0 0\rget_down\r");
	MIoT_TestExpect("ok\rdown none\r");
}

static void MIoT_TestCallbacks(void) {
	MIoT_TestSetup();
	CMD_ExecuteCommand("setPinChannel 6 2", 0);
	CMD_ExecuteCommand("setPinRole 6 Rel", 0);
	CMD_ExecuteCommand("addChangeHandler Channel2 == 1 addChannel 10 1", 0);
	CHANNEL_Set(2, 0, 0);
	DRV_RunQuickTick();
	SELFTEST_ASSERT_CHANNEL(2, 1);
	SELFTEST_ASSERT_PIN_BOOLEAN(6, 1);
	SELFTEST_ASSERT_CHANNEL(10, 1);
	MIoT_TestReceive("properties_changed 2 5 1\r");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT_PIN_BOOLEAN(6, 1);

	MIoT_TestSetup();
	CMD_ExecuteCommand("addChangeHandler Channel1 == 1 setChannel 1 0", 0);
	MIoT_TestReceive("properties_changed 2 1 true\rget_down\r");
	MIoT_TestExpect("ok\rdown set_properties 2 1 false\r");
	SELFTEST_ASSERT_CHANNEL(1, 0);

	MIoT_TestSetup();
	CMD_ExecuteCommand("addChangeHandler Channel1 == 1 backlog uartInit 9600; uartFakeHex 6765745f646f776e0d", 0);
	MIoT_TestReceive("properties_changed 2 1 true\r");
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	SELFTEST_ASSERT(UART_GetDataSize() == 9);
	DRV_RunQuickTick();
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	SELFTEST_ASSERT(UART_GetDataSize() == 9);

	// A stop/start callback replaces the session even though MIoT owns the new
	// UART. The old parser must not ACK or publish its remaining property tuples.
	MIoT_TestSetup();
	CMD_ExecuteCommand("addChangeHandler Channel1 == 1 backlog stopDriver MIoT; startDriver MIoT; miotMap 2 5 4 int 1 100 1", 0);
	MIoT_TestReceive("properties_changed 2 1 true 2 5 37\r");
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	SELFTEST_ASSERT_CHANNEL(4, 0);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down MIIO_net_change offline\r");
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down get_properties 2 5\r");
}

static void MIoT_TestSustainedPolling(void) {
	int i, piid, value, writes = 0;
	unsigned int reads = 0;
	char text[128];
	size_t length;
	SIM_ClearOBK(0);
	CFG_SetWiFiSSID("miot-test");
	Main_ConnectToWiFiNow();
	Main_OnWiFiStatusChange(WIFI_STA_DISCONNECTED);
	SIM_UART_InitReceiveRingBuffer(8192);
	CMD_ExecuteCommand("startDriver MIoT", 0);
	for (i = 1; i <= 16; i++)
		SELFTEST_ASSERT(CMD_ExecuteCommand(va("miotMap 2 %i %i int 0 100 1", i, i), 0) == CMD_RES_OK);
	MIoT_TestReceive("model test\rnet\r");
	MIoT_TestExpect("ok\roffline\r");
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 1 37", 0) == CMD_RES_OK);
	for (i = 0; i < 40; i++) {
		g_timeMs += 1000;
		MIoT_RunEverySecond();
		MIoT_TestReceive("get_down\r");
		length = 0;
		while (SIM_UART_GetDataSize() && length < sizeof(text) - 1) {
			text[length++] = (char)SIM_UART_GetByte(0);
			SIM_UART_ConsumeBytes(1);
		}
		text[length] = 0;
		if (sscanf(text, "down get_properties 2 %i", &piid) == 1) {
			SELFTEST_ASSERT(piid >= 1 && piid <= 16);
			if (piid < 1 || piid > 16)
				return;
			reads |= 1U << (piid - 1);
			MIoT_TestReceive(va("result 2 %i 0 %i\r", piid, piid == 1 && writes ? 37 : 0));
			MIoT_TestExpect("ok\r");
		} else if (sscanf(text, "down set_properties 2 %i %i", &piid, &value) == 2) {
			SELFTEST_ASSERT(piid == 1 && value == 37);
			writes++;
			MIoT_TestReceive("result 2 1 0\r");
			MIoT_TestExpect("ok\r");
		} else {
			SELFTEST_ASSERT_STRING(text, "down none\r");
		}
	}
	SELFTEST_ASSERT(reads == 0xFFFFU);
	SELFTEST_ASSERT(writes == 1);
	SELFTEST_ASSERT_CHANNEL(1, 37);
}

// The config is saved to flash byte for byte,
// so bytes, not member values, are what must stay unchanged.
static bool MIoT_ConfigBytesEqual(const mainConfig_t *a, const mainConfig_t *b) {
	return memcmp(a, b, sizeof(*a)) == 0;}

static void MIoT_TestRetainedConfig(const mainConfig_t *before) {
	mainConfig_t after = g_cfg;
	// Only the credential fields and save bookkeeping may differ.
	memcpy(after.wifi_ssid, before->wifi_ssid, sizeof(after.wifi_ssid));
	memcpy(after.wifi_pass, before->wifi_pass, sizeof(after.wifi_pass));
#if ALLOW_SSID2
	memcpy(after.wifi_ssid2, before->wifi_ssid2, sizeof(after.wifi_ssid2));
	memcpy(after.wifi_pass2, before->wifi_pass2, sizeof(after.wifi_pass2));
#endif
	after.crc = before->crc;
	after.changeCounter = before->changeCounter;
	SELFTEST_ASSERT(MIoT_ConfigBytesEqual(&after, before));
}

static void MIoT_TestNetworkReset(void) {
	mainConfig_t before;
	const char *startup = "startDriver MIoT\nmiotMap 2 5 2 int 1 100 1\nmiotAllowNetworkReset 1\n";
	MIoT_TestSetup();
	CMD_ExecuteCommand("lfs_format", 0);
	Test_FakeHTTPClientPacket_POST("api/lfs/autoexec.bat", startup);
	CFG_SetShortStartupCommand("echo retained-startup");
	CFG_SetWiFiSSID("miot-test-primary");
	CFG_SetWiFiPass("primary-test-password");
	CFG_SetWiFiSSID2("miot-test-alternate");
	CFG_SetWiFiPass2("alternate-test-password");
	CFG_SetMQTTHost("mqtt.example.invalid");
	CFG_Save_IfThereArePendingChanges();
	before = g_cfg;
	MIoT_TestReceive("restore\r");
	MIoT_TestExpect("error\r");
	SELFTEST_ASSERT(MIoT_ConfigBytesEqual(&g_cfg, &before));
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset -1", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset 2", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset true", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset 1 extra", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("MIOTALLOWNETWORKRESET 1", 0) == CMD_RES_OK);
	MIoT_TestReceive("restore extra\rRESTORE\rrestored\r");
	MIoT_TestExpect("error\rerror\rerror\r");
	SELFTEST_ASSERT(MIoT_ConfigBytesEqual(&g_cfg, &before));
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset 0", 0) == CMD_RES_OK);
	MIoT_TestReceive("restore\r");
	MIoT_TestExpect("error\r");
	SELFTEST_ASSERT(MIoT_ConfigBytesEqual(&g_cfg, &before));
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotAllowNetworkReset 1", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 37", 0) == CMD_RES_OK);
	MIoT_TestReceive("restore\r");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiSSID(), "");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiPass(), "");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiSSID2(), "");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiPass2(), "");
	MIoT_TestRetainedConfig(&before);
	// No queued or new control write may replay while a network reset is pending.
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 37", 0) == CMD_RES_ERROR);
	MIoT_TestReceive("model xiaomi.fan.p45\rnet\rget_down\r");
	MIoT_TestExpect("ok\runprov\rdown get_properties 2 1\r");
	// Duplicate requests acknowledge without clearing edits or postponing reboot.
	CFG_SetWiFiSSID("edited-after-request");
	MIoT_TestReceive("restore\rrestore\r");
	MIoT_TestExpect("ok\rok\r");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiSSID(), "edited-after-request");
	CFG_SetWiFiSSID("");
	Main_OnEverySecond();
	MIoT_TestReceive("restore\r");
	MIoT_TestExpect("ok\r");
	Main_OnEverySecond();
	MIoT_TestReceive("restore\r");
	MIoT_TestExpect("ok\r");
	Main_OnEverySecond();
	// Reload through the configuration CRC/storage path, not from driver state.
	memset(&g_cfg, 0, sizeof(g_cfg));
	CFG_InitAndLoad();
	SELFTEST_ASSERT_STRING(CFG_GetWiFiSSID(), "");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiPass(), "");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiSSID2(), "");
	SELFTEST_ASSERT_STRING(CFG_GetWiFiPass2(), "");
	MIoT_TestRetainedConfig(&before);
	Test_FakeHTTPClientPacket_GET("api/lfs/autoexec.bat");
	SELFTEST_ASSERT_HTML_REPLY(startup);
	CMD_ExecuteCommand("lfs_remove autoexec.bat", 0);
	CFG_SetShortStartupCommand("");
	CFG_Save_IfThereArePendingChanges();
	CMD_ExecuteCommand("stopDriver MIoT", 0);
	CMD_ExecuteCommand("startDriver MIoT", 0);
	MIoT_TestReceive("restore\r");
	MIoT_TestExpect("error\r");
	CMD_ExecuteCommand("stopDriver MIoT", 0);
}

static void MIoT_TestFanDiscovery(void) {
	const char *snapshot = "{\"power\":false,\"speed\":1,\"oscillation\":false,\"angle\":90}";
	char name[64], topic[128], uniqueId[75];
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("miot-test", "bekens");
	CFG_SetDeviceName("miot-fan");
	SIM_UART_InitReceiveRingBuffer(8192);
	SELFTEST_ASSERT(CMD_ExecuteCommand("startDriver MIoT", 0) == CMD_RES_OK);
	CMD_ExecuteCommand("miotMap 2 1 1 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 5 2 int 1 100 1", 0);
	CMD_ExecuteCommand("miotMap 2 6 3 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 7 4 int 30 150 1 30", 0);
	CMD_ExecuteCommand("miotMap 99 1 5 int 1 100 0", 0);
	CMD_ExecuteCommand("miotMap 99 2 6 int 0 100 1", 0);
	CMD_ExecuteCommand("miotMap 99 3 7 int 0 1000 1", 0);
	CMD_ExecuteCommand("miotMap 99 4 8 int 1 1 1", 0);
	CMD_ExecuteCommand("miotMap 99 5 9 bool 0 1 1 2", 0);
	CMD_ExecuteCommand("miotMap 99 6 10 bool 0 1 1 2", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 3", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 1 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 3 8", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 5 3 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 6 3 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 3 7", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 2 1 3 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 3 4 extra", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 3 4", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 2 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 8 3 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 9 2 3 4", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 10 4", 0) == CMD_RES_BAD_ARGUMENT);
	SIM_ClearMQTTHistory();
	MIoT_OnHassDiscovery("homeassistant");
	Sim_RunSeconds(6, false);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/fan/miot-fan_fan/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "stat_t", "~/miot/fan/get");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "cmd_t", "cmnd/miot-test/miotSet");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "avty_t", "~/connected");
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/select/miot-fan_select_fan/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "stat_t", "~/miot/fan/get");
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString("miot-test/miot/fan/get", snapshot, true));
	MIoT_TestReceive("properties_changed 2 1 false 2 5 1 2 6 false 2 7 90\r");
	MIoT_TestExpect("ok\r");
	Sim_RunSeconds(2, false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-test/miot/fan/get", snapshot, true);
	SIM_ClearMQTTHistory();
	CMD_ExecuteCommand("setChannel 2 37", 0);
	CMD_ExecuteCommand("setChannel 3 1", 0);
	Sim_RunSeconds(2, false);
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString("miot-test/miot/fan/get", "{\"power\":false,\"speed\":37,\"oscillation\":true,\"angle\":90}", true));
	MIoT_TestReceive("properties_changed 2 1 false 2 5 1 2 6 false 2 7 90\r");
	MIoT_TestExpect("ok\r");
	Sim_RunSeconds(2, false);
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString("miot-test/miot/fan/get", false) == NULL);
	SIM_ClearMQTTHistory();
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan off", 0) == CMD_RES_OK);
	Sim_RunSeconds(4, false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/fan/miot-fan_fan/config", "", true);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/select/miot-fan_select_fan/config", "", true);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-test/miot/fan/get", "", true);
	// Pending discovery cannot resurrect an entity after removal.
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	MIoT_OnHassDiscovery("homeassistant");
	CMD_ExecuteCommand("miotFan off", 0);
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(4, false);
	SELFTEST_ASSERT_HAS_NOT_MQTT_JSON_SENT_ANY("homeassistant/fan/miot-fan_fan/config", false, NULL, NULL, "cmd_t", "cmnd/miot-test/miotSet");
	// Re-enabling before tombstones drain must preserve the new config and state.
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	MIoT_OnHassDiscovery("homeassistant");
	CMD_ExecuteCommand("miotFan off", 0);
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	MIoT_OnHassDiscovery("homeassistant");
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(4, false);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/fan/miot-fan_fan/config", false);
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString("miot-test/miot/fan/get", "", true));
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-test/miot/fan/get", snapshot, true);
	CMD_ExecuteCommand("miotFan off", 0);
	Sim_RunSeconds(4, false);
	// The longest valid device name must fit both identifiers, including the suffix.
	memset(name, 'x', sizeof(name) - 1);
	name[sizeof(name) - 1] = 0;
	CFG_SetDeviceName(name);
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	MIoT_OnHassDiscovery("homeassistant");
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(6, false);
	snprintf(uniqueId, sizeof(uniqueId), "%s_select_fan", name);
	snprintf(topic, sizeof(topic), "homeassistant/select/%s/config", uniqueId);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT(topic, false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "uniq_id", uniqueId);
	CMD_ExecuteCommand("miotFan off", 0);
	Sim_RunSeconds(4, false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(topic, "", true);
	CMD_ExecuteCommand("stopDriver MIoT", 0);
}

static void MIoT_TestFanPublishing(void) {
	const char *topic = "miot-test/miot/fan/get";
	const char *initial = "{\"power\":false,\"speed\":1,\"oscillation\":false,\"angle\":90}";
	const char *confirmed = "{\"power\":false,\"speed\":37,\"oscillation\":false,\"angle\":90}";
	mqtt_client_t *client;
	SIM_ClearAndPrepareForMQTTTesting("miot-test", "bekens");
	CFG_SetWiFiSSID("miot-test");
	Main_ConnectToWiFiNow();
	SIM_UART_InitReceiveRingBuffer(8192);
	CMD_ExecuteCommand("startDriver MIoT", 0);
	CMD_ExecuteCommand("miotMap 2 1 1 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 5 2 int 1 100 1", 0);
	CMD_ExecuteCommand("miotMap 2 6 3 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 7 4 int 30 150 1 30", 0);
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	MIoT_TestReceive("net\r");
	MIoT_TestExpect("cloud\r");
	MIoT_TestReceive("get_down\rresult 2 1 0 false\rget_down\rresult 2 5 0 1\rget_down\rresult 2 6 0 false\rget_down\rresult 2 7 0 90\r");
	MIoT_TestExpect("down get_properties 2 1\rok\rdown get_properties 2 5\rok\rdown get_properties 2 6\rok\rdown get_properties 2 7\rok\r");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(topic, initial, true);
	SIM_ClearMQTTHistory();

	// A network command and its write acknowledgment are not confirmed state.
	MQTT_Post_Received_Str("cmnd/miot-test/miotSet", "2 5 37");
	MQTT_RunQuickTick();
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString(topic, false) == NULL);
	MIoT_TestReceive("get_down\rresult 2 5 0\r");
	MIoT_TestExpect("down set_properties 2 5 37\rok\r");
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString(topic, false) == NULL);
	MIoT_TestReceive("get_down\rresult 2 5 0 37\r");
	MIoT_TestExpect("down get_properties 2 5\rok\r");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(topic, confirmed, true);
	SIM_ClearMQTTHistory();

	// Successful-but-ignored writes promptly republish the actual readback value.
	CMD_ExecuteCommand("miotSet 2 5 100", 0);
	MIoT_TestReceive("get_down\rresult 2 5 0\rget_down\rresult 2 5 0 37\r");
	MIoT_TestExpect("down set_properties 2 5 100\rok\rdown get_properties 2 5\rok\r");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(topic, confirmed, true);
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString(topic, "{\"power\":false,\"speed\":100,\"oscillation\":false,\"angle\":90}", true));
	SIM_ClearMQTTHistory();

	// Multiple frames in one tick publish only the final, fully validated snapshot.
	MIoT_TestReceive("properties_changed 2 5 58\rproperties_changed 2 1 true 2 6 true\r");
	MIoT_TestExpect("ok\rok\r");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(topic, "{\"power\":true,\"speed\":58,\"oscillation\":true,\"angle\":90}", true);
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString(topic, "{\"power\":false,\"speed\":58,\"oscillation\":false,\"angle\":90}", true));
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString(topic, "{\"power\":true,\"speed\":58,\"oscillation\":false,\"angle\":90}", true));
	SIM_ClearMQTTHistory();
	MIoT_TestReceive("properties_changed 2 1 false 2 5 invalid\r");
	MIoT_TestExpect("error\r");
	DRV_RunQuickTick();
	MIoT_RunEverySecond();
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString(topic, false) == NULL);

	// An unavailable broker leaves the latest state for the slow tick, without busy retries.
	client = mqtt_client;
	mqtt_client = NULL;
	MIoT_TestReceive("properties_changed 2 5 75\rproperties_changed 2 5 100\r");
	MIoT_TestExpect("ok\rok\r");
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString(topic, false) == NULL);
	mqtt_client = client;
	DRV_RunQuickTick();
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString(topic, false) == NULL);
	MIoT_RunEverySecond();
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(topic, "{\"power\":true,\"speed\":100,\"oscillation\":true,\"angle\":90}", true);
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString(topic, "{\"power\":true,\"speed\":75,\"oscillation\":true,\"angle\":90}", true));
	CMD_ExecuteCommand("stopDriver MIoT", 0);
}

static void MIoT_TestWrite(int piid, const char *value) {
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect(va("down set_properties 2 %i %s\r", piid, value));
	MIoT_TestReceive(va("result 2 %i 0\rget_down\r", piid));
	MIoT_TestExpect(va("ok\rdown get_properties 2 %i\r", piid));
	MIoT_TestReceive(va("result 2 %i 0 %s\r", piid, value));
	MIoT_TestExpect("ok\r");
}

static void MIoT_TestSpeedQueue(void) {
	int i;
	MIoT_TestSetup();
	CMD_ExecuteCommand("miotMap 2 6 4 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 7 5 int 30 150 1 30", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 4 5", 0) == CMD_RES_OK);
	MIoT_TestReceive("get_down\rresult 2 6 0 false\rget_down\rresult 2 7 0 90\r");
	MIoT_TestExpect("down get_properties 2 6\rok\rdown get_properties 2 7\rok\r");

	// A slider burst consumes one slot and cannot publish unconfirmed state.
	for (i = 1; i <= 100; i++)
		SELFTEST_ASSERT(CMD_ExecuteCommand(va("miotSet 2 5 %i", i), 0) == CMD_RES_OK);
	SELFTEST_ASSERT_CHANNEL(2, 1);
	MIoT_TestWrite(5, "100");
	SELFTEST_ASSERT_CHANNEL(2, 100);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");

	// Keep the in-flight write and its readback, then send only the latest speed.
	CMD_ExecuteCommand("miotSet 2 5 13", 0);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down set_properties 2 5 13\r");
	CMD_ExecuteCommand("miotSet 2 5 88", 0);
	CMD_ExecuteCommand("miotSet 2 5 21", 0);
	CHANNEL_Set(2, 73, 0);
	MIoT_TestReceive("result 2 5 0\rget_down\rresult 2 5 0 13\r");
	MIoT_TestExpect("ok\rdown get_properties 2 5\rok\r");
	SELFTEST_ASSERT_CHANNEL(2, 13);
	MIoT_TestWrite(5, "73");
	SELFTEST_ASSERT_CHANNEL(2, 73);

	// A rejected replacement must not discard the valid pending speed.
	CMD_ExecuteCommand("miotSet 2 5 42", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 101", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 0.1", 0) == CMD_RES_BAD_ARGUMENT);
	CHANNEL_Set(2, 0, 0);
	DRV_RunQuickTick();
	SELFTEST_ASSERT_CHANNEL(2, 73);
	MIoT_TestWrite(5, "42");

	// Never combine speeds across a power command or combine power toggles.
	CMD_ExecuteCommand("miotSet 2 5 13", 0);
	CMD_ExecuteCommand("miotSet 2 1 false", 0);
	CMD_ExecuteCommand("miotSet 2 5 21", 0);
	CMD_ExecuteCommand("miotSet 2 5 88", 0);
	CMD_ExecuteCommand("miotSet 2 1 true", 0);
	CMD_ExecuteCommand("miotSet 2 5 42", 0);
	CMD_ExecuteCommand("miotSet 2 5 73", 0);
	MIoT_TestWrite(5, "13");
	MIoT_TestWrite(1, "false");
	MIoT_TestWrite(5, "88");
	MIoT_TestWrite(1, "true");
	MIoT_TestWrite(5, "73");

	// A full, wrapped queue still accepts a tail replacement, not an extra write.
	for (i = 0; i < 15; i++)
		SELFTEST_ASSERT(CMD_ExecuteCommand(va("miotSet 2 1 %s", i % 2 ? "true" : "false"), 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 13", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 88", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 1 true", 0) == CMD_RES_ERROR);
	for (i = 0; i < 15; i++)
		MIoT_TestWrite(1, i % 2 ? "true" : "false");
	MIoT_TestWrite(5, "88");
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");

	// Without the fan binding, generic property writes retain their FIFO behavior.
	CMD_ExecuteCommand("miotFan off", 0);
	CMD_ExecuteCommand("miotSet 2 5 13", 0);
	CMD_ExecuteCommand("miotSet 2 5 73", 0);
	MIoT_TestWrite(5, "13");
	MIoT_TestWrite(5, "73");
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");
	CMD_ExecuteCommand("stopDriver MIoT", 0);
}

static void MIoT_TestFanEnums(void) {
	char name[64], topic[128];
	mqtt_client_t *client;
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("miot-test", "bekens");
	CFG_SetDeviceName("miot-fan");
	SIM_UART_InitReceiveRingBuffer(8192);
	CMD_ExecuteCommand("startDriver MIoT", 0);
	CMD_ExecuteCommand("miotMap 2 1 1 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 5 2 int 1 100 1", 0);
	CMD_ExecuteCommand("miotMap 2 6 3 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 7 4 int 30 150 1 30", 0);
	CMD_ExecuteCommand("miotMap 2 3 5 int 0 2 1", 0);
	CMD_ExecuteCommand("miotMap 2 4 6 int 1 4 1", 0);
	CMD_ExecuteCommand("miotMap 12 2 7 int 0 480 1", 0);
	CMD_ExecuteCommand("miotMap 12 3 8 int 0 480 0", 0);
	CMD_ExecuteCommand("miotMap 99 1 9 int 0 479 0", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 7 8", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 Direct Natural Sleep", 0) == CMD_RES_BAD_ARGUMENT);
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 Direct Natural Sleep", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum profile 6 Lakeside Campsite Orchard Terraced_Field", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 7 8", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 7", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 8 7", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 7 7", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 7 9", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanTimer 1 8", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 12 2 481", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 12 3 1", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 Direct Natural", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 Direct Direct Sleep", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 Direct 'Natural' Sleep", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 Direct _ Sleep", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum profile 5 Direct Natural Sleep", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 5 3 4", 0) == CMD_RES_BAD_ARGUMENT);
	// Discovery waits out a broker outage and then delivers every entity.
	client = mqtt_client;
	mqtt_client = NULL;
	MIoT_OnHassDiscovery("homeassistant");
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(3, false);
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString("homeassistant/fan/miot-fan_fan/config", false) == NULL);
	mqtt_client = client;
	Sim_RunSeconds(9, false);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/fan/miot-fan_fan/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "pr_mode_stat_t", "~/miot/fan/get");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "pr_mode_cmd_t", "cmnd/miot-test/miotFanPreset");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "pr_mode_val_tpl", "{{ value_json.preset }}");
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/select/miot-fan_select_pr/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "name", "Natural wind profile");
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/number/miot-fan_number_0_t/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "cmd_tpl", "12 2 {{value}}");
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/sensor/miot-fan_sensor_0_r/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "unit_of_meas", "min");
	SIM_ClearMQTTHistory();
	MIoT_TestReceive("properties_changed 2 1 true 2 5 37 2 6 true 2 7 90 2 3 1\r");
	MIoT_TestExpect("ok\r");
	Sim_RunSeconds(2, false);
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString("miot-test/miot/fan/get", false) == NULL);
	MIoT_TestReceive("properties_changed 2 4 4 12 2 2 12 3 2\r");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-test/miot/fan/get", "{\"power\":true,\"speed\":37,\"oscillation\":true,\"angle\":90,\"mode\":1,\"profile\":4,\"preset\":\"Natural\",\"timer\":2,\"remaining\":2}", true);
	Sim_RunSeconds(2, false);
	CMD_ExecuteCommand("miotFan off", 0);
	Sim_RunSeconds(7, false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/select/miot-fan_select_pr/config", "", true);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/number/miot-fan_number_0_t/config", "", true);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/sensor/miot-fan_sensor_0_r/config", "", true);
	memset(name, 'x', sizeof(name) - 1);
	name[sizeof(name) - 1] = 0;
	CFG_SetDeviceName(name);
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	MIoT_OnHassDiscovery("homeassistant");
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(9, false);
	snprintf(topic, sizeof(topic), "homeassistant/fan/%s_fan/config", name);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT(topic, false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "pr_mode_stat_t", "~/miot/fan/get");
	snprintf(topic, sizeof(topic), "homeassistant/select/%s_select_pr/config", name);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT(topic, false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "name", "Natural wind profile");
	snprintf(topic, sizeof(topic), "homeassistant/number/%s_number_0_t/config", name);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT(topic, false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "cmd_tpl", "12 2 {{value}}");
	snprintf(topic, sizeof(topic), "homeassistant/sensor/%s_sensor_0_r/config", name);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT(topic, false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "unit_of_meas", "min");
	CMD_ExecuteCommand("stopDriver MIoT", 0);
}

typedef struct {
	int siid, piid;
	const char *value;
} miotTestValue_t;

// Answers pending reads from values and lets network reports pass, until the driver has nothing to send.
static void MIoT_TestDrain(const miotTestValue_t *values, int count) {
	char frame[96];
	int attempt, i, siid, piid;
	for (attempt = 0; attempt < 64; attempt++) {
		MIoT_TestReceive("get_down\r");
		for (i = 0; i < (int)sizeof(frame) - 1 && SIM_UART_GetDataSize() > 0; i++) {
			frame[i] = (char)SIM_UART_GetByte(0);
			SIM_UART_ConsumeBytes(1);
			if (frame[i] == '\r')
				break;
		}
		frame[i] = 0;
		if (!strcmp(frame, "down none"))
			return;
		if (sscanf(frame, "down get_properties %d %d", &siid, &piid) != 2) {
			SELFTEST_ASSERT(!strncmp(frame, "down MIIO_net_change ", 21));
			continue;
		}
		for (i = 0; i < count && (values[i].siid != siid || values[i].piid != piid); i++)
			;
		SELFTEST_ASSERT(i < count);
		if (i == count)
			return;
		MIoT_TestReceive(va("result %i %i 0 %s\r", siid, piid, values[i].value));
		MIoT_TestExpect("ok\r");
	}
	SELFTEST_ASSERT(attempt < 64);
}

static void MIoT_TestFanPresets(void) {
	static const miotTestValue_t values[] = {
		{2, 1, "true"},
		{2, 5, "37"},
		{2, 6, "true"},
		{2, 7, "90"},
		{2, 3, "1"},
		{2, 4, "3"},
		{5, 1, "false"},
		{11, 1, "false"},
	};
	const int valueCount = sizeof(values) / sizeof(values[0]);
	char name[64];
	int i;
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("miot-test", "bekens");
	CFG_SetDeviceName("miot-fan");
	SIM_UART_InitReceiveRingBuffer(8192);
	CMD_ExecuteCommand("startDriver MIoT", 0);
	CMD_ExecuteCommand("miotMap 2 1 1 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 5 2 int 1 100 1", 0);
	CMD_ExecuteCommand("miotMap 2 6 3 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 7 4 int 30 150 1 30", 0);
	CMD_ExecuteCommand("miotMap 2 3 5 int 0 2 1", 0);
	CMD_ExecuteCommand("miotMap 2 4 6 int 1 4 1", 0);
	CMD_ExecuteCommand("miotMap 5 1 10 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 11 1 11 bool 0 1 0", 0);
	CMD_ExecuteCommand("miotFan 1 2 3 4", 0);
	CMD_ExecuteCommand("miotFanEnum preset 5 Direct Natural Sleep", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanProfiles Natural", 0) == CMD_RES_BAD_ARGUMENT);
	// A profile named like another preset would be unselectable once merged.
	CMD_ExecuteCommand("miotFanEnum profile 6 Lakeside Sleep Orchard Terraced_Field", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanProfiles Natural", 0) == CMD_RES_BAD_ARGUMENT);
	CMD_ExecuteCommand("miotFanEnum profile 6 Lakeside Campsite Orchard Terraced_Field", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanProfiles Breeze", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanProfiles Natural", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 11 Child_lock", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 5 Mode", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 3 Oscillation", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 10 _Light", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 10 Light", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 10 Indicator_light", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 10 4", 0) == CMD_RES_BAD_ARGUMENT);

	// The profiles replace Natural in the preset list, and the separate select is withdrawn.
	MIoT_OnHassDiscovery("homeassistant");
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(9, false);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/fan/miot-fan_fan/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING_NESTED_ARRAY(NULL, "pr_modes", 0, "Direct");
	SELFTEST_ASSERT_JSON_VALUE_STRING_NESTED_ARRAY(NULL, "pr_modes", 1, "Lakeside");
	SELFTEST_ASSERT_JSON_VALUE_STRING_NESTED_ARRAY(NULL, "pr_modes", 4, "Terraced Field");
	SELFTEST_ASSERT_JSON_VALUE_STRING_NESTED_ARRAY(NULL, "pr_modes", 5, "Sleep");
	SELFTEST_ASSERT_JSON_VALUE_STRING_NESTED_ARRAY(NULL, "pr_modes", 6, "");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/select/miot-fan_select_pr/config", "", true);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/switch/miot-fan_relay_10/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "name", "Indicator light");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "entity_category", "config");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "cmd_t", "cmnd/miot-test/miotSet");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "cmd_tpl", "5 1 {{value}}");
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "val_tpl", "{{ 'true' if value_json.s10 else 'false' }}");

	// In Natural mode the state names the profile, otherwise the mode.
	SIM_ClearMQTTHistory();
	MIoT_TestDrain(values, valueCount);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-test/miot/fan/get", "{\"power\":true,\"speed\":37,\"oscillation\":true,\"angle\":90,\"mode\":1,\"profile\":3,\"preset\":\"Orchard\",\"s10\":false}", true);
	MIoT_TestReceive("properties_changed 2 3 2 5 1 true\r");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-test/miot/fan/get", "{\"power\":true,\"speed\":37,\"oscillation\":true,\"angle\":90,\"mode\":2,\"profile\":3,\"preset\":\"Sleep\",\"s10\":true}", true);

	// A profile shares one frame with the mode it belongs to, and both are read back.
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Terraced Field", 0) == CMD_RES_OK);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down set_properties 2 3 1 2 4 4\r");
	MIoT_TestReceive("result 2 3 0 2 4 0\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 3\r");
	MIoT_TestReceive("result 2 3 0 1\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 4\r");
	MIoT_TestReceive("result 2 4 0 4\r");
	MIoT_TestExpect("ok\r");

	// A rejected profile still reads both back; a result missing a property is refused.
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Lakeside", 0) == CMD_RES_OK);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down set_properties 2 3 1 2 4 1\r");
	MIoT_TestReceive("result 2 3 0 2 4 -4005\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 3\r");
	MIoT_TestReceive("result 2 3 0 1\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 4\r");
	MIoT_TestReceive("result 2 4 0 4\r");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Campsite", 0) == CMD_RES_OK);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down set_properties 2 3 1 2 4 2\r");
	MIoT_TestReceive("result 2 3 0\rget_down\r");
	MIoT_TestExpect("error\rdown get_properties 2 3\r");
	MIoT_TestReceive("result 2 3 0 1\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 4\r");
	MIoT_TestReceive("result 2 4 0 2\r");
	MIoT_TestExpect("ok\r");

	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Direct", 0) == CMD_RES_OK);
	MIoT_TestWrite(3, "0");
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Natural", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset terraced field", 0) == CMD_RES_BAD_ARGUMENT);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");

	// Without room for both writes, neither is queued.
	for (i = 0; i < 15; i++)
		SELFTEST_ASSERT(CMD_ExecuteCommand(i % 2 ? "miotSet 2 6 true" : "miotSet 2 6 false", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Lakeside", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Sleep", 0) == CMD_RES_OK);
	for (i = 0; i < 15; i++)
		MIoT_TestWrite(6, i % 2 ? "true" : "false");
	MIoT_TestWrite(3, "2");
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");

	// Rebinding a list undoes the merge and brings the select back.
	CMD_ExecuteCommand("miotFanEnum profile 6 Lakeside Campsite Orchard Terraced_Field", 0);
	MIoT_OnHassDiscovery("homeassistant");
	SIM_ClearMQTTHistory();
	Sim_RunSeconds(9, false);
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/fan/miot-fan_fan/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING_NESTED_ARRAY(NULL, "pr_modes", 1, "Natural");
	SELFTEST_ASSERT_HAS_MQTT_JSON_SENT("homeassistant/select/miot-fan_select_pr/config", false);
	SELFTEST_ASSERT_JSON_VALUE_STRING(NULL, "name", "Natural wind profile");
	MIoT_TestDrain(values, valueCount);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset Natural", 0) == CMD_RES_OK);
	MIoT_TestWrite(3, "1");

	// Individually valid label/client lengths can exceed the discovery JSON budget once merged.
	// Rejection must keep the separate profile select.
	memset(name, 'x', sizeof(name) - 1);
	name[sizeof(name) - 1] = 0;
	CFG_SetDeviceName(name);
	CFG_SetMQTTClientId(name);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum preset 5 AAAAAAAAAAAAAAAAAAAAAAA BBBBBBBBBBBBBBBBBBBBBBB CCCCCCCCCCCCCCCCCCCCCCC", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanEnum profile 6 DDDDDDDDDDDDDDDDDDDDDDD EEEEEEEEEEEEEEEEEEEEEEE FFFFFFFFFFFFFFFFFFFFFFF GGGGGGGGGGGGGGGGGGGGGGG", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanProfiles BBBBBBBBBBBBBBBBBBBBBBB", 0) == CMD_RES_BAD_ARGUMENT);
	MIoT_TestDrain(values, valueCount);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset BBBBBBBBBBBBBBBBBBBBBBB", 0) == CMD_RES_OK);
	MIoT_TestWrite(3, "1");
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanPreset DDDDDDDDDDDDDDDDDDDDDDD", 0) == CMD_RES_BAD_ARGUMENT);
	CFG_SetDeviceName("miot-fan");
	CFG_SetMQTTClientId("miot-test");

	CMD_ExecuteCommand("miotFan off", 0);
	Sim_RunSeconds(9, false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/switch/miot-fan_relay_10/config", "", true);
	// Off keeps the bindings, and the startup lines run again without using up switch slots.
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFan 1 2 3 4", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 10 Indicator_light", 0) == CMD_RES_OK);
	CMD_ExecuteCommand("miotMap 7 1 12 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 7 2 13 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 7 3 14 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 7 4 15 bool 0 1 1", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 12 A", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 13 B", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 14 C", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotFanSwitch 15 D", 0) == CMD_RES_BAD_ARGUMENT);
	CMD_ExecuteCommand("miotFan off", 0);
	Sim_RunSeconds(9, false);
	CMD_ExecuteCommand("stopDriver MIoT", 0);
}

static void MIoT_TestNetworkState(void) {
	mqtt_client_t *client;
	int i, testing;
	MIoT_TestSetup();
	CMD_ExecuteCommand("miotMap 2 6 4 bool 0 1 1", 0);
	CMD_ExecuteCommand("miotMap 2 7 5 int 30 150 1 30", 0);
	CMD_ExecuteCommand("miotFan 1 2 4 5", 0);
	CFG_SetMQTTClientId("miot-network");
	Main_OnWiFiStatusChange(WIFI_STA_CONNECTED);
	MQTT_init();
	for (i = 0; i < 20; i++)
		MQTT_RunEverySecondUpdate();
	SELFTEST_ASSERT(MQTT_IsReady());
	client = mqtt_client;

	// Connection changes wait for a poll; the MCU's entry burst is not a result.
	DRV_RunQuickTick();
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down MIIO_net_change cloud\r");
	MIoT_TestReceive("properties_changed 1 5 \"\"\rproperties_changed 13 3 \"a_b_c_d_e_f_g_h\"\rproperties_changed 2 1 true 2 5 58 2 6 false 2 7 90\r");
	MIoT_TestExpect("ok\rok\rok\r");
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SELFTEST_ASSERT_CHANNEL(2, 58);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miot-network/miot/fan/get", "{\"power\":true,\"speed\":58,\"oscillation\":false,\"angle\":90}", true);
	MIoT_TestReceive("get_down\rresult 2 6 0 false\rget_down\rresult 2 7 0 90\rget_down\r");
	MIoT_TestExpect("down get_properties 2 6\rok\rdown get_properties 2 7\rok\rdown none\r");

	// Coalesce changes before a poll and avoid repeating an unchanged announcement.
	Main_OnWiFiStatusChange(WIFI_STA_DISCONNECTED);
	Main_OnWiFiStatusChange(WIFI_STA_CONNECTED);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");
	// The fake connect leaves an allocated, disconnected client. Briefly use its
	// real status, without running network ticks or opening a socket.
	testing = g_bDoingUnitTestsNow;
	g_bDoingUnitTestsNow = 0;
	MIoT_TestReceive("net\rget_down\r");
	g_bDoingUnitTestsNow = testing;
	MIoT_TestExpect("local\rdown none\r");
	SELFTEST_ASSERT(mqtt_client == client);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down MIIO_net_change cloud\r");
	mqtt_client = NULL;
	MIoT_TestReceive("get_down\rget_down\r");
	MIoT_TestExpect("down MIIO_net_change local\rdown none\r");
	mqtt_client = client;
	// A direct net reply also synchronizes the state, without a duplicate command.
	MIoT_TestReceive("net\rget_down\r");
	MIoT_TestExpect("cloud\rdown none\r");

	// A broker loss cannot displace the independent read after a write.
	CMD_ExecuteCommand("miotSet 2 5 37", 0);
	MIoT_TestReceive("get_down\rresult 2 5 0\r");
	MIoT_TestExpect("down set_properties 2 5 37\rok\r");
	mqtt_client = NULL;
	MIoT_TestReceive("get_down\rresult 2 5 0 58\rget_down\r");
	MIoT_TestExpect("down get_properties 2 5\rok\rdown MIIO_net_change local\r");
	SELFTEST_ASSERT_CHANNEL(2, 58);
	CMD_ExecuteCommand("miotSet 2 1 false", 0);
	mqtt_client = client;
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down MIIO_net_change cloud\r");
	MIoT_TestReceive("properties_changed 1 5 \"\"\rproperties_changed 2 5 75\rget_down\r");
	MIoT_TestExpect("ok\rok\rdown set_properties 2 1 false\r");
	SELFTEST_ASSERT_CHANNEL(2, 75);
	MIoT_TestReceive("result 2 1 0\rget_down\rresult 2 1 0 false\r");
	MIoT_TestExpect("ok\rdown get_properties 2 1\rok\r");

	// A stale broker connection cannot mask station loss. Either SSID provisions it.
	Main_OnWiFiStatusChange(WIFI_STA_DISCONNECTED);
	MIoT_TestReceive("get_down\rnet\r");
	MIoT_TestExpect("down MIIO_net_change offline\roffline\r");
	CFG_SetWiFiSSID("");
	CFG_SetWiFiSSID2("miot-alternate");
	MIoT_TestReceive("net\r");
	MIoT_TestExpect("offline\r");
	CFG_SetWiFiSSID2("");
	MIoT_TestReceive("get_down\rnet\r");
	MIoT_TestExpect("down MIIO_net_change unprov\runprov\r");
	CFG_SetWiFiSSID("miot-test");
	Main_OnWiFiStatusChange(WIFI_STA_CONNECTED);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down MIIO_net_change cloud\r");

	// MCU and driver restarts synchronize even if the MCU omits an initial net query.
	MIoT_TestReceive("model test\rget_down\rget_down\r");
	MIoT_TestExpect("ok\rdown MIIO_net_change cloud\rdown get_properties 2 1\r");
	CMD_ExecuteCommand("stopDriver MIoT", 0);
	CMD_ExecuteCommand("startDriver MIoT", 0);
	MIoT_TestReceive("get_down\rget_down\r");
	MIoT_TestExpect("down MIIO_net_change cloud\rdown none\r");

	// AP mode wins even when the shared Wi-Fi flag and MQTT client look connected.
	CMD_ExecuteCommand("OpenAP", 0);
	for (i = 0; i < 5; i++)
		Main_OnEverySecond();
	SELFTEST_ASSERT(Main_IsOpenAccessPointMode());
	Main_OnWiFiStatusChange(WIFI_AP_CONNECTED);
	SELFTEST_ASSERT(MQTT_IsReady());
	MIoT_TestReceive("get_down\rnet\r");
	MIoT_TestExpect("down MIIO_net_change uap\ruap\r");
	CMD_ExecuteCommand("miotAllowNetworkReset 1", 0);
	MIoT_TestReceive("restore\rnet\r");
	MIoT_TestExpect("ok\runprov\r");
	RESET_ScheduleModuleReset(0);
	CMD_ExecuteCommand("stopDriver MIoT", 0);
	Main_ConnectToWiFiNow();
}

void Test_MIoT(void) {
	int i;
	MIoT_TestCallbacks();
	MIoT_TestSustainedPolling();
	MIoT_TestSetup();
	// Mapping and outgoing values have strict syntax, types and bounds.
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 1 4 bool 0 1 1", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 3 1 int 0 2 1", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 3 64 int 0 2 1", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 3 4 bool 0 2 1", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 3 4 int 0 2 1 extra", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 0", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 101", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 300", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 999999999999999999999", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 37x", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 1 trueish", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 1 2", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 2 1", 0) == CMD_RES_ERROR);
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");
	// Write success cannot establish state; notifications and reads do.
	SELFTEST_ASSERT(CMD_ExecuteCommand("MIOTSET 2 1 true", 0) == CMD_RES_OK);
	MIoT_TestReceive("get_down\rresult 2 1 0\r");
	MIoT_TestExpect("down set_properties 2 1 true\rok\r");
	SELFTEST_ASSERT_CHANNEL(1, 0);
	MIoT_TestReceive("properties_changed 2 1 true 2 5 37 99 1 7\r");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SELFTEST_ASSERT_CHANNEL(2, 37);
	MIoT_TestReceive("get_down\rresult 2 1 0 true\rget_down\r");
	MIoT_TestExpect("down get_properties 2 1\rok\rdown none\r");
	// No echo writes from received channel state.
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down none\r");
	// Atomic validation: malformed tuples never partly publish state.
	MIoT_TestReceive("properties_changed 2 1 false 2 5 garbage\r");
	MIoT_TestExpect("error\r");
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SELFTEST_ASSERT_CHANNEL(2, 37);
	MIoT_TestReceive("properties_changed 2 1 false 2 5\r");
	MIoT_TestExpect("error\r");
	SELFTEST_ASSERT_CHANNEL(1, 1);
	MIoT_TestReceive("properties_changed 2 1 trueish\r");
	MIoT_TestExpect("error\r");
	// Unsolicited/stale results cannot change state.
	MIoT_TestReceive("result 2 1 0 false\r");
	MIoT_TestExpect("error\r");
	SELFTEST_ASSERT_CHANNEL(1, 1);
	// A silently ignored write still gets a readback at the next poll.
	CMD_ExecuteCommand("miotSet 2 5 100", 0);
	MIoT_TestReceive("get_down\rget_down\r");
	MIoT_TestExpect("down set_properties 2 5 100\rdown get_properties 2 5\r");
	MIoT_TestReceive("result 2 5 0 37\rget_down\r");
	MIoT_TestExpect("ok\rdown none\r");
	SELFTEST_ASSERT_CHANNEL(2, 37);
	// Property errors omit read values. Write errors can have side effects.
	CMD_ExecuteCommand("miotSet 2 5 100", 0);
	MIoT_TestReceive("get_down\rresult 2 5 -4005\rget_down\rresult 2 5 -4003\rget_down\r");
	MIoT_TestExpect("down set_properties 2 5 100\rok\rdown get_properties 2 5\rok\rdown none\r");
	// Missing replies time out without replaying a write.
	CMD_ExecuteCommand("miotSet 2 5 100", 0);
	MIoT_TestReceive("get_down\r");
	MIoT_TestExpect("down set_properties 2 5 100\r");
	g_timeMs += 3001;
	MIoT_RunEverySecond();
	MIoT_TestReceive("get_down\rresult 2 5 0 37\rget_down\r");
	MIoT_TestExpect("down get_properties 2 5\rok\rdown none\r");
	// Partial lines remain buffered, while incomplete timed-out frames are
	// discarded through the next CR, rather than executing a valid-looking tail.
	MIoT_TestReceive("properties_changed 2 1 fal");
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	MIoT_TestReceive("se\r\n");
	MIoT_TestExpect("ok\r");
	SELFTEST_ASSERT_CHANNEL(1, 0);
	MIoT_TestReceive("properties_changed 2 1 ");
	g_timeMs += 3001;
	MIoT_TestReceive("true\rget_down\r");
	MIoT_TestExpect("error\rdown none\r");
	SELFTEST_ASSERT_CHANNEL(1, 0);
	// Oversize and non-ASCII/control data recover only at a frame boundary.
	for (i = 0; i < 600; i++)
		UART_AppendByteToReceiveRingBuffer('x');
	MIoT_TestReceive("\rget_down\r");
	MIoT_TestExpect("error\rdown none\r");
	MIoT_TestReceive("properties_changed 2 1 \001true\rget_down\r");
	MIoT_TestExpect("error\rdown none\r");
	SELFTEST_ASSERT_CHANNEL(1, 0);
	// Backpressure is bounded and preserves already queued work.
	for (i = 0; i < 16; i++)
		SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 37", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 100", 0) == CMD_RES_ERROR);
	// MCU restart drops pre-reset writes and refreshes state.
	MIoT_TestReceive("model xiaomi.fan.p45\rnet\rget_down\r");
	MIoT_TestExpect("ok\roffline\rdown get_properties 2 1\r");
	MIoT_TestReceive("result 2 1 0 false\rget_down\rresult 2 5 0 1\rget_down\rresult 2 2 0 0\rget_down\r");
	MIoT_TestExpect("ok\rdown get_properties 2 5\rok\rdown get_properties 2 2\rok\rdown none\r");
	SELFTEST_ASSERT_CHANNEL(2, 1);
	// Lifecycle shutdown and UART ownership changes must not consume another
	// driver's bytes or emit replies on its UART.
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotMap 2 7 4 int 30 150 1 30", 0) == CMD_RES_OK);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 7 45", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 7 60", 0) == CMD_RES_OK);
	UART_InitUART(9600, 0, false);
	MIoT_TestReceive("get_down\r");
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	SELFTEST_ASSERT(UART_GetDataSize() == 9);
	CMD_ExecuteCommand("stopDriver MIoT", 0);
	SELFTEST_ASSERT(CMD_ExecuteCommand("miotSet 2 5 37", 0) == CMD_RES_BAD_ARGUMENT);
	SELFTEST_ASSERT_HAS_UART_EMPTY();
	MIoT_TestNetworkReset();
	MIoT_TestFanDiscovery();
	MIoT_TestFanPublishing();
	MIoT_TestSpeedQueue();
	MIoT_TestFanEnums();
	MIoT_TestFanPresets();
	MIoT_TestNetworkState();
}
#endif
#endif
