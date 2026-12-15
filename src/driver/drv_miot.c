// Xiaomi module-side MIoT serial transport. Lines are ASCII, terminated by CR.
#include "drv_miot.h"
#include "../cmnds/cmd_public.h"
#include "../hal/hal_wifi.h"
#include "../logging/logging.h"
#include "../mqtt/new_mqtt.h"
#include "../new_cfg.h"
#include "../new_common.h"
#include "../new_pins.h"
#include "../quicktick.h"
#include "drv_ntp.h"
#include "drv_public.h"
#include "drv_uart.h"
#include <errno.h>
#include <limits.h>

#if ENABLE_DRIVER_MIOT

#define MIOT_PROPERTIES 16
#define MIOT_QUEUE 16
#define MIOT_LINE 512
#define MIOT_TOKENS 128
#define MIOT_TIMEOUT 3000U

typedef struct {
	int siid, piid, channel, min, max, step;
	bool boolean, writable, known, read, reconcile, written;
	int value;
} miotProperty_t;

typedef struct {
	int property, value;
	bool joined; // goes out in the same frame as the next write
} miotWrite_t;

// A fan profile shares its mode's frame:
// the stock MCU beeps once per write request.
#define MIOT_FRAME 2

typedef enum { MIOT_IDLE,
			   MIOT_WRITE,
			   MIOT_READ } miotPending_t;

static miotProperty_t properties[MIOT_PROPERTIES];
static int propertyCount;
static miotWrite_t writes[MIOT_QUEUE];
static int queueHead, queueCount;
// HTTP commands and UART polling run in different tasks.
// Never hold this lock across UART output, channel callbacks,
// MQTT publication or script execution.
static SemaphoreHandle_t queueMutex;
static bool queueAccepting;
static miotPending_t pending;
static int pendingProperties[MIOT_FRAME], pendingCount;
static int readbacks[MIOT_FRAME], readbackCount;
static int readCursor;
static bool preferWrite;
static unsigned int pendingSince, lastByte;
static int uartGeneration;
static int uartPort;
static unsigned int sessionGeneration;
static bool running, dropping;
static bool allowNetworkReset, networkResetRequested;
static const char *networkState;
static int applyingChannel = -1;
static int applyingValue;
static char line[MIOT_LINE + 1];
static size_t lineLength;
static unsigned int pollSeconds;

static bool MIoT_IsCurrent(unsigned int generation) {
	return running && sessionGeneration == generation && uartPort == UART_GetSelectedPortIndex() && uartGeneration == get_g_uart_init_counter();
}

static bool MIoT_Int(const char *text, int *value) {
	char *end;
	long number;
	if (!text || !*text || (*text != '-' && !isdigit((unsigned char)*text)))
		return false;
	errno = 0;
	number = strtol(text, &end, 10);
	if (*end || errno == ERANGE || number < INT_MIN || number > INT_MAX)
		return false;
	*value = (int)number;
	return true;
}

// A bounded tokenizer is independent of the global command tokenizer, including
// when channel updates invoke scripts while a UART message is being processed.
static int MIoT_Tokenize(char *text, char **tokens, int capacity) {
	int count = 0;
	while (*text) {
		while (*text == ' ' || *text == '\t')
			text++;
		if (!*text)
			break;
		if (count == capacity)
			return -1;
		tokens[count++] = text;
		while (*text && *text != ' ' && *text != '\t')
			text++;
		if (*text)
			*text++ = 0;
	}
	return count;
}

static int MIoT_Find(int siid, int piid) {
	int i;
	for (i = 0; i < propertyCount; i++)
		if (properties[i].siid == siid && properties[i].piid == piid)
			return i;
	return -1;
}

static void MIoT_Send(const char *text) {
	unsigned int generation = sessionGeneration;
	while (*text && MIoT_IsCurrent(generation))
		UART_SendByte((byte)*text++);
	if (MIoT_IsCurrent(generation))
		UART_SendByte('\r');
}

static void MIoT_ReadAll(void) {
	int i;
	for (i = 0; i < propertyCount; i++)
		properties[i].read = true;
}

