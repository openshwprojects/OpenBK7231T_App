#ifdef WINDOWS

#include "selftest_local.h"
#include "../hal/hal_wifi.h"
#include "../mqtt/new_mqtt.h"

void SIM_ClearAndPrepareForMQTTTesting(const char *clientName, const char *groupName) {
	SIM_ClearOBK(0);
	SIM_ClearMQTTHistory();
	Main_OnWiFiStatusChange(WIFI_STA_CONNECTED);
	CFG_SetMQTTClientId(clientName);
	CFG_SetMQTTGroupTopic(groupName);
#if ENABLE_MQTT
	MQTT_init();

	for (int i = 0; i < 20; i++) {
		MQTT_RunEverySecondUpdate();
	}
#endif
}
void Test_MQTT_Get_And_Reply() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("myTestDevice", "bekens");
	char buffer[512];
	char buffer2[512];

	int maxChannelsToTest = CHANNEL_MAX;

	for (int i = 0; i < maxChannelsToTest; i++) {
		sprintf(buffer, "setChannel %i %i", i, (i * 7 + 10));
		CMD_ExecuteCommand(buffer, 0);
	}

	SIM_ClearMQTTHistory();
	for (int i = 0; i < maxChannelsToTest; i++) {
		// send get
		sprintf(buffer2, "myTestDevice/%i/get", i);
		SIM_SendFakeMQTT(buffer2, "");

		// expect get reply
		int expected = (i * 7 + 10);
		sprintf(buffer, "%i", expected);
		sprintf(buffer2, "myTestDevice/%i/get", i);
		SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(buffer2, buffer, false);
		SIM_ClearMQTTHistory();
	}
	// Cancellation matches the complete topic/channel and preserves queue accounting.
	MQTT_QueuePublish("cancel-test", "state", "stale-1", OBK_PUBLISH_FLAG_RETAIN);
	MQTT_QueuePublish("cancel-test", "state", "stale-2", OBK_PUBLISH_FLAG_RETAIN);
	MQTT_QueuePublish("cancel-test", "state-other", "keep", OBK_PUBLISH_FLAG_RETAIN);
	SELFTEST_ASSERT(MQTT_CancelQueuedPublish("cancel-test", "state"));
	SELFTEST_ASSERT(MQTT_CancelQueuedPublish("cancel-test", "state"));
	MQTT_QueuePublish("cancel-test", "state", "fresh", OBK_PUBLISH_FLAG_RETAIN);
	Sim_RunSeconds(4, false);
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString("cancel-test/state", "stale-1", true));
	SELFTEST_ASSERT(!SIM_CheckMQTTHistoryForString("cancel-test/state", "stale-2", true));
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("cancel-test/state-other", "keep", true);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("cancel-test/state", "fresh", true);
}
static int lifecycleCallbackCount;

static int Test_MQTT_LifecycleCallback(obk_mqtt_request_t *request) {
	(void)request;
	lifecycleCallbackCount++;
	return 1;
}

void Test_MQTT_CallbackLifecycle(void) {
	SIM_ClearAndPrepareForMQTTTesting("lifecycleDevice", "");
	SELFTEST_ASSERT(MQTT_RegisterCallback("lifecycleDevice/", "lifecycleDevice/custom/route", 99, Test_MQTT_LifecycleCallback) == 0);
	lifecycleCallbackCount = 0;
	SIM_SendFakeMQTT("lifecycleDevice/custom/route", "1");
	SELFTEST_ASSERT(lifecycleCallbackCount == 1);

	SELFTEST_ASSERT(MQTT_RemoveCallback(99) == 1);
	SIM_SendFakeMQTT("lifecycleDevice/custom/route", "1");
	SELFTEST_ASSERT(lifecycleCallbackCount == 1);

	MQTT_InitCallbacks();
	SIM_SendFakeMQTT("lifecycleDevice/custom/route", "1");
	SELFTEST_ASSERT(lifecycleCallbackCount == 1);
	SELFTEST_ASSERT(MQTT_RegisterCallback("lifecycleDevice/", "lifecycleDevice/custom/route", 99, Test_MQTT_LifecycleCallback) == 0);
	SIM_SendFakeMQTT("lifecycleDevice/custom/route", "1");
	SELFTEST_ASSERT(lifecycleCallbackCount == 2);
}
#if ENABLE_MQTT
static int mqttTopicSpyCalls;

static int Test_MQTT_TopicSpy(obk_mqtt_request_t* request) {
	(void)request;
	mqttTopicSpyCalls++;
	return 1;
}

// Direct receive queue injection. The fake-online client bypasses lwIP.
static int Test_PostFragment(const char *topic, const char *data, int len, bool last) {
	return MQTT_Post_Received(topic, strlen(topic), (const unsigned char *)data, len, last);
}

