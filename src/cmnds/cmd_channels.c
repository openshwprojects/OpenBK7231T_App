
#include "../logging/logging.h"
#include "../new_pins.h"
#include "../new_cfg.h"
#include "../obk_config.h"
#include "../driver/drv_public.h"
#include <ctype.h>
#include "cmd_local.h"
#include "../hal/hal_flashVars.h"
#include "../hal/hal_wifi.h"

// bit mask telling which channels are hidden from HTTP
// If given bit is set, then given channel is hidden
int g_hiddenChannels = 0;
static char *g_channelLabels[CHANNEL_MAX] = { 0 };
static int g_bHideTogglePrefix = 0;
// same, for hiding from MQTT
int g_doNotPublishChannels = 0;

void CHANNEL_FreeLabels() {
	for (int ch = 0; ch < CHANNEL_MAX; ch++) {
		CMD_FreeLabels(); // free any enum labels
		if (g_channelLabels[ch]) {
			free(g_channelLabels[ch]);
			g_channelLabels[ch] = 0;
		}
	}
}
void CHANNEL_SetLabel(int ch, const char *s, int bHideTogglePrefix) {
	if (ch < 0)
		return;
	if (ch >= CHANNEL_MAX)
		return;
	if (g_channelLabels[ch])
		free(g_channelLabels[ch]);
	g_channelLabels[ch] = strdup(s);
	if (ch >= 0 && ch <= 32) {
		BIT_SET_TO(g_bHideTogglePrefix, ch, bHideTogglePrefix);
	}
}
bool CHANNEL_ShouldAddTogglePrefixToUI(int ch) {
	if (ch < 0)
		return true;
	if (ch >= 32)
		return true;
	if (BIT_CHECK(g_bHideTogglePrefix, ch))
		return false;
	return true;
}
bool CHANNEL_HasNeverPublishFlag(int ch) {
	if (ch < 0)
		return false;
	if (ch >= 32)
		return false;
	if (BIT_CHECK(g_doNotPublishChannels, ch))
		return true;
	return false;
}

bool CHANNEL_HasLabel(int ch) {
	if (ch >= 0 && ch < CHANNEL_MAX) {
		if (g_channelLabels[ch])
			return true;
		return false;
	}
	return false;
}

const char *CHANNEL_GetLabel(int ch) {
	if (CHANNEL_HasLabel(ch)) {
		return g_channelLabels[ch];
	}
	static char tmp[8];
	sprintf(tmp, "%i", ch);
	return tmp;
}