static const char *MIoT_NetworkState(void) {
	if (networkResetRequested)
		return "unprov";
	// The shared connected flag can also be set by an AP event.
	if (Main_IsOpenAccessPointMode())
		return "uap";
	if (Main_IsConnectedToWiFi()) {
#if ENABLE_MQTT
		// This is the MCU's notification-enabled state, also for a local broker.
		if (MQTT_IsReady())
			return "cloud";
#endif
		return "local";
	}
	return CFG_HasWiFiNetwork() ? "offline" : "unprov";
}

static void MIoT_ResetSession(void) {
	int i;
	if (queueMutex) {
		xSemaphoreTake(queueMutex, (portTickType)-1);
		queueHead = queueCount = 0;
		xSemaphoreGive(queueMutex);
	}
	networkState = NULL;
	pending = MIOT_IDLE;
	readbackCount = 0;
	readCursor = 0;
	preferWrite = false;
	for (i = 0; i < propertyCount; i++) {
		properties[i].known = false;
		properties[i].reconcile = false;
		properties[i].written = false;
	}
	MIoT_ReadAll();
}

static bool MIoT_Value(int index, const char *text, int *value) {
	miotProperty_t *p = &properties[index];
	if (p->boolean) {
		if (!strcmp(text, "true"))
			*value = 1;
		else if (!strcmp(text, "false"))
			*value = 0;
		else
			return false;
	} else if (!MIoT_Int(text, value))
		return false;
	return *value >= p->min && *value <= p->max;
}

static void MIoT_Apply(int index, int value) {
	miotProperty_t *p = &properties[index];
	int previous = applyingChannel;
	int previousValue = applyingValue;
	unsigned int generation = sessionGeneration;
	p->written = false;
	p->known = true;
	p->value = value;
	p->reconcile = false;
	applyingChannel = p->channel;
	applyingValue = value;
	CHANNEL_Set(p->channel, value, 0);
	if (sessionGeneration == generation) {
		applyingChannel = previous;
		applyingValue = previousValue;
	}
}

static bool MIoT_WriteValid(int index, int value) {
	miotProperty_t *p;
	if (index < 0 || index >= propertyCount)
		return false;
	p = &properties[index];
	return p->writable && value >= p->min && value <= p->max && ((int64_t)value - p->min) % p->step == 0;
}

static bool MIoT_QueueWrite(int index, int value, unsigned int generation) {
	int slot;
	bool accepted = false;
	xSemaphoreTake(queueMutex, (portTickType)-1);
	if (!queueAccepting || generation != sessionGeneration || !MIoT_WriteValid(index, value))
		goto done;
	if (queueCount == MIOT_QUEUE)
		goto done;
	slot = (queueHead + queueCount) % MIOT_QUEUE;
	writes[slot].property = index;
	writes[slot].value = value;
	writes[slot].joined = false;
	queueCount++;
	accepted = true;
done:
	xSemaphoreGive(queueMutex);
	return accepted;
}

static void MIoT_FinishRequest(void) {
	int i;
	if (pending == MIOT_WRITE) {
		// Stacked in reverse, so readback follows the frame's order.
		for (i = 0; i < pendingCount; i++) {
			readbacks[pendingCount - 1 - i] = pendingProperties[i];
			properties[pendingProperties[i]].written = true;
		}
		readbackCount = pendingCount;
	}
	pending = MIOT_IDLE;
}

static void MIoT_RequestRead(int index) {
	char reply[96];
	properties[index].read = false;
	pending = MIOT_READ;
	pendingProperties[0] = index;
	pendingCount = 1;
	pendingSince = g_timeMs;
	snprintf(reply, sizeof(reply), "down get_properties %i %i", properties[index].siid, properties[index].piid);
	MIoT_Send(reply);
}