static void Test_MQTT_ReceiveFragments(void) {
	const char *add = "cmnd/frag/addChannel";
	const char *set = "frag/4/set";
	// MQTT_RX_BUFFER_MAX reserves one byte. Each record has two 16-bit lengths.
	enum { ringSize = 4096, overhead = 4 };
	extern int mqtt_rx_buffer_head;
	static const char padding[ringSize] = { 0 };

	SIM_ClearAndPrepareForMQTTTesting("frag", "");
	// The trailing digit is outside the supplied length. A duplicate adds twice.
	SELFTEST_ASSERT(Test_PostFragment(add, "4 129", 4, true));
	Sim_RunFrames(2, false);
	SELFTEST_ASSERT_CHANNEL(4, 12);
	SELFTEST_ASSERT(Test_PostFragment(add, "4 1", 3, false));
	Sim_RunFrames(1, false);
	SELFTEST_ASSERT_CHANNEL(4, 12);
	SELFTEST_ASSERT(Test_PostFragment(add, "2", 1, true));
	Sim_RunFrames(2, false);
	SELFTEST_ASSERT_CHANNEL(4, 24);

	// Position the payload length across the ring boundary without changing
	// queue internals. An unhandled one-character topic costs five bytes.
	int skip = (ringSize - 1 - 2 - (int)strlen(add) - mqtt_rx_buffer_head + ringSize) % ringSize;
	if (skip && skip < overhead + 1) {
		SELFTEST_ASSERT(Test_PostFragment("_", "", 0, true));
		Sim_RunFrames(1, false);
		skip += ringSize - (overhead + 1);
	}
	if (skip) {
		SELFTEST_ASSERT(Test_PostFragment("_", padding, skip - overhead - 1, true));
		Sim_RunFrames(1, false);
	}
	SELFTEST_ASSERT(Test_PostFragment(add, "4 ", 2, false));
	Sim_RunFrames(1, false);
	SELFTEST_ASSERT(Test_PostFragment(add, "1", 1, false));
	Sim_RunFrames(1, false);
	SELFTEST_ASSERT_CHANNEL(4, 24);
	SELFTEST_ASSERT(Test_PostFragment(add, "2", 1, true));
	Sim_RunFrames(2, false);
	SELFTEST_ASSERT_CHANNEL(4, 36);

	// Whether or not the older record is drained early, it must run first.
	SELFTEST_ASSERT(Test_PostFragment(set, "50", 2, true));
	SELFTEST_ASSERT(Test_PostFragment(add, "4 1", 3, false));
	Sim_RunFrames(1, false);
	SELFTEST_ASSERT(CHANNEL_Get(4) == 36 || CHANNEL_Get(4) == 50);
	SELFTEST_ASSERT(Test_PostFragment(add, "2", 1, true));
	SELFTEST_ASSERT(Test_PostFragment(set, "", 0, true));
	SELFTEST_ASSERT(Test_PostFragment(add, "4 3", 3, true));
	Sim_RunFrames(2, false);
	SELFTEST_ASSERT_CHANNEL(4, 65);

	// Fill the last usable byte, then fail an append. Only the partial
	// message should roll back. Reuse the space before draining the queue.
	int used = overhead + (int)strlen(add) + 3;
	SELFTEST_ASSERT(Test_PostFragment(add, "4 7", 3, true));
	SELFTEST_ASSERT(Test_PostFragment(add, "4 9", 3, false));
	SELFTEST_ASSERT(Test_PostFragment(add, padding, ringSize - 1 - 2 * used, false));
	SELFTEST_ASSERT(!Test_PostFragment(add, "9", 1, true));
	SELFTEST_ASSERT(!Test_PostFragment(set, padding, ringSize - 1 - used - overhead - (int)strlen(set) + 1, true));
	SELFTEST_ASSERT(Test_PostFragment(add, "4 2", 3, true));
	Sim_RunFrames(2, false);
	SELFTEST_ASSERT_CHANNEL(4, 74);
}