static commandResult_t CMD_SetChannelLabel(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int ch;
	const char *s;
	int bHideTogglePrefix = 1;

	Tokenizer_TokenizeString(args, TOKENIZER_ALLOW_QUOTES);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);
	s = Tokenizer_GetArg(1);
	if (Tokenizer_GetArgsCount() > 2) {
		bHideTogglePrefix = Tokenizer_GetArgInteger(2);
	}

	CHANNEL_SetLabel(ch, s, bHideTogglePrefix);

	return CMD_RES_OK;
}
static commandResult_t CMD_Ch(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int ch, val;
	const char *p;
	char type;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 1)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	p = cmd + 2;
	type = *p;
	if (*p == '+') {
		p++;
	}
	ch = atoi(p);
	val = Tokenizer_GetArgInteger(0);

	if (type == '+') {
		CHANNEL_Add(ch, val);
	}
	else {
		CHANNEL_Set(ch, val, false);
	}

	return CMD_RES_OK;
}
static commandResult_t CMD_SetChannel(const void *context, const char *cmd, const char *args, int cmdFlags){
	int ch, val;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);
	val = Tokenizer_GetArgInteger(1);

	CHANNEL_Set(ch,val, false);

	return CMD_RES_OK;
}
static commandResult_t CMD_SetFlash(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int ch, val;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);
	val = Tokenizer_GetArgInteger(1);

	HAL_FlashVars_SaveChannel(ch, val);

	return CMD_RES_OK;
}
static commandResult_t CMD_SetChannelFloat(const void* context, const char* cmd, const char* args, int cmdFlags) {
	int ch;
	float val;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);
	val = Tokenizer_GetArgFloat(1);

	CHANNEL_Set_FloatPWM(ch, val, false);

	return CMD_RES_OK;
}
static commandResult_t CMD_AddChannel(const void *context, const char *cmd, const char *args, int cmdFlags){
	int ch, val;
	int bWrapInsteadOfClamp;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}


	ch = Tokenizer_GetArgInteger(0);
	val = Tokenizer_GetArgInteger(1);
	if(Tokenizer_GetArgsCount() >= 4) {
		int min, max;

		min = Tokenizer_GetArgInteger(2);
		max = Tokenizer_GetArgInteger(3);
		if (Tokenizer_GetArgsCount() > 4) {
			bWrapInsteadOfClamp = Tokenizer_GetArgInteger(4);
		}
		else {
			bWrapInsteadOfClamp = 0;
		}

		CHANNEL_AddClamped(ch,val,min,max, bWrapInsteadOfClamp);
	} else {
		CHANNEL_Add(ch,val);
	}


	return CMD_RES_OK;
}
static commandResult_t CMD_ToggleChannel(const void *context, const char *cmd, const char *args, int cmdFlags){
	int ch;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 1)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);

	CHANNEL_Toggle(ch);

	return CMD_RES_OK;
}
static commandResult_t CMD_ClampChannel(const void *context, const char *cmd, const char *args, int cmdFlags){
	int ch, max, min;
	int bWrapInsteadOfClamp;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 3)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);
	min = Tokenizer_GetArgInteger(1);
	max = Tokenizer_GetArgInteger(2);
	bWrapInsteadOfClamp = Tokenizer_GetArgInteger(3);

	CHANNEL_AddClamped(ch,0, min, max, bWrapInsteadOfClamp);

	return CMD_RES_OK;
}