// Finish silently ignored requests without replaying writes. Readback stays
// urgent; background reads rotate and share polls with queued writes.
static void MIoT_Poll(void) {
	char reply[96];
	const char *state;
	int i, offset, index, value;
	size_t length;
	bool joined;
	miotProperty_t *p;
	MIoT_FinishRequest();
	if (readbackCount > 0 && readbackCount <= MIOT_FRAME) {
		MIoT_RequestRead(readbacks[--readbackCount]);
		return;
	}
	state = MIoT_NetworkState();
	if (!networkState || strcmp(networkState, state) != 0) {
		networkState = state;
		snprintf(reply, sizeof(reply), "down MIIO_net_change %s", state);
		MIoT_Send(reply);
		return;
	}
	xSemaphoreTake(queueMutex, (portTickType)-1);
	if (!queueCount || !preferWrite) {
		for (offset = 0; offset < propertyCount; offset++) {
			i = (readCursor + offset) % propertyCount;
			if (properties[i].read) {
				readCursor = (i + 1) % propertyCount;
				preferWrite = true;
				xSemaphoreGive(queueMutex);
				MIoT_RequestRead(i);
				return;
			}
		}
	}
	if (queueCount) {
		strcpy_safe(reply, "down set_properties", sizeof(reply));
		pendingCount = 0;
		do {
			index = writes[queueHead].property;
			value = writes[queueHead].value;
			joined = writes[queueHead].joined;
			queueHead = (queueHead + 1) % MIOT_QUEUE;
			queueCount--;
			pendingProperties[pendingCount++] = index;
			p = &properties[index];
			length = strlen(reply);
			if (p->boolean)
				snprintf(reply + length, sizeof(reply) - length, " %i %i %s", p->siid, p->piid, value ? "true" : "false");
			else
				snprintf(reply + length, sizeof(reply) - length, " %i %i %i", p->siid, p->piid, value);
		} while (joined && queueCount && pendingCount < MIOT_FRAME);
		xSemaphoreGive(queueMutex);
		preferWrite = false;
		pending = MIOT_WRITE;
		pendingSince = g_timeMs;
		MIoT_Send(reply);
		return;
	}
	xSemaphoreGive(queueMutex);
	MIoT_Send("down none");
}

static bool MIoT_Properties(char **tokens, int count, bool result) {
	unsigned int generation = sessionGeneration;
	int i, siid, piid, code, index, value;
	int indices[MIOT_PROPERTIES], values[MIOT_PROPERTIES], found = 0;
	int stride = 3;
	if (result) {
		// Reads name one property, writes up to MIOT_FRAME.
		// Failed reads omit the value token.
		if (pending == MIOT_IDLE || count < 4 || !MIoT_Int(tokens[3], &code))
			return false;
		stride = pending == MIOT_READ && code == 0 ? 4 : 3;
		if (count != 1 + stride * pendingCount)
			return false;
	}
	if (count < 1 + stride || (count - 1) % stride)
		return false;
	// Validate the whole frame before publishing any of it.
	for (i = 1; i < count; i += stride) {
		if (!MIoT_Int(tokens[i], &siid) || !MIoT_Int(tokens[i + 1], &piid) || siid <= 0 || piid <= 0)
			return false;
		index = MIoT_Find(siid, piid);
		if (result) {
			if (index != pendingProperties[(i - 1) / stride] || !MIoT_Int(tokens[i + 2], &code))
				return false;
			if (code) {
				addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "MIoT property %i.%i error %i", siid, piid, code);
				continue;
			}
			if (pending == MIOT_WRITE)
				continue; // write success is not state evidence
		}
		if (index < 0)
			continue; // unconfigured notifications are acknowledged
		if (!MIoT_Value(index, tokens[i + stride - 1], &value) || found == MIOT_PROPERTIES)
			return false;
		indices[found] = index;
		values[found++] = value;
	}
	for (i = 0; i < found; i++) {
		MIoT_Apply(indices[i], values[i]);
		if (!MIoT_IsCurrent(generation))
			return false;
	}
	return true;
}