static void Test_MQTT_ChannelTopicOwnership(void) {
	static const struct {
		const char *topic;
		const char *payload;
	} unowned[] = {
		{"Big_Lamp1/led_temperature/set", "270"},
		{"Big_Lamp1/led_dimmer/set", "50"},
		{"Big_Lamp1/notANumber/set", "1"},
		{"Big_Lamp1/1extra/set", "1"},
		{"Big_Lamp1//set", "1"},
		{"Big_Lamp1/+1/set", "1"},
		{"Big_Lamp1/-0/set", "1"},
		{"Big_Lamp1/ 1/set", "1"},
		{"Big_Lamp1/1 /set", "1"},
		{"Big_Lamp1/1.5/set", "1"},
		{"Big_Lamp1/1/", "1"},
		{"Big_Lamp1/1/notset", "1"},
		{"Big_Lamp1/1/set/extra", "1"},
		{"Big_Lamp1/1//set", "1"},
		{"Big_Lamp1/999/set", "1"},
		{"Big_Lamp1/2147483648/set", "1"},
		{"Big_Lamp1/9999999999999999999999999999999999999999/set", "1"},
		{"room/lights/notANumber/set", "1"},
		{"room/lights/1extra/set", "1"},
		{"Big_Lamp1/notANumber/get", ""},
		{"Big_Lamp1/1extra/get", ""},
		{"Big_Lamp1/1extra/get", "123"},
		{"Big_Lamp1/custom/get", "123"},
		{"Big_Lamp1//get", ""},
		{"Big_Lamp1/+1/get", ""},
		{"Big_Lamp1/-0/get", ""},
		{"Big_Lamp1/ 1/get", ""},
		{"Big_Lamp1/1/get/extra", ""},
		{"Big_Lamp1/2147483648/get", ""},
		{"Big_Lamp1/9999999999999999999999999999999999999999/get", ""},
		{"Big_Lamp1/led_dimmerExtra/get", ""},
		{"Big_Lamp1/led_dimmerExtra/get", "123"},
		{"Big_Lamp1/led_temperatureXYZ/get", ""},
		{"Big_Lamp1/led_temperatureXYZ/get", "123"},
		{"Big_Lamp1/infrared/send", "123"},
		{"otherClient/1/set", "1"},
		{"Big_Lamp1/1", "1"},
	};
	static const struct {
		const char *operation;
		const char *payload;
	} outOfRange[] = {{"set", "1"}, {"get", ""}, {"get", "123"}};

	SIM_ClearAndPrepareForMQTTTesting("Big_Lamp1", "room/lights");
	SIM_SendFakeMQTT("Big_Lamp1/0/set", "17");
	SIM_SendFakeMQTT("room/lights/01/set", "29");
	SELFTEST_ASSERT_CHANNEL(0, 17);
	SELFTEST_ASSERT_CHANNEL(1, 29);

	const int edgeChannels[] = {32, 33, CHANNEL_MAX - 1};
	for (size_t i = 0; i < sizeof(edgeChannels) / sizeof(edgeChannels[0]); i++) {
		char setTopic[64];
		char getTopic[64];
		char value[16];
		snprintf(setTopic, sizeof(setTopic), "Big_Lamp1/%d/set", edgeChannels[i]);
		snprintf(getTopic, sizeof(getTopic), "Big_Lamp1/%d/get", edgeChannels[i]);
		snprintf(value, sizeof(value), "%d", edgeChannels[i] + 100);
		SIM_ClearMQTTHistory();
		SIM_SendFakeMQTT(setTopic, value);
		SELFTEST_ASSERT_CHANNEL(edgeChannels[i], edgeChannels[i] + 100);
		SIM_ClearMQTTHistory();
		SIM_SendFakeMQTT(getTopic, "");
		SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(getTopic, value, false);
	}

	// Temporarily replace the last built-in callback (HA status). Restoring the
	// table via MQTT_init avoids leaving a hole from removing a new callback.
	int result = MQTT_RegisterCallback("", "homeassistant/+", 8, Test_MQTT_TopicSpy);
	SELFTEST_ASSERT(result == 0);

	for (size_t i = 0; i < sizeof(unowned) / sizeof(unowned[0]); i++) {
		SIM_ClearMQTTHistory();
		mqttTopicSpyCalls = 0;
		// This helper enters dispatch directly, even for topics the broker
		// would filter out, such as those without a suffix.
		SIM_SendFakeMQTT(unowned[i].topic, unowned[i].payload);
		SELFTEST_ASSERT_CHANNEL(0, 17);
		SELFTEST_ASSERT_CHANNEL(1, 29);
		SELFTEST_ASSERT(mqttTopicSpyCalls == 1);
		SELFTEST_ASSERT(!SIM_GetMQTTHistoryString("Big_Lamp1/0/get", false));
		SELFTEST_ASSERT(!SIM_GetMQTTHistoryString("Big_Lamp1/1/get", false));
		SELFTEST_ASSERT(!SIM_GetMQTTHistoryString("Big_Lamp1/led_", true));
	}

	for (size_t i = 0; i < sizeof(outOfRange) / sizeof(outOfRange[0]); i++) {
		char topic[64];
		snprintf(topic, sizeof(topic), "Big_Lamp1/%d/%s", CHANNEL_MAX, outOfRange[i].operation);
		mqttTopicSpyCalls = 0;
		SIM_SendFakeMQTT(topic, outOfRange[i].payload);
		SELFTEST_ASSERT(mqttTopicSpyCalls == 1);
	}

	mqttTopicSpyCalls = 0;
	SIM_ClearMQTTHistory();
	SIM_SendFakeMQTT("Big_Lamp1/01/get", "123");
	SELFTEST_ASSERT(mqttTopicSpyCalls == 1);
	SELFTEST_ASSERT(!SIM_GetMQTTHistoryString("Big_Lamp1/1/get", false));
	SIM_SendFakeMQTT("Big_Lamp1/01/get", "");
	SELFTEST_ASSERT(mqttTopicSpyCalls == 1);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("Big_Lamp1/1/get", "29", false);

	SIM_SendFakeMQTT("room/lights/1/set", "toggle");
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SIM_SendFakeMQTT("cmnd/room/lights/setChannel", "1 42");
	SELFTEST_ASSERT_CHANNEL(1, 42);
	SELFTEST_ASSERT(mqttTopicSpyCalls == 1);

#if ENABLE_LED_BASIC
	// Let the existing LED publication deduplication window expire.
	Sim_RunFrames(20, false);
	SIM_ClearMQTTHistory();
	mqttTopicSpyCalls = 0;
	SIM_SendFakeMQTT("Big_Lamp1/LeD_DiMmEr/get", "123");
	SELFTEST_ASSERT(mqttTopicSpyCalls == 1);
	SELFTEST_ASSERT(!SIM_GetMQTTHistoryString("Big_Lamp1/led_dimmer/get", false));
	SIM_SendFakeMQTT("Big_Lamp1/LeD_DiMmEr/get", "");
	SELFTEST_ASSERT(mqttTopicSpyCalls == 1);
	SELFTEST_ASSERT(SIM_GetMQTTHistoryString("Big_Lamp1/led_dimmer/get", false));
#endif

	MQTT_init();
}
#endif