static commandResult_t CMD_SetPinRole(const void *context, const char *cmd, const char *args, int cmdFlags){
	int pin, roleIndex;
	const char *role;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	pin = Tokenizer_GetPin(0,-1);
	if (pin==-1){
		ADDLOG_INFO(LOG_FEATURE_CMD, "Unknown pin %s",Tokenizer_GetArg(0));
		return CMD_RES_BAD_ARGUMENT;
	}
	role = Tokenizer_GetArg(1);

	roleIndex = PIN_ParsePinRoleName(role);
	if(roleIndex == IOR_Total_Options) {
		ADDLOG_INFO(LOG_FEATURE_CMD, "Unknown role");
		return CMD_RES_BAD_ARGUMENT;
	} else {
		PIN_SetPinRoleForPinIndex(pin,roleIndex);
	}

	return CMD_RES_OK;
}
static commandResult_t CMD_SetPinChannel(const void *context, const char *cmd, const char *args, int cmdFlags){
	int pin, ch, ch2;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	pin = Tokenizer_GetArgInteger(0);
	ch = Tokenizer_GetArgInteger(1);
	if (Tokenizer_GetArgsCount() > 2) {
		ch2 = Tokenizer_GetArgInteger(2);
		PIN_SetPinChannel2ForPinIndex(pin, ch2);
	}

	PIN_SetPinChannelForPinIndex(pin,ch);

	return CMD_RES_OK;
}
static commandResult_t CMD_GetChannel(const void *context, const char *cmd, const char *args, int cmdFlags){
	int ch, val;

	Tokenizer_TokenizeString(args,0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 1)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	ch = Tokenizer_GetArgInteger(0);
	val = CHANNEL_Get(ch);

	if(cmdFlags & COMMAND_FLAG_SOURCE_TCP) {
		ADDLOG_INFO(LOG_FEATURE_RAW, "%i", val);
	} else {
		ADDLOG_INFO(LOG_FEATURE_CMD, "Channel %i is %i",ch, val);
	}

	return CMD_RES_OK;
}
static commandResult_t CMD_Map(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int targetChannel;

	float input, in_min, in_max, out_min, out_max, result;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 6)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}
	// [TargetChannel][InputValue][InMin][InMax][OutMin][OutMax]
	targetChannel = Tokenizer_GetArgInteger(0);
	input = Tokenizer_GetArgFloat(1);
	in_min = Tokenizer_GetArgFloat(2);
	in_max = Tokenizer_GetArgFloat(3);
	out_min = Tokenizer_GetArgFloat(4);
	out_max = Tokenizer_GetArgFloat(5);

	// #define MAP(x, in_min, in_max, out_min, out_max)
	result = MAP(input, in_min, in_max, out_min, out_max);

	CHANNEL_Set(targetChannel, result, 0);

	return CMD_RES_OK;
}
// See self test for usage
// MapRanges 10 0.15 0.2 0.4 0.8 1
static commandResult_t CMD_MapRanges(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int targetCH;
	float useVal;
	int res = 0;
	int i;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 3)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	targetCH = Tokenizer_GetArgInteger(0);
	useVal = Tokenizer_GetArgFloat(1);
	for (i = 2; i < Tokenizer_GetArgsCount(); i++) {
		float argVal = Tokenizer_GetArgFloat(i);
		if (argVal >= useVal) {
			break;
		}
		res++;
	}

	ADDLOG_INFO(LOG_FEATURE_CMD, "CMD_MapRanges: will set %i to %i",targetCH,res);
	CHANNEL_Set(targetCH, res, 0);

	return CMD_RES_OK;
}
// hide/show channel from gui
static commandResult_t CMD_SetChannelVisible(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int targetCH;
	int bOn;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	targetCH = Tokenizer_GetArgInteger(0);
	bOn = Tokenizer_GetArgInteger(1);

	if (bOn) {
		BIT_CLEAR(g_hiddenChannels, targetCH);
	}
	else {
		BIT_SET(g_hiddenChannels, targetCH);
	}

	return CMD_RES_OK;
}
// hide/show channel from MQTT
static commandResult_t CMD_SetChannelPrivate(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int targetCH;
	int bOn;

	Tokenizer_TokenizeString(args, 0);
	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 2)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}

	targetCH = Tokenizer_GetArgInteger(0);
	bOn = Tokenizer_GetArgInteger(1);

	if (bOn) {
		// private means "do not publish"
		BIT_SET(g_doNotPublishChannels, targetCH);
	}
	else {
		BIT_CLEAR(g_doNotPublishChannels, targetCH);
	}

	return CMD_RES_OK;
}
static commandResult_t CMD_GetReadings(const void *context, const char *cmd, const char *args, int cmdFlags){
#ifdef ENABLE_DRIVER_BL0937
	char tmp[96];
	float v, c, p, f;
	float e, elh;

	v = DRV_GetReading(OBK_VOLTAGE);
	c = DRV_GetReading(OBK_CURRENT);
	p = DRV_GetReading(OBK_POWER);
	f = DRV_GetReading(OBK_FREQUENCY);
	e = DRV_GetReading(OBK_CONSUMPTION_TOTAL);
	elh = DRV_GetReading(OBK_CONSUMPTION_LAST_HOUR);

	snprintf(tmp, sizeof(tmp), "%f %f %f %f %f %f",v,c,p,f,e,elh);

	if(cmdFlags & COMMAND_FLAG_SOURCE_TCP) {
		ADDLOG_INFO(LOG_FEATURE_RAW, tmp);
	} else {
		ADDLOG_INFO(LOG_FEATURE_CMD, "Readings are %s",tmp);
	}
#endif
	return CMD_RES_OK;
}
static commandResult_t CMD_ShortName(const void *context, const char *cmd, const char *args, int cmdFlags) {
	const char *s;
	Tokenizer_TokenizeString(args, TOKENIZER_ALLOW_QUOTES);

	s = CFG_GetShortDeviceName();
	if (Tokenizer_GetArgsCount() == 0) {
		if (cmdFlags & COMMAND_FLAG_SOURCE_TCP) {
			ADDLOG_INFO(LOG_FEATURE_RAW, s);
		}
		else {
			ADDLOG_INFO(LOG_FEATURE_CMD, "Name is %s", s);
		}
	}
	else {
		CFG_SetShortDeviceName(Tokenizer_GetArg(0));
	}
	return CMD_RES_OK;
}
static commandResult_t CMD_FriendlyName(const void *context, const char *cmd, const char *args, int cmdFlags) {
	const char *s;
	Tokenizer_TokenizeString(args, TOKENIZER_ALLOW_QUOTES);

	s = CFG_GetDeviceName();
	if (Tokenizer_GetArgsCount() == 0) {
		if (cmdFlags & COMMAND_FLAG_SOURCE_TCP) {
			ADDLOG_INFO(LOG_FEATURE_RAW, s);
		}
		else {
			ADDLOG_INFO(LOG_FEATURE_CMD, "FriendlyName is %s", s);
		}
	}
	else {
		CFG_SetDeviceName(Tokenizer_GetArg(0));
	}
	return CMD_RES_OK;
}