static void MIoT_Process(void) {
	unsigned int generation = sessionGeneration;
	char *tokens[MIOT_TOKENS];
	char reply[64];
	int count = MIoT_Tokenize(line, tokens, MIOT_TOKENS);
	if (count <= 0) {
		MIoT_Send("error");
		return;
	}
	if (!strcmp(tokens[0], "get_down") && count == 1)
		MIoT_Poll();
	else if (!strcmp(tokens[0], "model") && count == 2) {
		MIoT_ResetSession();
		addLogAdv(LOG_INFO, LOG_FEATURE_DRV, "MIoT model %s", tokens[1]);
		MIoT_Send("ok");
	} else if (!strcmp(tokens[0], "properties_changed")) {
		bool valid = MIoT_Properties(tokens, count, false);
		if (MIoT_IsCurrent(generation))
			MIoT_Send(valid ? "ok" : "error");
	} else if (!strcmp(tokens[0], "result")) {
		bool valid = MIoT_Properties(tokens, count, true);
		if (!MIoT_IsCurrent(generation))
			return;
		MIoT_FinishRequest();
		MIoT_Send(valid ? "ok" : "error");
	} else if (!strcmp(tokens[0], "net") && count == 1) {
		networkState = MIoT_NetworkState();
		MIoT_Send(networkState);
	} else if (!strcmp(tokens[0], "restore") && count == 1 && allowNetworkReset) {
		MIoT_Send("ok");
		if (!MIoT_IsCurrent(generation))
			return;
		if (!networkResetRequested) {
			xSemaphoreTake(queueMutex, (portTickType)-1);
			queueAccepting = false;
			networkResetRequested = true;
			xSemaphoreGive(queueMutex);
			MIoT_ResetSession();
			CFG_SetWiFiSSID("");
			CFG_SetWiFiPass("");
			CFG_SetWiFiSSID2("");
			CFG_SetWiFiPass2("");
			CFG_Save_SetupTimer();
			RESET_ScheduleModuleReset(3);
		}
	} else if (!strcmp(tokens[0], "mac") && count == 1) {
		char mac[32];
		MIoT_Send(HAL_GetMACStr(mac));
	} else if (!strcmp(tokens[0], "time")) {
		// A zero reply explicitly means the time source is not ready.
#if ENABLE_NTP
		if (NTP_IsTimeSynced() && count == 2 && !strcmp(tokens[1], "posix")) {
			snprintf(reply, sizeof(reply), "%u", NTP_GetCurrentTimeWithoutOffset());
			MIoT_Send(reply);
		} else
#endif
			MIoT_Send("0");
	} else if ((!strcmp(tokens[0], "mcu_version") && count == 2) || (!strcmp(tokens[0], "ble_config") && count >= 2) || (!strcmp(tokens[0], "set_mcu_auto_ota") && count == 2) || !strcmp(tokens[0], "event_occured") || !strcmp(tokens[0], "error")) {
		MIoT_Send("ok");
	} else {
		// Factory erase and OTA are not exposed by this transport. Network reset
		// requires an explicit opt-in and preserves all other configuration.
		MIoT_Send("error");
	}
}

void MIoT_RunFrame(void) {
	int c, i;
	unsigned int generation = sessionGeneration;
	if (!MIoT_IsCurrent(generation))
		return;
	// Reconcile after Channel_OnChanged has finished its GPIO and event work.
	for (i = 0; i < propertyCount; i++) {
		if (properties[i].reconcile)
			MIoT_Apply(i, properties[i].value);
		if (!MIoT_IsCurrent(generation))
			return;
	}
	if (lineLength && (unsigned int)(g_timeMs - lastByte) > MIOT_TIMEOUT) {
		lineLength = 0;
		dropping = true;
	}
	while (MIoT_IsCurrent(generation) && UART_GetDataSize()) {
		c = UART_GetByte(0);
		UART_ConsumeBytes(1);
		lastByte = g_timeMs;
		if (c == '\r') {
			line[lineLength] = 0;
			if (dropping)
				MIoT_Send("error");
			else
				MIoT_Process();
			if (!MIoT_IsCurrent(generation))
				return;
			lineLength = 0;
			dropping = false;
		} else if (c == '\n' && !lineLength && !dropping) {
			// tolerate CRLF without treating LF as another command
		} else if (c < 32 || c > 126 || lineLength == MIOT_LINE) {
			lineLength = 0;
			dropping = true;
		} else if (!dropping)
			line[lineLength++] = (char)c;
	}
}

void MIoT_RunEverySecond(void) {
	if (!MIoT_IsCurrent(sessionGeneration))
		return;
	if (pending != MIOT_IDLE && (unsigned int)(g_timeMs - pendingSince) >= MIOT_TIMEOUT) {
		if (pending == MIOT_READ)
			properties[pendingProperties[0]].read = true;
		MIoT_FinishRequest();
	}
	if (++pollSeconds >= 10) {
		pollSeconds = 0;
		MIoT_ReadAll();
	}
}