static void Test_MQTT_Channels_EmptyPayload() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("myTestDevice", "bekens");

	PIN_SetPinRoleForPinIndex(9, IOR_Relay);
	PIN_SetPinChannelForPinIndex(9, 1);

	CMD_ExecuteCommand("setChannel 1 1", 0);
	CMD_ExecuteCommand("setChannel 5 42", 0);
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SELFTEST_ASSERT_CHANNEL(5, 42);
	SIM_ClearMQTTHistory();

	// An empty payload (e.g. a retained message being cleared) must not change the channel
	SIM_SendFakeMQTTRawChannelSet(1, "");
	SELFTEST_ASSERT_CHANNEL(1, 1);
	SIM_SendFakeMQTTRawChannelSet(5, "");
	SELFTEST_ASSERT_CHANNEL(5, 42);

	// A real value is still applied afterwards
	SIM_SendFakeMQTTRawChannelSet(5, "7");
	SELFTEST_ASSERT_CHANNEL(5, 7);
	SIM_SendFakeMQTTRawChannelSet(1, "0");
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SIM_SendFakeMQTTRawChannelSet(1, "toggle");
	SELFTEST_ASSERT_CHANNEL(1, 1);
}

void Test_MQTT_Channels() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("myTestDevice", "bekens");

	PIN_SetPinRoleForPinIndex(9, IOR_Relay);
	PIN_SetPinChannelForPinIndex(9, 1);

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	SIM_SendFakeMQTTRawChannelSet(1, "toggle");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	SIM_SendFakeMQTTRawChannelSet(1, "toggle");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	SIM_SendFakeMQTTRawChannelSet(1, "toggle");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("publish myTestVal 123", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/myTestVal/get", "123", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	CMD_ExecuteCommand("setChannel 15 505", 0);
	// This should trigger MQTT publish
	CMD_ExecuteCommand("publish anotherVal $CH15", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/anotherVal/get", "505", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("publishInt anotherVal $CH15*10", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/anotherVal/get", "5050", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("myTestDevice/anotherVal/get", 5050, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("publishFloat nextVal $CH15*0.001", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("myTestDevice/nextVal/get", 0.505f, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("addEventHandler OnChannelChange 20 publishFloat myAliasedVal $CH20*0.1", 0);
	CMD_ExecuteCommand("setChannel 20 5", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("myTestDevice/myAliasedVal/get", 0.5f, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// next test
	CMD_ExecuteCommand("setChannel 20 123", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("myTestDevice/myAliasedVal/get", 12.3f, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	// This should trigger MQTT publish
	// Third arg - [Topic][Value][bOptionalSkipPrefixAndSuffix]
	CMD_ExecuteCommand("publishInt test 123", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/test/get", "123", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("myTestDevice/test/get", 123, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
	// Third arg - [Topic][Value][bOptionalSkipPrefixAndSuffix]
	CMD_ExecuteCommand("publishInt myTestDevice/test 123 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/test", "123", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("myTestDevice/test", 123, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
	// Third arg - [Topic][Value][bOptionalSkipPrefixAndSuffix]
	CMD_ExecuteCommand("setChannel 0 123", 0);
	CMD_ExecuteCommand("setChannel 1 456", 0);

	Tokenizer_TokenizeString("$CH0", TOKENIZER_ALLOW_QUOTES | TOKENIZER_ALLOW_ESCAPING_QUOTATIONS);
	SELFTEST_ASSERT(strcmp(Tokenizer_GetArg(0), "123") == 0);
	Tokenizer_TokenizeString("\"$CH0\"", TOKENIZER_ALLOW_QUOTES | TOKENIZER_ALLOW_ESCAPING_QUOTATIONS | TOKENIZER_EXPAND_EARLY);
	SELFTEST_ASSERT(strcmp(Tokenizer_GetArg(0), "123") == 0);
	Tokenizer_TokenizeString("\"\\\"$CH0\\\"\"", TOKENIZER_ALLOW_QUOTES | TOKENIZER_ALLOW_ESCAPING_QUOTATIONS | TOKENIZER_EXPAND_EARLY);
	SELFTEST_ASSERT(strcmp(Tokenizer_GetArg(0), "\"123\"") == 0);
	
	CMD_ExecuteCommand("publish myTestDevice/test \"{\\\"temperature\\\":$CH0,\\\"humidity\\\":$CH1}\" 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/test", "{\"temperature\":123,\"humidity\":456}", false);
	SIM_ClearMQTTHistory();

	Tokenizer_TokenizeString("publish myTestDevice/test {\"temperature\":$CH0,\"humidity\":$CH1} 1", TOKENIZER_ALLOW_QUOTES | TOKENIZER_ALLOW_ESCAPING_QUOTATIONS | TOKENIZER_EXPAND_EARLY);
	SELFTEST_ASSERT(strcmp(Tokenizer_GetArg(2), "{\"temperature\":123,\"humidity\":456}") == 0);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("publish myTestDevice/test \"{\\\"temperature\\\":$CH0,\\\"humidity\\\":$CH1}\" 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/test", "{\"temperature\":123,\"humidity\":456}", false);
	SIM_ClearMQTTHistory();

	// with space in the middle
	CMD_ExecuteCommand("publish myTestDevice/test \"{\\\"temperature\\\":$CH0, \\\"humidity\\\":$CH1}\" 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/test", "{\"temperature\":123, \"humidity\":456}", false);
	SIM_ClearMQTTHistory();

	// with space in the middle
	CMD_ExecuteCommand("publish myTestDevice/test \"{\\\"msg\\\":\\\"Hello World With Spaces\\\"}\" 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/test", "{\"msg\":\"Hello World With Spaces\"}", false);
	SIM_ClearMQTTHistory();


	CMD_ExecuteCommand("setChannel 1 225", 0);
	CMD_ExecuteCommand("setChannel 2 66", 0);
	CMD_ExecuteCommand("publish DATA {\"ROOM\":\"KITCHEN\",\"TEMPERATURE\":$CH1,\"HUMIDITY\":$CH2}", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/DATA/get", 
		"{\"ROOM\":\"KITCHEN\",\"TEMPERATURE\":225,\"HUMIDITY\":66}", false);
	SIM_ClearMQTTHistory();
}
void Test_MQTT_LED_CW() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("myTestDevice", "bekens");

	PIN_SetPinRoleForPinIndex(24, IOR_PWM);
	PIN_SetPinChannelForPinIndex(24, 1);

	PIN_SetPinRoleForPinIndex(26, IOR_PWM);
	PIN_SetPinChannelForPinIndex(26, 2);

	CMD_ExecuteCommand("led_enableAll 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_enableAll/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("led_dimmer 100", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_dimmer/get", "100", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("led_temperature 153", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_temperature/get", "153", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 100);
	SELFTEST_ASSERT_CHANNEL(2, 0);

	CMD_ExecuteCommand("led_enableAll 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_enableAll/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);

	CMD_ExecuteCommand("led_enableAll 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_enableAll/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("led_temperature 500", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_temperature/get", "500", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer","50");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_dimmer/get", "50", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 21);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "100");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("myTestDevice/led_dimmer/get", "100", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);
}
void Test_MQTT_LED_RGB() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("fakeRGBbulb", "bekens");

	PIN_SetPinRoleForPinIndex(24, IOR_PWM);
	PIN_SetPinChannelForPinIndex(24, 1);

	PIN_SetPinRoleForPinIndex(26, IOR_PWM);
	PIN_SetPinChannelForPinIndex(26, 2);

	PIN_SetPinRoleForPinIndex(9, IOR_PWM);
	PIN_SetPinChannelForPinIndex(9, 3);

	CFG_SetFlag(OBK_FLAG_MQTT_BROADCASTLEDFINALCOLOR, true);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_enableAll", "1");
	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_basecolor_rgb", "00FF00");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_basecolor_rgb/get", "00FF00", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_enableAll/get", "1", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_finalcolor_rgb/get", "00FF00", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	Sim_RunFrames(20, false);
	SIM_ClearMQTTHistory();
	SIM_SendFakeMQTT("fakeRGBbulb/led_basecolor_rgb/get", "");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_basecolor_rgb/get", "00FF00", false);
	SIM_ClearMQTTHistory();
	SIM_SendFakeMQTT("fakeRGBbulb/led_finalcolor_rgb/get", "");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_finalcolor_rgb/get", "00FF00", false);
	SIM_ClearMQTTHistory();

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);
	SELFTEST_ASSERT_CHANNEL(3, 0);


	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "50");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "50", false);
	// half of FF is 7F
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_finalcolor_rgb/get", "003700", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("add_dimmer", "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "51", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	SIM_SendFakeMQTTAndRunSimFrame_CMND("add_dimmer", "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "52", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "55");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "55", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("add_dimmer", "-5");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "50", false);
	// half of FF is 7F
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_finalcolor_rgb/get", "003700", false);

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNELEPSILON(2, (0x37/256.0f)*100.0f, 1.0f);
	SELFTEST_ASSERT_CHANNEL(3, 0);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "100");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "100", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_finalcolor_rgb/get", "00FF00", false);

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);
	SELFTEST_ASSERT_CHANNEL(3, 0);


	//SIM_SendFakeMQTTAndRunSimFrame_CMND("{\"color\":{\"b\":255,\"c\":0,\"g\":255,\"r\":255},\"state\":\"1\"}", "");
	//SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBbulb/led_dimmer/get", "52", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
}
void Test_MQTT_LED_RGBCW() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("fakeRGBCWbulb", "bekens");

	PIN_SetPinRoleForPinIndex(24, IOR_PWM);
	PIN_SetPinChannelForPinIndex(24, 1);

	PIN_SetPinRoleForPinIndex(26, IOR_PWM);
	PIN_SetPinChannelForPinIndex(26, 2);

	PIN_SetPinRoleForPinIndex(9, IOR_PWM);
	PIN_SetPinChannelForPinIndex(9, 3);

	PIN_SetPinRoleForPinIndex(8, IOR_PWM);
	PIN_SetPinChannelForPinIndex(8, 4);

	PIN_SetPinRoleForPinIndex(7, IOR_PWM);
	PIN_SetPinChannelForPinIndex(7, 5);

	CFG_SetFlag(OBK_FLAG_MQTT_BROADCASTLEDFINALCOLOR, true);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_enableAll", "1");
	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_basecolor_rgb", "00FF00");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_basecolor_rgb/get", "00FF00", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_enableAll/get", "1", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_finalcolor_rgb/get", "00FF00", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 0);


	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "50");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "50", false);
	// half of FF is 7F
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_finalcolor_rgb/get", "003700", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("add_dimmer", "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "51", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	SIM_SendFakeMQTTAndRunSimFrame_CMND("add_dimmer", "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "52", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "55");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "55", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("add_dimmer", "-5");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "50", false);
	// half of FF is 7F
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_finalcolor_rgb/get", "003700", false);

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNELEPSILON(2, (0x37 / 256.0f)*100.0f, 1.0f);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 0);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "100");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "100", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_finalcolor_rgb/get", "00FF00", false);

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 0);

	CMD_ExecuteCommand("led_enableAll 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_enableAll/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("led_dimmer 100", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "100", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("led_temperature 153", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_temperature/get", "153", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 100);
	SELFTEST_ASSERT_CHANNEL(5, 0);

	CMD_ExecuteCommand("led_enableAll 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_enableAll/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 0);

	CMD_ExecuteCommand("led_enableAll 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_enableAll/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("led_temperature 500", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_temperature/get", "500", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 100);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "50");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "50", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 21);

	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_dimmer", "100");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "100", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 0);
	SELFTEST_ASSERT_CHANNEL(3, 0);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 100);


	SIM_SendFakeMQTTAndRunSimFrame_CMND("led_basecolor_rgb", "00FFFF");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_basecolor_rgb/get", "00FFFF", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_finalcolor_rgb/get", "00FFFF", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// Assert raw channels for RGB
	SELFTEST_ASSERT_CHANNEL(1, 0);
	SELFTEST_ASSERT_CHANNEL(2, 100);
	SELFTEST_ASSERT_CHANNEL(3, 100);
	SELFTEST_ASSERT_CHANNEL(4, 0);
	SELFTEST_ASSERT_CHANNEL(5, 0);


	//SIM_SendFakeMQTTAndRunSimFrame_CMND("{\"color\":{\"b\":255,\"c\":0,\"g\":255,\"r\":255},\"state\":\"1\"}", "");
	//SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("fakeRGBCWbulb/led_dimmer/get", "52", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
}
void Test_MQTT_Misc() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("miscDevice", "bekens");

	CMD_ExecuteCommand("publish homeassistant/test/laaa payload 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/test/laaa", "payload", false);
	SIM_ClearMQTTHistory();
	// var in topic
	CMD_ExecuteCommand("publish homeassistant/$mqtt_client/laaa payload 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/miscDevice/laaa", "payload", false);
	SIM_ClearMQTTHistory();
	// var in payload
	CMD_ExecuteCommand("publish homeassistant/hey/laaa $mqtt_client 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/hey/laaa", "miscDevice", false);
	// var in payload
	CMD_ExecuteCommand("publish homeassistant/hey/laaa my_name_is_$mqtt_client 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/hey/laaa", "my_name_is_miscDevice", false);
	SIM_ClearMQTTHistory();


	CMD_ExecuteCommand("publish homeassistant/hey/laaa my_name_is_$mqtt_client 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/hey/laaa", "my_name_is_miscDevice", false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("publish homeassistant/cover/$mqtt_client/config {\"name\":\"$mqtt_client\"} 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/cover/miscDevice/config", "{\"name\":\"miscDevice\"}", false);
	SIM_ClearMQTTHistory();


	CMD_ExecuteCommand("publish homeassistant/cover/$mqtt_client/config {\"name\":\"$mqtt_client\",\"uniq_id\":\"$mqtt_client\",\"~\":\"$mqtt_client\",\"dev_cla\":\"shutter\",\"cmd_t\":\"~/backlog\",\"stat_t\":\"~/shutterState/get\",\"pl_open\":\"OPEN\",\"pl_cls\":\"CLOSE\",\"pl_stop\":\"STOP\",\"stat_o\":\"open\",\"stat_c\":\"closed\"} 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/cover/miscDevice/config", "{\"name\":\"miscDevice\",\"uniq_id\":\"miscDevice\",\"~\":\"miscDevice\",\"dev_cla\":\"shutter\",\"cmd_t\":\"~/backlog\",\"stat_t\":\"~/shutterState/get\",\"pl_open\":\"OPEN\",\"pl_cls\":\"CLOSE\",\"pl_stop\":\"STOP\",\"stat_o\":\"open\",\"stat_c\":\"closed\"}", false);
	SIM_ClearMQTTHistory();


	CMD_ExecuteCommand("lfs_format", 0);
	// send file content as POST to REST interface
	Test_FakeHTTPClientPacket_POST("api/lfs/unitTestFile.txt", "filetext");
	// get this file 
	CMD_ExecuteCommand("publishFile homeassistant/cover/$mqtt_client/config unitTestFile.txt 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/cover/miscDevice/config", "filetext", false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("lfs_format", 0);
	// send file content as POST to REST interface
	Test_FakeHTTPClientPacket_POST("api/lfs/unitTestFile.txt", "My name is $mqtt_client");
	// get this file 
	CMD_ExecuteCommand("publishFile homeassistant/cover/$mqtt_client/config unitTestFile.txt 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/cover/miscDevice/config", "My name is miscDevice", false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("lfs_format", 0);
	CMD_ExecuteCommand("SetChannel 5 123", 0);
	// send file content as POST to REST interface
	Test_FakeHTTPClientPacket_POST("api/lfs/unitTestFile.txt", "My name is $mqtt_client $CH5");
	// get this file 
	CMD_ExecuteCommand("publishFile homeassistant/cover/$mqtt_client/config unitTestFile.txt 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("homeassistant/cover/miscDevice/config", "My name is miscDevice 123", false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("addEventHandler OnChannelChange 5 publish myMagicResult $CH5", 0);
	// set channel 5 to 50 and see what we get
	SIM_SendFakeMQTTAndRunSimFrame_CMND("setChannel", "5 50");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miscDevice/myMagicResult/get", "50", false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("addEventHandler OnChannelChange 6 publishFloat mySecond $CH6*0.1", 0);
	// set channel 6 to 123 and see what we get
	SIM_SendFakeMQTTAndRunSimFrame_CMND("setChannel", "6 123");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/mySecond/get", 12.3f, false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("publishDriver DDP", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/driver/DDP", 0, false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("startDriver DDP", 0);
	CMD_ExecuteCommand("publishDriver DDP", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/driver/DDP", 1, false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("stopDriver DDP", 0);
	CMD_ExecuteCommand("publishDriver DDP", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/driver/DDP", 0, false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("publishDriver xyz123", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/driver/xyz123", 0, false);
	SIM_ClearMQTTHistory();

	//SIM_SendFakeMQTTAndRunSimFrame_CMND("setChannel", "3 100");
	//CMD_ExecuteCommand("addEventHandler OnChannelChange 7 publishFloat thirdTest $CH7*0.01+$CH3", 0);
	//// set channel 7 to 31.4 and see what we get
	//SIM_SendFakeMQTTAndRunSimFrame_CMND("setChannel", "7 314");
	//SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/thirdTest/get", (314*0.01f+100), false);
	//SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("publish myMagicResult \"{\\\"state\\\": \\\"TOGGLE\\\"}\"", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miscDevice/myMagicResult/get", "{\"state\": \"TOGGLE\"}", false);
	SIM_ClearMQTTHistory();

	//SIM_SendFakeMQTTAndRunSimFrame_CMND("setChannel", "3 100");
	//CMD_ExecuteCommand("publish myMagicResult \"{\\\"state\\\": \\\"$CH1\\\"}\"", 0);
	//SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miscDevice/myMagicResult/get", "{\"state\": \"100\"}", false);
	//SIM_ClearMQTTHistory();


	CMD_ExecuteCommand("setChannel 4 456", 0);
	CMD_ExecuteCommand("publishChannel 4", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("miscDevice/4/get", "456", false);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/4/get", 456, false);
	SIM_ClearMQTTHistory();

	CMD_ExecuteCommand("setChannelType 4 Current_div10", 0);
	CFG_SetFlag(OBK_FLAG_PUBLISH_MULTIPLIED_VALUES, 1);
	CMD_ExecuteCommand("publishChannel 4", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/4/get", 45.6f, false);
	SIM_ClearMQTTHistory();
	CFG_SetFlag(OBK_FLAG_PUBLISH_MULTIPLIED_VALUES, 0);
	CMD_ExecuteCommand("publishChannel 4", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/4/get", 456.0f, false);
	SIM_ClearMQTTHistory();
	CFG_SetFlag(OBK_FLAG_PUBLISH_MULTIPLIED_VALUES, 1);
	CMD_ExecuteCommand("publishChannel 4", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/4/get", 45.60f, false);
	SIM_ClearMQTTHistory();
	CMD_ExecuteCommand("setChannelType 4 Current_div100", 0);
	CMD_ExecuteCommand("publishChannel 4", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("miscDevice/4/get", 4.560f, false);

}
void Test_MQTT_Topic_With_Slashes() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("obk/kitchen/mySwitch1", "bekens");

	PIN_SetPinRoleForPinIndex(24, IOR_Relay);
	PIN_SetPinChannelForPinIndex(24, 1);

	SIM_SendFakeMQTT("obk/kitchen/mySwitch1/0/set", "23");
	SELFTEST_ASSERT_CHANNEL(0, 23);
	SIM_ClearMQTTHistory();
	SIM_SendFakeMQTT("obk/kitchen/mySwitch1/0/get", "");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/0/get", "23", false);
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("POWER", "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("POWER", "0");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("POWER", "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND_ViaGroupTopic("POWER", "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND_ViaGroupTopic("POWER", "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	SIM_SendFakeMQTTRawChannelSet(1, "10");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "10", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTRawChannelSet_ViaGroupTopic(1, "20");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "20", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTRawChannelSet_ViaGroupTopic(1, "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTRawChannelSet_ViaGroupTopic(1, "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// try channel 10
	PIN_SetPinChannelForPinIndex(24, 10);

	SIM_SendFakeMQTTRawChannelSet(10, "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/10/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// try channel 39
	PIN_SetPinChannelForPinIndex(24, 39);

	SIM_SendFakeMQTTRawChannelSet(39, "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/kitchen/mySwitch1/39/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	int last = CHANNEL_MAX - 1;
	char tmp[512];
	sprintf(tmp, "obk/kitchen/mySwitch1/%i/get", last);
	// try channel last
	PIN_SetPinChannelForPinIndex(24, last);

	SIM_SendFakeMQTTRawChannelSet(last, "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(tmp, "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTRawChannelSet(last, "0");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(tmp, "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTRawChannelSet(last, "123");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR(tmp, "123", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
}

void Test_MQTT_Topic_With_Slash() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("obk/08C65DE9", "bekens");

	PIN_SetPinRoleForPinIndex(24, IOR_Relay);
	PIN_SetPinChannelForPinIndex(24, 1);

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 1", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	// This should trigger MQTT publish
	CMD_ExecuteCommand("setChannel 1 0", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("POWER", "1");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("POWER", "0");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND("POWER", "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND_ViaGroupTopic("POWER", "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "0", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTAndRunSimFrame_CMND_ViaGroupTopic("POWER", "TOGGLE");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "1", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();


	SIM_SendFakeMQTTRawChannelSet(1, "10");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "10", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();

	SIM_SendFakeMQTTRawChannelSet_ViaGroupTopic(1, "20");
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_STR("obk/08C65DE9/1/get", "20", false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
}


void Test_MQTT_Average() {
	SIM_ClearOBK(0);
	SIM_ClearAndPrepareForMQTTTesting("obk/08C65DE9", "bekens");

	// start value
	CMD_ExecuteCommand("setChannel 10 0", 0);
	int numbers[] = { 12, 91, 64, 12, 64 };
	int cnt = sizeof(numbers) / sizeof(numbers[0]);
	int checkSum = 0;
	for (int i = 0; i < cnt; i++) {
		char cmd[128];
		SELFTEST_ASSERT_CHANNEL(10, checkSum);
		sprintf(cmd,"setChannel 1 %i", numbers[i]);
		CMD_ExecuteCommand(cmd, 0);
		CMD_ExecuteCommand("addChannel 10 $CH1", 0);
		checkSum += numbers[i];
		SELFTEST_ASSERT_CHANNEL(10, checkSum);
	}
	// 243 / 5 = 48.6
	float average = (float)checkSum / (float)cnt;
	SIM_ClearMQTTHistory();
	CMD_ExecuteCommand("publishFloat myAverageResult $CH10/5", 0);
	SELFTEST_ASSERT_HAD_MQTT_PUBLISH_FLOAT("obk/08C65DE9/myAverageResult/get", average, false);
	// if assert has passed, we can clear SIM MQTT history, it's no longer needed
	SIM_ClearMQTTHistory();
}

void Test_MQTT(){
	Test_MQTT_Misc();
	Test_MQTT_Get_And_Reply();
#if ENABLE_MQTT
	Test_MQTT_ReceiveFragments();
	Test_MQTT_ChannelTopicOwnership();
#endif
	Test_MQTT_Channels();
	Test_MQTT_Channels_EmptyPayload();
#if ENABLE_LED_BASIC
	Test_MQTT_LED_CW();
	Test_MQTT_LED_RGB();
	Test_MQTT_LED_RGBCW();
#endif
	Test_MQTT_Topic_With_Slash();
	Test_MQTT_Topic_With_Slashes();
	Test_MQTT_Average();
}

#endif