#if ENABLE_DEVICE_INFO
// 32 is the SSID limit, and plenty for a hostname.
#define MAC_NAME_MAX 32
#define MAC_NAME_SUFFIX "%s"
#define MAC_NAME_SUFFIX_LENGTH 8

// Not saved: the startup script sets them on every boot,
// and the long name stays Home Assistant's identifier for the device.
static char g_deviceInfoName[64];
static char g_deviceInfoModel[64];
static char g_deviceInfoManufacturer[32];
static char g_deviceInfoSetupAP[MAC_NAME_MAX + 1];
static char g_deviceInfoHostName[MAC_NAME_MAX + 1];

static const char *DeviceInfo_MACName(const char *pattern, const char *fallback, char *name, int size) {
	unsigned char mac[6];
	const char *suffix;

	if (*pattern == 0) {
		return fallback;
	}
	suffix = strstr(pattern, MAC_NAME_SUFFIX);
	if (suffix == NULL) {
		strcpy_safe(name, pattern, size);
		return name;
	}
	WiFI_GetMacAddress((char *)mac);
	// the same four bytes the default names end in
	snprintf(name, size, "%.*s%02X%02X%02X%02X%s", (int)(suffix - pattern), pattern,
		mac[2], mac[3], mac[4], mac[5], suffix + strlen(MAC_NAME_SUFFIX));
	return name;
}

const char *DeviceInfo_GetName(void) {
	return *g_deviceInfoName ? g_deviceInfoName : CFG_GetShortDeviceName();
}

const char *DeviceInfo_GetModel(void) {
	return *g_deviceInfoModel ? g_deviceInfoModel : PLATFORM_MCU_NAME;
}

const char *DeviceInfo_GetManufacturer(void) {
	return *g_deviceInfoManufacturer ? g_deviceInfoManufacturer : MANUFACTURER;
}

const char *DeviceInfo_GetSetupAPName(void) {
	static char name[MAC_NAME_MAX + 1];

	return DeviceInfo_MACName(g_deviceInfoSetupAP, CFG_GetDeviceName(), name, sizeof(name));
}

// lwIP reads the returned buffer in place, so only a Wi-Fi connect should call this.
const char *DeviceInfo_GetHostName(void) {
	static char name[MAC_NAME_MAX + 1];

	return DeviceInfo_MACName(g_deviceInfoHostName, CFG_GetOpenBekenHostName(), name, sizeof(name));
}