void MIoT_OnChannelChanged(int channel, int value) {
	int i;
	unsigned int generation = sessionGeneration;
	if (!MIoT_IsCurrent(generation))
		return;
	// Consume only the direct echo. Scripts run later in CHANNEL_Set and may
	// deliberately request a different value on this same channel.
	if (channel == applyingChannel && value == applyingValue) {
		applyingChannel = -1;
		return;
	}
	for (i = 0; i < propertyCount; i++) {
		if (properties[i].channel != channel)
			continue;
		if (!MIoT_QueueWrite(i, value, generation)) {
			if (!MIoT_IsCurrent(generation))
				return;
			if (properties[i].known)
				properties[i].reconcile = true;
			else
				properties[i].read = true;
			addLogAdv(LOG_WARN, LOG_FEATURE_DRV, "MIoT rejected channel %i value %i", channel, value);
		}
		return;
	}
}

static commandResult_t MIoT_Command(const void *context, const char *cmd, const char *args, int flags) {
	char buffer[192], *tokens[9];
	int count, siid, piid, index, value;
	unsigned int generation = sessionGeneration;
	(void)context;
	(void)flags;
	if (!MIoT_IsCurrent(generation) || strlen(args) >= sizeof(buffer))
		return CMD_RES_BAD_ARGUMENT;
	strcpy_safe(buffer, args, sizeof(buffer));
	count = MIoT_Tokenize(buffer, tokens, 9);
	if (!stricmp(cmd, "miotAllowNetworkReset")) {
		if (count != 1 || !MIoT_Int(tokens[0], &value) || (value != 0 && value != 1))
			return CMD_RES_BAD_ARGUMENT;
		allowNetworkReset = value != 0;
		return CMD_RES_OK;
	}
	if (!stricmp(cmd, "miotPoll")) {
		if (count)
			return CMD_RES_BAD_ARGUMENT;
		MIoT_ReadAll();
		return CMD_RES_OK;
	}
	if (count < 2 || !MIoT_Int(tokens[0], &siid) || !MIoT_Int(tokens[1], &piid) || siid <= 0 || piid <= 0)
		return CMD_RES_BAD_ARGUMENT;
	index = MIoT_Find(siid, piid);
	if (!stricmp(cmd, "miotMap")) {
		miotProperty_t p = {0};
		int i, writable;
		p.step = 1;
		if ((count != 7 && count != 8) || index >= 0 || propertyCount == MIOT_PROPERTIES || !MIoT_Int(tokens[2], &p.channel) || p.channel < 0 || p.channel >= CHANNEL_MAX || !MIoT_Int(tokens[4], &p.min) || !MIoT_Int(tokens[5], &p.max) || p.min > p.max || !MIoT_Int(tokens[6], &writable) || (writable != 0 && writable != 1) || (count == 8 && (!MIoT_Int(tokens[7], &p.step) || p.step <= 0)))
			return CMD_RES_BAD_ARGUMENT;
		if (!strcmp(tokens[3], "bool")) {
			p.boolean = true;
			if (p.min != 0 || p.max != 1)
				return CMD_RES_BAD_ARGUMENT;
		} else if (strcmp(tokens[3], "int") != 0)
			return CMD_RES_BAD_ARGUMENT;
		for (i = 0; i < propertyCount; i++)
			if (properties[i].channel == p.channel)
				return CMD_RES_BAD_ARGUMENT;
		p.siid = siid;
		p.piid = piid;
		p.writable = writable;
		p.read = true;
		properties[propertyCount++] = p;
		return CMD_RES_OK;
	}
	if (index < 0)
		return CMD_RES_BAD_ARGUMENT;
	if (!stricmp(cmd, "miotRead") && count == 2) {
		properties[index].read = true;
		return CMD_RES_OK;
	}
	if (!stricmp(cmd, "miotSet") && count == 3 && MIoT_Value(index, tokens[2], &value)) {
		if (((int64_t)value - properties[index].min) % properties[index].step)
			return CMD_RES_BAD_ARGUMENT;
		return MIoT_QueueWrite(index, value, generation) ? CMD_RES_OK : CMD_RES_ERROR;
	}
	return CMD_RES_BAD_ARGUMENT;
}