static commandResult_t CMD_DeviceInfo(const void *context, const char *cmd, const char *args, int cmdFlags) {
	const char *field;
	const char *value;
	char *target;
	int size;
	size_t length;

	Tokenizer_TokenizeString(args, TOKENIZER_ALLOW_QUOTES);
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 1)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}
	field = Tokenizer_GetArg(0);
	if (!stricmp(field, "name")) {
		target = g_deviceInfoName;
		size = sizeof(g_deviceInfoName);
	} else if (!stricmp(field, "model")) {
		target = g_deviceInfoModel;
		size = sizeof(g_deviceInfoModel);
	} else if (!stricmp(field, "manufacturer")) {
		target = g_deviceInfoManufacturer;
		size = sizeof(g_deviceInfoManufacturer);
	} else if (!stricmp(field, "setupAP")) {
		target = g_deviceInfoSetupAP;
		size = sizeof(g_deviceInfoSetupAP);
	} else if (!stricmp(field, "hostname")) {
		target = g_deviceInfoHostName;
		size = sizeof(g_deviceInfoHostName);
	} else {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "DeviceInfo: unknown field %s", field);
		return CMD_RES_BAD_ARGUMENT;
	}
	if (Tokenizer_GetArgsCount() == 1) {
		char hostName[MAC_NAME_MAX + 1];

		ADDLOG_INFO(LOG_FEATURE_CMD, "DeviceInfo %s is %s", field,
			target == g_deviceInfoSetupAP ? DeviceInfo_GetSetupAPName()
			: target == g_deviceInfoHostName
				? DeviceInfo_MACName(target, CFG_GetOpenBekenHostName(), hostName, sizeof(hostName))
			: *target ? target : "the default");
		return CMD_RES_OK;
	}
	value = Tokenizer_GetArg(1);
	length = strlen(value);
	if ((target == g_deviceInfoSetupAP || target == g_deviceInfoHostName) && strstr(value, MAC_NAME_SUFFIX)) {
		length += MAC_NAME_SUFFIX_LENGTH - strlen(MAC_NAME_SUFFIX);
	}
	if (length >= (size_t)size) {
		ADDLOG_ERROR(LOG_FEATURE_CMD, "DeviceInfo: %s takes at most %i characters", field, size - 1);
		return CMD_RES_BAD_ARGUMENT;
	}
	strcpy_safe(target, value, size);
	return CMD_RES_OK;
}
#endif

static commandResult_t CMD_FullBootTime(const void *context, const char *cmd, const char *args, int cmdFlags) {
	int v;
	Tokenizer_TokenizeString(args, 0);

	// following check must be done after 'Tokenizer_TokenizeString',
	// so we know arguments count in Tokenizer. 'cmd' argument is
	// only for warning display
	if (Tokenizer_CheckArgsCountAndPrintWarning(cmd, 1)) {
		return CMD_RES_NOT_ENOUGH_ARGUMENTS;
	}
	v = Tokenizer_GetArgInteger(0);

	CFG_SetBootOkSeconds(v);
	ADDLOG_INFO(LOG_FEATURE_CMD, "Boot time to %i",v);

	return CMD_RES_OK;
}

// cmd_enums.c
commandResult_t CMD_SetChannelEnum(const void *context, const char *cmd,
	const char *args, int cmdFlags);

static commandResult_t CMD_PinDeepSleep(const void *context, const char *cmd, const char *args, int cmdFlags){

	Tokenizer_TokenizeString(args, 0); 
	
	g_pinDeepSleepWakeUp = Tokenizer_GetArgIntegerDefault(0, 0);
	g_bWantPinDeepSleep = 1;
	return CMD_RES_OK;
}
void CMD_InitChannelCommands(){
	//cmddetail:{"name":"SetChannel","args":"[ChannelIndex][ChannelValue]",
	//cmddetail:"descr":"Sets a raw channel to given value. Relay channels are using 1 and 0 values. PWM channels are within [0,100] range. Do not use this for LED control, because there is a better and more advanced LED driver with dimming and configuration memory (remembers setting after on/off), LED driver commands has 'led_' prefix.",
	//cmddetail:"fn":"CMD_SetChannel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("SetChannel", CMD_SetChannel, NULL);
	//cmddetail:{"name":"SetFlash","args":"[FlashIndex][FlashValue]",
	//cmddetail:"descr":"Sets a a flashVars channel directly (if you are using remember state for given channel, it will overwrite, it uses same space for channels memory).",
	//cmddetail:"fn":"CMD_SetFlash","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("SetFlash", CMD_SetFlash, NULL);
	//cmddetail:{"name":"SetChannelFloat","args":"[ChannelIndex][ChannelValue]",
	//cmddetail:"descr":"Sets a raw channel to given float value. Currently only used for LED PWM channels.",
	//cmddetail:"fn":"CMD_SetChannelFloat","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("SetChannelFloat", CMD_SetChannelFloat, NULL);
	//cmddetail:{"name":"ToggleChannel","args":"[ChannelIndex]",
	//cmddetail:"descr":"Toggles given channel value. Non-zero becomes zero, zero becomes 1.",
	//cmddetail:"fn":"CMD_ToggleChannel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("ToggleChannel", CMD_ToggleChannel, NULL);
	//cmddetail:{"name":"AddChannel","args":"[ChannelIndex][ValueToAdd][ClampMin][ClampMax][bWrapInsteadOfClamp]",
	//cmddetail:"descr":"Adds a given value to the channel. Can be used to change PWM brightness. Clamp min and max arguments are optional.",
	//cmddetail:"fn":"CMD_AddChannel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("AddChannel", CMD_AddChannel, NULL);
	//cmddetail:{"name":"ClampChannel","args":"[ChannelIndex][Min][Max]",
	//cmddetail:"descr":"Clamps given channel value to a range.",
	//cmddetail:"fn":"CMD_ClampChannel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("ClampChannel", CMD_ClampChannel, NULL);
	//cmddetail:{"name":"SetPinRole","args":"[PinRole][RoleIndexOrName]",
	//cmddetail:"descr":"This allows you to set a pin role, for example a Relay role, or Button, etc. Usually it's easier to do this through WWW panel, so you don't have to use this command.",
	//cmddetail:"fn":"CMD_SetPinRole","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("SetPinRole", CMD_SetPinRole, NULL);
	//cmddetail:{"name":"SetPinChannel","args":"[PinIndex][ChannelIndex][optionalChannel2Index]",
	//cmddetail:"descr":"This allows you to set a channel linked to pin from console. Usually it's easier to do this through WWW panel, so you don't have to use this command.",
	//cmddetail:"fn":"CMD_SetPinChannel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("SetPinChannel", CMD_SetPinChannel, NULL);
	//cmddetail:{"name":"GetChannel","args":"[ChannelIndex]",
	//cmddetail:"descr":"Prints given channel value to console.",
	//cmddetail:"fn":"CMD_GetChannel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("GetChannel", CMD_GetChannel, NULL);
	//cmddetail:{"name":"GetReadings","args":"",
	//cmddetail:"descr":"Prints voltage etc readings to console.",
	//cmddetail:"fn":"CMD_GetReadings","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("GetReadings", CMD_GetReadings, NULL);
	//cmddetail:{"name":"ShortName","args":"[Name]",
	//cmddetail:"descr":"Sets the short name of the device. This is used as topic for MQTT, for example, for cmnd/obk123121/power etc MQTT calls",
	//cmddetail:"fn":"CMD_ShortName","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
    CMD_RegisterCommand("ShortName", CMD_ShortName, NULL);
	//cmddetail:{"name":"FriendlyName","args":"[Name]",
	//cmddetail:"descr":"Sets the full name of the device",
	//cmddetail:"fn":"CMD_FriendlyName","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("FriendlyName", CMD_FriendlyName, NULL);
#if ENABLE_DEVICE_INFO
	//cmddetail:{"name":"DeviceInfo","args":"name|model|manufacturer|setupAP|hostname [Value]",
	//cmddetail:"descr":"Sets what Home Assistant shows for the device, the open access point's name, or the network hostname, without saving it; run it from autoexec.bat. In setupAP and hostname, %s stands for the last 8 hex digits of the MAC. A new hostname applies when OpenBeken next connects to Wi-Fi; with fast connect (flag 37), the connection at boot keeps the default. A hostname overrides flag 29. An empty value restores the default; no value prints the current one.",
	//cmddetail:"fn":"CMD_DeviceInfo","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":"DeviceInfo setupAP Xiaomi-Fan-p45-%s"}
	CMD_RegisterCommand("DeviceInfo", CMD_DeviceInfo, NULL);
#endif
	//cmddetail:{"name":"PinDeepSleep","args":"[OptionalTimerForWakeup]",
	//cmddetail:"descr":"Starts a pin deep sleep (deep sleep that can be interrupted by external IO events like a button press). The argument is an optional extra time to wake up also by timer. See [tutorial](https://www.elektroda.com/rtvforum/topic4041971.html)",
	//cmddetail:"fn":"CMD_PinDeepSleep","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("PinDeepSleep", CMD_PinDeepSleep, NULL);
	//cmddetail:{"name":"FullBootTime","args":"[Value]",
	//cmddetail:"descr":"Sets time in seconds after which boot is marked as valid. This is related to emergency AP mode which is enabled by powering on/off device 5 times quickly.",
	//cmddetail:"fn":"CMD_FullBootTime","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("FullBootTime", CMD_FullBootTime, NULL);
	//cmddetail:{"name":"SetChannelEnum","args":"[ChannelIndex][Value:Title][Value:Title]",
	//cmddetail:"descr":"Creates a channel enumeration type.  Channel type must be set to Enum or ReadOnlyEnum. e.g. SetChannelEnum 1:One \"2:Enum Two\" 5:Five",
	//cmddetail:"fn":"CMD_SetChannelEnum","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("SetChannelEnum", CMD_SetChannelEnum, NULL);
	//cmddetail:{"name":"SetChannelLabel","args":"[ChannelIndex][Str][bHideTogglePrefix]",
	//cmddetail:"descr":"Sets a channel label for UI and default entity name for Home Assistant discovery. If you use 1 for bHideTogglePrefix, then the 'Toggle ' prefix from UI button will be omitted",
	//cmddetail:"fn":"CMD_SetChannelLabel","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("SetChannelLabel", CMD_SetChannelLabel, NULL);
	//cmddetail:{"name":"MapRanges","args":"[TargetChannel][InputValue][RangeVal0][RangeVal1][RangeValN]",
	//cmddetail:"descr":"This will set given channel to an index showing where given input value is within given range sections. For example, MapRanges 10 0.5 0.3 0.6 0.9 will set channel 10 to 1 because 0.5 value is between 0.3 and 0.6",
	//cmddetail:"fn":"CMD_MapRanges","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("MapRanges", CMD_MapRanges, NULL);
	//cmddetail:{"name":"Map","args":"[TargetChannel][InputValue][InMin][InMax][OutMin][OutMax]",
	//cmddetail:"descr":"Used to convert a value from one range into a proportional value of another range.",
	//cmddetail:"fn":"CMD_Map","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("Map", CMD_Map, NULL);
	//cmddetail:{"name":"SetChannelVisible","args":"[ChannelIndex][bVisible]",
	//cmddetail:"descr":"This allows you to force-hide a certain channel from HTTP gui. The channel will still work, but will not show up as a button, or a toggle, etc...",
	//cmddetail:"fn":"CMD_SetChannelVisible","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("SetChannelVisible", CMD_SetChannelVisible, NULL);
	//cmddetail:{"name":"SetChannelPrivate","args":"[ChannelIndex][bPrivate]",
	//cmddetail:"descr":"Channels marked as private are NEVER published via MQTT and excluded from Home Assistant discovery",
	//cmddetail:"fn":"CMD_SetChannelPrivate","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("SetChannelPrivate", CMD_SetChannelPrivate, NULL);
	//cmddetail:{"name":"Ch","args":"[InputValue]",
	//cmddetail:"descr":"An alternate command to access channels. It returns all used channels in JSON format. The syntax is ChINDEX value, there is no space between Ch and channel index. It can be sent without value to poll channel values.",
	//cmddetail:"fn":"CMD_Ch","file":"cmnds/cmd_channels.c","requires":"",
	//cmddetail:"examples":""}
	CMD_RegisterCommand("Ch", CMD_Ch, NULL);

}