// startDriver MIoT [TXPin RXPin]
void MIoT_Init(void) {
	int txPin = -1, rxPin = -1;
	// A start without a command leaves another command's arguments in the tokenizer.
	if (Tokenizer_GetArgsCount() == 3 && !wal_stricmp(Tokenizer_GetArg(0), "MIoT")) {
		txPin = Tokenizer_GetArgInteger(1);
		rxPin = Tokenizer_GetArgInteger(2);
	}
	// Keep the mutex across restarts: an older producer may still be waiting.
	if (!queueMutex)
		queueMutex = xSemaphoreCreateMutex();
	if (!queueMutex) {
		addLogAdv(LOG_ERROR, LOG_FEATURE_DRV, "MIoT queue mutex allocation failed");
		return;
	}
	xSemaphoreTake(queueMutex, (portTickType)-1);
	queueAccepting = false;
	sessionGeneration++;
	xSemaphoreGive(queueMutex);
	propertyCount = 0;
	lineLength = 0;
	dropping = false;
	allowNetworkReset = networkResetRequested = false;
	applyingChannel = -1;
	pollSeconds = 0;
	MIoT_ResetSession();
	UART_InitReceiveRingBuffer(2048);
	uartPort = UART_GetSelectedPortIndex();
	uartGeneration = UART_InitUARTPins(115200, 0, false, txPin, rxPin);
	xSemaphoreTake(queueMutex, (portTickType)-1);
	running = queueAccepting = true;
	xSemaphoreGive(queueMutex);
	// clang-format off
	//cmddetail:{"name":"miotMap","args":"SIID PIID Channel bool|int Min Max Writable [Step]",
	//cmddetail:"descr":"Map a MIoT property to an OpenBeken channel. Writable is 0 or 1; Step defaults to 1. Mappings are polled and refreshed after writes. See docs/MIoT.md.",
	//cmddetail:"fn":"MIoT_Command","file":"driver/drv_miot.c","requires":"MIoT","examples":"miotMap 2 5 2 int 1 100 1"}
	CMD_RegisterCommand("miotMap", MIoT_Command, NULL);
	//cmddetail:{"name":"miotSet","args":"SIID PIID Value",
	//cmddetail:"descr":"Queue a validated mapped-property write. Boolean values must be true or false. Writes are followed by readback.",
	//cmddetail:"fn":"MIoT_Command","file":"driver/drv_miot.c","requires":"MIoT","examples":"miotSet 2 1 true"}
	CMD_RegisterCommand("miotSet", MIoT_Command, NULL);
	//cmddetail:{"name":"miotRead","args":"SIID PIID",
	//cmddetail:"descr":"Schedule a mapped-property read on the next MCU poll.",
	//cmddetail:"fn":"MIoT_Command","file":"driver/drv_miot.c","requires":"MIoT","examples":"miotRead 2 5"}
	CMD_RegisterCommand("miotRead", MIoT_Command, NULL);
	//cmddetail:{"name":"miotPoll","args":"",
	//cmddetail:"descr":"Schedule fresh reads of all MIoT mappings.",
	//cmddetail:"fn":"MIoT_Command","file":"driver/drv_miot.c","requires":"MIoT","examples":"miotPoll"}
	CMD_RegisterCommand("miotPoll", MIoT_Command, NULL);
	//cmddetail:{"name":"miotAllowNetworkReset","args":"0|1",
	//cmddetail:"descr":"Allow MCU restore requests to clear both Wi-Fi networks and reboot into setup. Disabled on driver start; other configuration is preserved.",
	//cmddetail:"fn":"MIoT_Command","file":"driver/drv_miot.c","requires":"MIoT","examples":"miotAllowNetworkReset 1"}
	CMD_RegisterCommand("miotAllowNetworkReset", MIoT_Command, NULL);
	// clang-format on
}

void MIoT_Stop(void) {
	if (queueMutex)
		xSemaphoreTake(queueMutex, (portTickType)-1);
	queueAccepting = running = false;
	sessionGeneration++;
	if (queueMutex)
		xSemaphoreGive(queueMutex);
	MIoT_ResetSession();
	propertyCount = 0;
	lineLength = 0;
}

#endif
